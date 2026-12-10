#!/usr/bin/env python3
"""
Makes the cabin PA lines of the catalogue sound like they are spoken through the loudspeakers of an airliner cabin.

The lines of voices/<lang>/phrases.json with "channel": "pa" (whatever their engine: ElevenLabs or Piper) get a loudspeaker effect:
band-pass 300-3400 Hz (a small speaker and a telephone-like channel), light compression, light saturation and a short
small-room reverb. The lines with "channel": "interphone" (the flight attendant talking to the cockpit) are not
processed: they are heard as they are generated.

The processing is idempotent: it always starts from the unprocessed ("raw") recording, which is kept in the git-ignored
voices/build/raw/<lang>/<voice>/ folder (generate_elevenlabs.py writes the PA lines there; generate_voices.py does the same
for the PA lines of the Piper voices and calls process_file() itself, so for them this script is only needed to tune the effect), and writes the processed
file to the final folder voices/<lang>/<voice>/. Running the script twice gives the same files. If there is no raw
recording yet but the final file exists (a file put there by hand), the final file is copied to the raw folder first
and taken as the unprocessed recording.

Only the voices that speak a line process it (the flight attendant voices the "speaker": "attendant" lines).

Usage (after generate_elevenlabs.py / generate_voices.py):
    python voices/pa_effect.py [--lang en] [--voice attendant-female] [--only id1,id2]
    python voices/pa_effect.py --input raw.wav --output processed.wav      (one file, to try the effect)

Needs numpy only (already installed with piper-tts, see requirements.txt). 16 bit mono or stereo WAV input; the output
is 16 bit mono with the sample rate of the input.
"""

import argparse
import json
import shutil
import sys
import wave
from pathlib import Path

import numpy as np

from vcatalogue import RAW_DIR, VOICES_DIR, file_name, speaks

# band of a cabin loudspeaker
HIGH_PASS_HZ = 300.0
LOW_PASS_HZ = 3400.0
FILTER_ORDER = 4
# compressor: static curve on a short RMS envelope
COMPRESSOR_THRESHOLD_DB = -26.0
COMPRESSOR_RATIO = 3.0
COMPRESSOR_ENVELOPE_S = 0.02
COMPRESSOR_SMOOTHING_S = 0.06
# saturation: tanh soft clipper, drive > 1 adds a little harmonic grit
SATURATION_DRIVE = 2.2
# small room: pre-delay, reverberation time, level of the reverb relative to the dry signal
REVERB_PRE_DELAY_S = 0.012
REVERB_RT60_S = 0.35
REVERB_WET = 0.16
REVERB_SEED = 20240737
# output peak, as a fraction of full scale
PEAK = 0.89


def read_wav(path: Path) -> tuple[np.ndarray, int]:
    """The samples of a 16 bit WAV file as floats in [-1, 1] (mono: channels are averaged) and its sample rate"""
    with wave.open(str(path), 'rb') as wav:
        if wav.getsampwidth() != 2:
            raise ValueError(f'{path}: only 16 bit WAV files are supported')
        rate = wav.getframerate()
        channels = wav.getnchannels()
        data = np.frombuffer(wav.readframes(wav.getnframes()), dtype='<i2').astype(np.float64) / 32768.0
    if channels > 1:
        data = data.reshape(-1, channels).mean(axis=1)
    return data, rate


def write_wav(path: Path, samples: np.ndarray, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(np.round(samples * 32767.0), -32768, 32767).astype('<i2')
    with wave.open(str(path), 'wb') as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(pcm.tobytes())


def band_pass(x: np.ndarray, rate: int) -> np.ndarray:
    """Zero-phase Butterworth-shaped band-pass applied in the frequency domain"""
    spectrum = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), 1.0 / rate)
    freqs[0] = 1e-6
    high = 1.0 / np.sqrt(1.0 + (HIGH_PASS_HZ / freqs) ** (2 * FILTER_ORDER))
    low = 1.0 / np.sqrt(1.0 + (freqs / LOW_PASS_HZ) ** (2 * FILTER_ORDER))
    return np.fft.irfft(spectrum * high * low, n=len(x))


def moving_average(x: np.ndarray, length: int) -> np.ndarray:
    length = max(1, length)
    padded = np.pad(x, (length // 2, length - 1 - length // 2), mode='edge')
    csum = np.cumsum(np.insert(padded, 0, 0.0))
    return (csum[length:] - csum[:-length]) / length


def compress(x: np.ndarray, rate: int) -> np.ndarray:
    """Feed-forward compressor on a short RMS envelope (vectorised), with make-up gain bringing the peaks back"""
    envelope = np.sqrt(moving_average(x * x, int(COMPRESSOR_ENVELOPE_S * rate)) + 1e-12)
    level_db = 20.0 * np.log10(envelope)
    reduction_db = np.where(level_db > COMPRESSOR_THRESHOLD_DB,
                            (level_db - COMPRESSOR_THRESHOLD_DB) * (1.0 - 1.0 / COMPRESSOR_RATIO), 0.0)
    gain = 10.0 ** (-moving_average(reduction_db, int(COMPRESSOR_SMOOTHING_S * rate)) / 20.0)
    y = x * gain
    peak = np.max(np.abs(y))
    return y / peak * np.max(np.abs(x)) if peak > 0 else y


def saturate(x: np.ndarray) -> np.ndarray:
    peak = np.max(np.abs(x))
    if peak == 0:
        return x
    return np.tanh(SATURATION_DRIVE * x / peak) / np.tanh(SATURATION_DRIVE) * peak


def room_impulse_response(rate: int) -> np.ndarray:
    """A small room: pre-delay, a few early reflections and an exponentially decaying noise tail (deterministic)"""
    rng = np.random.default_rng(REVERB_SEED)
    length = int((REVERB_PRE_DELAY_S + REVERB_RT60_S * 1.2) * rate)
    t = np.arange(length) / rate
    tail = rng.standard_normal(length) * 10.0 ** (-3.0 * np.maximum(t - REVERB_PRE_DELAY_S, 0) / REVERB_RT60_S)
    tail[t < REVERB_PRE_DELAY_S] = 0.0
    tail *= 0.35
    # early reflections of the walls and the ceiling of a cabin
    for delay_s, level in ((0.014, 0.55), (0.021, 0.40), (0.029, 0.30), (0.037, 0.22)):
        tail[int(delay_s * rate)] += level
    ir = band_pass(tail, rate)  # the room is heard through the same loudspeaker band
    return ir / np.sqrt(np.sum(ir * ir))


def reverb(x: np.ndarray, rate: int) -> np.ndarray:
    ir = room_impulse_response(rate)
    size = len(x) + len(ir) - 1
    fast = 1 << (size - 1).bit_length()
    wet = np.fft.irfft(np.fft.rfft(x, fast) * np.fft.rfft(ir, fast), fast)[:size]
    dry = np.pad(x, (0, size - len(x)))
    # the wet signal is scaled to the level of the dry one
    scale = np.sqrt(np.mean(dry * dry) / max(np.mean(wet * wet), 1e-12))
    return dry + REVERB_WET * scale * wet


def pa_effect(samples: np.ndarray, rate: int) -> np.ndarray:
    """The loudspeaker effect: band-pass, compression, light saturation, small-room reverb, normalised"""
    if len(samples) == 0:
        return samples
    y = band_pass(samples, rate)
    y = compress(y, rate)
    y = saturate(y)
    y = reverb(y, rate)
    y = band_pass(y, rate)
    peak = np.max(np.abs(y))
    return y / peak * PEAK if peak > 0 else y


def process_file(source: Path, target: Path) -> None:
    samples, rate = read_wav(source)
    write_wav(target, pa_effect(samples, rate), rate)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--lang', default='en', help='language folder under voices/ (default: en)')
    parser.add_argument('--voice', help='only this voice, e.g. attendant-female (default: every voice that speaks a PA line)')
    parser.add_argument('--only', help='comma separated phrase ids (default: every PA line)')
    parser.add_argument('--input', type=Path, help='process this one WAV file ...')
    parser.add_argument('--output', type=Path, help='... into this file')
    args = parser.parse_args()

    if args.input or args.output:
        if not (args.input and args.output):
            sys.exit('--input and --output go together')
        process_file(args.input, args.output)
        print(f'{args.input} -> {args.output}')
        return 0

    catalogue_path = VOICES_DIR / args.lang / 'phrases.json'
    if not catalogue_path.is_file():
        sys.exit(f'No catalogue for language "{args.lang}": {catalogue_path} not found')
    catalogue = json.loads(catalogue_path.read_text(encoding='utf-8'))
    pa_lines = [i for i, l in catalogue['lines'].items() if l.get('channel') == 'pa']
    voices = [v for v in catalogue['voices'] if any(speaks(v, catalogue['lines'][i]) for i in pa_lines)]
    if args.voice:
        if args.voice not in voices:
            sys.exit(f'"{args.voice}" is not a voice of the catalogue speaking PA lines ({", ".join(voices)})')
        voices = [args.voice]
    if args.only:
        wanted = [p.strip() for p in args.only.split(',') if p.strip()]
        unknown = [p for p in wanted if p not in pa_lines]
        if unknown:
            sys.exit(f'Not PA line(s) of the catalogue: {", ".join(unknown)}')
        pa_lines = wanted

    done = missing = 0
    for voice in voices:
        for phrase in (p for p in pa_lines if speaks(voice, catalogue['lines'][p])):
            name = file_name(voice, phrase)
            raw = RAW_DIR / args.lang / voice / name
            final = VOICES_DIR / args.lang / voice / name
            if not raw.is_file():
                if not final.is_file():
                    missing += 1
                    continue
                raw.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(final, raw)
                print(f'{args.lang}/{voice}/{name}: no raw recording, the final file is taken as the raw one')
            process_file(raw, final)
            done += 1
            print(f'{args.lang}/{voice}/{name}')
    print(f'\n{done} processed, {missing} PA recordings not generated yet')
    return 0


if __name__ == '__main__':
    sys.exit(main())
