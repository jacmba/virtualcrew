#!/usr/bin/env python3
"""
Generates the voices of the virtual crew with the Piper speech synthesiser.

The phrases of a language are read from voices/<lang>/phrases.json (--lang, default "en"). For every voice and phrase a
16 bit mono WAV file is written to voices/<lang>/<voice>/vcrew_<voice>_<snake>.wav, where <snake> is the phrase id converted like QtVoicePlayer::snakeCase():
an underscore before every uppercase letter or digit, then lower case ("positiveRate" -> "positive_rate",
"v1" -> "v_1"). WAV files of those folders which are no longer in the catalogue are removed.

Usage:
    python -m venv voices/.venv
    voices/.venv/Scripts/pip install -r voices/requirements.txt
    voices/.venv/Scripts/python voices/generate_voices.py [--lang en] [--only id1,id2]

The Piper voice models are downloaded from huggingface.co (rhasspy/piper-voices) into voices/build/piper-models on
first use. Leading and trailing silence of every file is trimmed, keeping 30 ms.

The Piper model of every voice is declared in the "voices" object of the phrases.json of the language, e.g.
"male": {"model": "en/en_US/joe/medium/en_US-joe-medium"} (path in rhasspy/piper-voices without extension).
Voices and lines with "engine": "elevenlabs" (the cabin crew, see generate_elevenlabs.py) are skipped here.

Which voice speaks which line: the pilot voices (male, female) the lines without "speaker"; attendant-* the lines with
"speaker": "attendant"; dispatcher the lines with "speaker": "dispatcher" (see vcatalogue.py). A line is only generated
in the voices that speak it.

Synthesised text: "speak" of the line if it has one (the text respelled for the synthesiser, e.g. English read by a
Spanish voice), otherwise "text".

Optional settings of a voice in "voices": "speaker": <int> (speaker id of a multi-speaker model, e.g. es_ES-sharvard
has 0 = M, 1 = F) and "pitchSemitones": <float> (raises the pitch and the formants without changing the duration: the
phrase is synthesised slower by r = 2^(semitones/12) and resampled by 1/r; used to tell two voices that share a model
and speaker apart).

Cabin PA lines ("channel": "pa") spoken by a Piper voice are processed here with the loudspeaker effect of pa_effect.py:
the unprocessed take is kept in voices/build/raw/<lang>/<voice>/, the processed file is written to the final folder.
Only use models whose training data allows redistribution of the generated audio (English: male = en_US-joe-medium,
CC0; female = en_US-kristin-medium, public domain).
"""

import argparse
import array
import json
import sys
import urllib.request
import wave
from pathlib import Path

import numpy as np
from piper import PiperVoice, SynthesisConfig

import pa_effect
from vcatalogue import RAW_DIR, engine_of, file_name, spoken_text, speaks

VOICES_DIR = Path(__file__).resolve().parent
MODELS_DIR = VOICES_DIR / 'build' / 'piper-models'

MODEL_BASE_URL = 'https://huggingface.co/rhasspy/piper-voices/resolve/main/'

# silence kept before and after the speech, so that the parts of a composed phrase follow each other naturally
KEPT_SILENCE_S = 0.03
# amplitude below which a 16 bit sample is considered silent
SILENCE_THRESHOLD = 300
# a longer silence inside a phrase means a bad take, see synthesize()
MAX_INNER_GAP_S = 0.5
MAX_TAKES = 10
# a short text (single word...) taking longer than this is a bad take
SHORT_TEXT_CHARS = 12
SHORT_TEXT_MIN_S = 1.0
SHORT_TEXT_S_PER_CHAR = 0.15


def trim_silence(path: Path) -> None:
    """Removes the leading and trailing silence of a 16 bit mono WAV file, keeping KEPT_SILENCE_S"""
    with wave.open(str(path), 'rb') as wav:
        params = wav.getparams()
        samples = array.array('h', wav.readframes(wav.getnframes()))
    if params.sampwidth != 2 or params.nchannels != 1:
        return
    if sys.byteorder == 'big':
        samples.byteswap()
    loud = [i for i, sample in enumerate(samples) if abs(sample) > SILENCE_THRESHOLD]
    if not loud:
        return
    margin = int(KEPT_SILENCE_S * params.framerate)
    trimmed = samples[max(0, loud[0] - margin) : min(len(samples), loud[-1] + margin)]
    if sys.byteorder == 'big':
        trimmed.byteswap()
    with wave.open(str(path), 'wb') as wav:
        wav.setparams(params)
        wav.writeframes(trimmed.tobytes())


def longest_gap_s(path: Path) -> float:
    """Longest run of silence inside a (trimmed) 16 bit mono WAV file, in seconds"""
    with wave.open(str(path), 'rb') as wav:
        rate = wav.getframerate()
        samples = array.array('h', wav.readframes(wav.getnframes()))
    if sys.byteorder == 'big':
        samples.byteswap()
    longest = run = 0
    for sample in samples:
        if abs(sample) > SILENCE_THRESHOLD:
            longest = max(longest, run)
            run = 0
        else:
            run += 1
    return max(longest, run) / rate


def duration_s(path: Path) -> float:
    with wave.open(str(path), 'rb') as wav:
        return wav.getnframes() / wav.getframerate()


def pitch_ratio(semitones: float) -> float:
    return 2.0 ** (semitones / 12.0)


def synthesis_config(model: PiperVoice, config: dict) -> SynthesisConfig:
    """Speaker id and, for a pitch shift, the slower speaking rate that the resampling of shift_pitch() undoes"""
    length_scale = model.config.length_scale
    if config.get('pitchSemitones'):
        length_scale *= pitch_ratio(float(config['pitchSemitones']))
    return SynthesisConfig(speaker_id=config.get('speaker'), length_scale=length_scale)


def shift_pitch(path: Path, semitones: float) -> None:
    """Resamples a 16 bit mono WAV file by 1/r (r = 2^(semitones/12)): r times shorter, pitch and formants r times
    higher. The file was synthesised r times slower, so the duration is the one of the normal rate."""
    with wave.open(str(path), 'rb') as wav:
        params = wav.getparams()
        samples = np.frombuffer(wav.readframes(wav.getnframes()), dtype='<i2').astype(np.float64)
    ratio = pitch_ratio(semitones)
    count = max(1, int(round(len(samples) / ratio)))
    shifted = np.interp(np.arange(count) * ratio, np.arange(len(samples)), samples)
    with wave.open(str(path), 'wb') as wav:
        wav.setparams(params)
        wav.writeframes(np.clip(np.round(shifted), -32768, 32767).astype('<i2').tobytes())


def synthesize(model: PiperVoice, text: str, path: Path, config: dict) -> None:
    """Synthesizes one phrase. The medium models sometimes append babble after a very short phrase, either after a
    long silence or without any pause. Such takes are detected (long silence inside, or far too long for the text)
    and repeated, trying the final punctuation ".", "!" and "?" in turn if the text has none; the best take wins.
    config is the voice configuration ("speaker", "pitchSemitones")."""
    terminators = [''] if text[-1] in '.!?' else ['.', '!', '?']
    best: tuple[float, bytes] | None = None
    for take in range(MAX_TAKES):
        with wave.open(str(path), 'wb') as wav:
            model.synthesize_wav(text + terminators[take % len(terminators)], wav, syn_config=synthesis_config(model, config))
        if config.get('pitchSemitones'):
            shift_pitch(path, float(config['pitchSemitones']))
        trim_silence(path)
        length = duration_s(path)
        suspicious = longest_gap_s(path) > MAX_INNER_GAP_S or (
            len(text) <= SHORT_TEXT_CHARS and length > max(SHORT_TEXT_MIN_S, SHORT_TEXT_S_PER_CHAR * len(text))
        )
        if not suspicious:
            return
        if best is None or length < best[0]:
            best = (length, path.read_bytes())
    assert best is not None
    path.write_bytes(best[1])
    print(f'  warning: "{text}" still looks odd after {MAX_TAKES} takes (kept the shortest, {best[0] * 1000:.0f} ms)')


def download_model(model: str, cache: Path) -> Path:
    """Downloads a Piper model and its configuration if not cached yet"""
    cache.mkdir(parents=True, exist_ok=True)
    onnx = cache / (Path(model).name + '.onnx')
    for suffix in ('.onnx', '.onnx.json'):
        target = cache / (Path(model).name + suffix)
        if not target.exists():
            print(f'Downloading {model}{suffix}')
            urllib.request.urlretrieve(MODEL_BASE_URL + model + suffix, target)
    return onnx


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--lang', default='en', help='language folder under voices/ (default: en)')
    parser.add_argument('--only', help='comma separated phrase ids to regenerate (default: all)')
    args = parser.parse_args()

    lang_dir = VOICES_DIR / args.lang
    catalogue_path = lang_dir / 'phrases.json'
    if not catalogue_path.is_file():
        sys.exit(f'No catalogue for language "{args.lang}": {catalogue_path} not found')
    catalogue = json.loads(catalogue_path.read_text(encoding='utf-8'))
    # the ElevenLabs voices and lines are produced by generate_elevenlabs.py
    models: dict[str, dict] = {v: c for v, c in catalogue['voices'].items() if engine_of(c) == 'piper'}
    lines: dict[str, dict] = {i: l for i, l in catalogue['lines'].items() if engine_of(l) == 'piper'}
    only = [p.strip() for p in args.only.split(',') if p.strip()] if args.only else None
    if only:
        unknown = [p for p in only if p not in lines]
        if unknown:
            sys.exit(f'Unknown phrase id(s) (or produced by ElevenLabs, see generate_elevenlabs.py): {", ".join(unknown)}')
    selected = only or list(lines)

    summary = []
    for voice, voice_config in models.items():
        model_name = voice_config.get('model')
        if not model_name:
            sys.exit(f'No Piper model configured for voice "{voice}" in {catalogue_path}')
        voice_dir = lang_dir / voice
        spoken = [p for p in lines if speaks(voice, lines[p])]  # only the lines of the role of the voice
        if not spoken:
            continue
        voice_dir.mkdir(parents=True, exist_ok=True)

        # remove the files no longer in the catalogue
        expected = {file_name(voice, p) for p in spoken}
        removed = 0
        for stale in voice_dir.glob('*.wav'):
            if stale.name not in expected:
                stale.unlink()
                removed += 1
                print(f'Removed {args.lang}/{voice}/{stale.name}')

        model = PiperVoice.load(str(download_model(model_name, MODELS_DIR)))
        durations = []
        for phrase in (p for p in selected if p in spoken):
            line = lines[phrase]
            final = voice_dir / file_name(voice, phrase)
            # PA lines: the unprocessed take goes to build/raw/ and the loudspeaker effect writes the final file
            is_pa = line.get('channel') == 'pa'
            path = RAW_DIR / args.lang / voice / file_name(voice, phrase) if is_pa else final
            path.parent.mkdir(parents=True, exist_ok=True)
            synthesize(model, spoken_text(line), path, voice_config)
            if is_pa:
                pa_effect.process_file(path, final)
            with wave.open(str(final), 'rb') as wav:
                ms = round(wav.getnframes() * 1000 / wav.getframerate())
            durations.append(ms)
            print(f'{args.lang}/{voice}/{final.name}: {ms} ms' + (' (PA effect)' if is_pa else ''))
        summary.append((voice, len(durations), removed, durations))

    print()
    for voice, count, removed, durations in summary:
        total = len(list((lang_dir / voice).glob('*.wav')))
        rng = f'{min(durations)}-{max(durations)} ms' if durations else 'n/a'
        print(f'{args.lang}/{voice}: {count} generated ({rng}), {removed} removed, {total} files in folder')


if __name__ == '__main__':
    main()
