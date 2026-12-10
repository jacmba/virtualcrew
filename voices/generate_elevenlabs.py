#!/usr/bin/env python3
"""
Generates the cabin crew voices and the sound effects of the virtual crew with ElevenLabs.

The lines of voices/<lang>/phrases.json with "engine": "elevenlabs" (the flight attendant, "speaker": "attendant", and the
dispatcher, "speaker": "dispatcher") are spoken by the ElevenLabs voices declared in "voices" (entries with "engine":
"elevenlabs" and "elevenlabsVoiceId") of their speaker: one folder per voice, voices/<lang>/attendant-female/,
voices/<lang>/attendant-male/ and voices/<lang>/dispatcher/, files vcrew_<voice>_<snake>.wav (16 bit mono, 22.05 kHz
like the Piper recordings). The effects catalogue voices/common/effects.json (id -> prompt, durationSeconds, edit) is generated with the
ElevenLabs sound effects API into voices/common/effects/vcrew_effect_<snake>.wav, shared by all the languages.

The lines with "channel": "pa" are the announcements to the cabin: the raw recording is kept in the git-ignored
voices/build/raw/<lang>/<voice>/ folder and pa_effect.py writes the processed one (loudspeaker effect) to the final
folder. The lines with "channel": "interphone" go straight to the final folder.

The API key is read from the environment variable ELEVENLABS_API_KEY (never from a file or an argument, never printed).

Usage:
    python voices/generate_elevenlabs.py --dry-run                      what would be generated, with the characters
    python voices/generate_elevenlabs.py --sample                       one short line per variant, to listen to
    python voices/generate_elevenlabs.py                                every missing line of both variants
    python voices/generate_elevenlabs.py --effects                      ... and the missing sound effects
    python voices/generate_elevenlabs.py --effects-only
    python voices/generate_elevenlabs.py --variant female --only attendantDescent --force
    python voices/generate_elevenlabs.py --variant dispatcher               only the dispatcher

Files that exist are skipped unless --force is given. Requests answered with 429 (rate limit) or a server error are
retried with a growing delay. Only the Python standard library is used (and numpy through pa_effect.py for the PA lines).
"""

import argparse
import array
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
import wave
from pathlib import Path

VOICES_DIR = Path(__file__).resolve().parent
RAW_DIR = VOICES_DIR / 'build' / 'raw'
SAMPLE_DIR = VOICES_DIR / 'build' / 'sample'
COMMON_DIR = VOICES_DIR / 'common'
EFFECTS_CATALOGUE = COMMON_DIR / 'effects.json'
EFFECTS_DIR = COMMON_DIR / 'effects'

API_BASE = 'https://api.elevenlabs.io'
# raw 16 bit little-endian mono PCM, the sample rate of the Piper recordings
OUTPUT_FORMAT = 'pcm_22050'
SAMPLE_RATE = 22050
# the sound effects API answers at 44.1 kHz whatever the requested format: ask for it explicitly
EFFECT_OUTPUT_FORMAT = 'pcm_44100'
EFFECT_SAMPLE_RATE = 44100
DEFAULT_MODEL = 'eleven_multilingual_v2'
DEFAULT_VOICE_SETTINGS = {'stability': 0.5, 'similarity_boost': 0.75, 'style': 0.0, 'use_speaker_boost': True}
# a request of the text-to-speech API takes at most 10000 characters
MAX_TEXT_CHARS = 10000
REQUEST_TIMEOUT_S = 300
MAX_RETRIES = 6
FIRST_RETRY_DELAY_S = 4.0
SAMPLE_LINE = 'attendantCabinReady'
# silence kept before and after the speech, and the amplitude below which a 16 bit sample is silent
KEPT_SILENCE_S = 0.05
SILENCE_THRESHOLD = 250


def snake_case(phrase: str) -> str:
    """Same rule as QtVoicePlayer::snakeCase: underscore before each uppercase letter or digit, then lower case"""
    return re.sub(r'([A-Z0-9])', r'_\1', phrase).lower()


def speaker_of(voice: str) -> str:
    """The speaker a voice belongs to: attendant-female and attendant-male are the flight attendant, dispatcher the dispatcher"""
    return voice.split('-')[0]


def voice_file(voice: str, phrase: str) -> str:
    return f'vcrew_{voice}_{snake_case(phrase)}.wav'


def effect_file(effect: str) -> str:
    return f'vcrew_effect_{snake_case(effect)}.wav'


def write_wav(path: Path, pcm: bytes, trim: bool, rate: int = SAMPLE_RATE) -> None:
    """Wraps raw 16 bit mono PCM as a WAV file, trimming the silence at both ends (speech only)"""
    if trim:
        samples = array.array('h', pcm[: len(pcm) // 2 * 2])
        if sys.byteorder == 'big':
            samples.byteswap()
        loud = [i for i, sample in enumerate(samples) if abs(sample) > SILENCE_THRESHOLD]
        if loud:
            margin = int(KEPT_SILENCE_S * rate)
            samples = samples[max(0, loud[0] - margin) : min(len(samples), loud[-1] + margin)]
        if sys.byteorder == 'big':
            samples.byteswap()
        pcm = samples.tobytes()
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), 'wb') as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(pcm)


class ApiError(Exception):
    pass


class Client:
    """The two ElevenLabs endpoints used here. The key is only ever put in the request header."""

    def __init__(self, key: str):
        self._key = key

    def _post(self, path: str, body: dict, output_format: str = OUTPUT_FORMAT) -> bytes:
        url = f'{API_BASE}{path}?output_format={output_format}'
        data = json.dumps(body).encode('utf-8')
        delay = FIRST_RETRY_DELAY_S
        for attempt in range(MAX_RETRIES + 1):
            request = urllib.request.Request(
                url,
                data=data,
                method='POST',
                headers={'xi-api-key': self._key, 'Content-Type': 'application/json', 'Accept': '*/*'},
            )
            try:
                with urllib.request.urlopen(request, timeout=REQUEST_TIMEOUT_S) as response:
                    return response.read()
            except urllib.error.HTTPError as error:
                detail = error.read().decode('utf-8', 'replace')[:300]
                retryable = error.code == 429 or error.code >= 500
                if not retryable or attempt == MAX_RETRIES:
                    raise ApiError(f'HTTP {error.code} {detail}') from None
                wait = float(error.headers.get('Retry-After') or delay)
                print(f'  HTTP {error.code}, retrying in {wait:.0f} s ({attempt + 1}/{MAX_RETRIES})')
            except (urllib.error.URLError, TimeoutError) as error:
                if attempt == MAX_RETRIES:
                    raise ApiError(f'network error: {error}') from None
                wait = delay
                print(f'  network error, retrying in {wait:.0f} s ({attempt + 1}/{MAX_RETRIES})')
            time.sleep(wait)
            delay *= 2
        raise ApiError('unreachable')

    def speech(self, voice_id: str, text: str, model: str, settings: dict) -> bytes:
        return self._post(f'/v1/text-to-speech/{voice_id}', {'text': text, 'model_id': model, 'voice_settings': settings})

    def sound_effect(self, prompt: str, duration_s: float) -> bytes:
        return self._post('/v1/sound-generation',
                          {'text': prompt, 'duration_seconds': duration_s, 'prompt_influence': 0.5},
                          EFFECT_OUTPUT_FORMAT)


def plan(args, catalogue: dict, lang: str) -> list[dict]:
    """The jobs: dicts with kind (speech|effect), voice, id, text/prompt, characters, final, raw (PA), exists"""
    voices = {v: c for v, c in catalogue['voices'].items() if c.get('engine') == 'elevenlabs'}
    if args.variant == 'dispatcher':
        voices = {v: c for v, c in voices.items() if v == 'dispatcher'}
    elif args.variant != 'all':
        voices = {v: c for v, c in voices.items() if v == f'attendant-{args.variant}'}
    lines = {i: l for i, l in catalogue['lines'].items() if l.get('engine') == 'elevenlabs'}
    only = [p.strip() for p in args.only.split(',') if p.strip()] if args.only else None
    effects = json.loads(EFFECTS_CATALOGUE.read_text(encoding='utf-8')).get('effects', {})
    if only:
        unknown = [p for p in only if p not in lines and p not in effects]
        if unknown:
            sys.exit(f'Unknown ElevenLabs line(s) or effect(s): {", ".join(unknown)}')

    jobs: list[dict] = []
    if args.sample:
        sample_id = args.sample
        if sample_id not in lines:
            sys.exit(f'--sample: "{sample_id}" is not an ElevenLabs line of the catalogue')
        lines = {sample_id: lines[sample_id]}
        only = None
    if not args.effects_only:
        for voice, config in voices.items():
            for phrase, line in lines.items():
                if only and phrase not in only:
                    continue
                if speaker_of(voice) != line.get('speaker', 'attendant'):
                    continue  # a line is spoken by the voices of its speaker only
                name = voice_file(voice, phrase)
                pa = line.get('channel') == 'pa'
                if args.sample:
                    final = SAMPLE_DIR / lang / voice / name
                    raw = SAMPLE_DIR / lang / voice / ('raw_' + name) if pa else None
                else:
                    final = VOICES_DIR / lang / voice / name
                    raw = RAW_DIR / lang / voice / name if pa else None
                jobs.append({'kind': 'speech', 'voice': voice, 'config': config, 'id': phrase, 'text': line['text'],
                             'characters': len(line['text']), 'channel': line.get('channel', 'interphone'),
                             'final': final, 'raw': raw, 'exists': final.is_file()})
    if (args.effects or args.effects_only) and not args.sample:
        for effect, config in effects.items():
            if only and effect not in only:
                continue
            final = EFFECTS_DIR / effect_file(effect)
            jobs.append({'kind': 'effect', 'voice': 'effects', 'id': effect, 'text': config['prompt'],
                         'duration': float(config['durationSeconds']), 'characters': 0, 'channel': '',
                         'edit': config.get('edit', {}), 'final': final, 'raw': None, 'exists': final.is_file()})
    return jobs


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--lang', default='en', help='language folder under voices/ (default: en)')
    parser.add_argument('--variant', choices=['female', 'male', 'dispatcher', 'all'], default='all',
                        help='flight attendant voice (female, male), the dispatcher, or all the voices (default)')
    parser.add_argument('--only', help='comma separated line or effect ids (default: all)')
    parser.add_argument('--effects', action='store_true', help='generate the sound effects too')
    parser.add_argument('--effects-only', action='store_true', help='generate only the sound effects')
    parser.add_argument('--force', action='store_true', help='regenerate the files that exist')
    parser.add_argument('--dry-run', action='store_true', help='list what would be generated, call nothing')
    parser.add_argument('--sample', nargs='?', const=SAMPLE_LINE, metavar='ID',
                        help=f'generate only one short line per variant (default {SAMPLE_LINE}) into voices/build/sample/')
    args = parser.parse_args()

    catalogue_path = VOICES_DIR / args.lang / 'phrases.json'
    if not catalogue_path.is_file():
        sys.exit(f'No catalogue for language "{args.lang}": {catalogue_path} not found')
    catalogue = json.loads(catalogue_path.read_text(encoding='utf-8'))
    jobs = plan(args, catalogue, args.lang)
    forced = args.force or bool(args.sample)  # a sample is always regenerated, it is not a deliverable
    for job in jobs:
        job['todo'] = forced or not job['exists']
        if job['kind'] == 'speech':
            voice_id = job['config'].get('elevenlabsVoiceId', '')
            if not voice_id or voice_id.startswith('<'):
                sys.exit(f'No "elevenlabsVoiceId" for voice "{job["voice"]}" in {catalogue_path}')
            if job['characters'] > MAX_TEXT_CHARS:
                sys.exit(f'"{job["id"]}" has {job["characters"]} characters, the API accepts {MAX_TEXT_CHARS} at most')

    todo = [j for j in jobs if j['todo']]
    if args.dry_run:
        print(f'{"voice":18} {"id":26} {"chars":>6}  {"channel":10} status')
        for job in jobs:
            status = 'generate' if job['todo'] else 'exists, skipped'
            size = f'{job["characters"]}' if job['kind'] == 'speech' else f'{job["duration"]:.1f} s'
            channel = job['channel'] or 'effect'
            print(f'{job["voice"]:18} {job["id"]:26} {size:>6}  {channel:10} {status}')
        characters = sum(j['characters'] for j in todo)
        print(f'\n{len(todo)} of {len(jobs)} files to generate: {sum(j["kind"] == "speech" for j in todo)} lines '
              f'({characters} characters in total), {sum(j["kind"] == "effect" for j in todo)} sound effects')
        return 0
    if not todo:
        print('Nothing to generate (everything exists, use --force to regenerate).')
        return 0

    key = os.environ.get('ELEVENLABS_API_KEY', '').strip()
    if not key:
        print('The environment variable ELEVENLABS_API_KEY is not set.\n'
              'Set it in your user environment (never in a file of the repository) and start a new terminal, e.g.\n'
              '  PowerShell:  $env:ELEVENLABS_API_KEY = "<your key>"   (this session only)\n'
              'Use --dry-run to see what would be generated without a key.', file=sys.stderr)
        return 2
    client = Client(key)

    pa_effect = effect_edit = None
    if any(j['raw'] is not None for j in todo):
        import pa_effect  # numpy; the loudspeaker effect of the PA lines
    if any(j['kind'] == 'effect' for j in todo):
        import effect_edit  # numpy; cut, gate, fade and level of the sound effects

    done = failed = characters = 0
    for job in todo:
        label = f'{job["voice"]}/{job["id"]}'
        try:
            if job['kind'] == 'effect':
                pcm = client.sound_effect(job['text'], job['duration'])
                raw = effect_edit.RAW_DIR / job['final'].name  # kept to edit again without the API
                write_wav(raw, pcm, trim=False, rate=EFFECT_SAMPLE_RATE)
                effect_edit.process_file(raw, job['final'], job['edit'])
            else:
                config = job['config']
                pcm = client.speech(config['elevenlabsVoiceId'], job['text'], config.get('model', DEFAULT_MODEL),
                                    config.get('voiceSettings', DEFAULT_VOICE_SETTINGS))
                characters += job['characters']
                if job['raw'] is not None:
                    write_wav(job['raw'], pcm, trim=True)
                    pa_effect.process_file(job['raw'], job['final'])
                else:
                    write_wav(job['final'], pcm, trim=True)
            with wave.open(str(job['final']), 'rb') as wav:
                seconds = wav.getnframes() / wav.getframerate()
            done += 1
            print(f'{label}: {seconds:.1f} s -> {job["final"].relative_to(VOICES_DIR)}')
        except ApiError as error:
            failed += 1
            print(f'{label}: FAILED, {error}', file=sys.stderr)
    print(f'\n{done} generated ({characters} characters sent), {failed} failed, '
          f'{len(jobs) - len(todo)} skipped (already there)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
