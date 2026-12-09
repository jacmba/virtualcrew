"""
Edits the sound effects of the virtual crew after their generation: cut, noise gate, fade out and level.

The raw effect, as ElevenLabs produced it, is kept in the git-ignored voices/build/raw/effects/ folder; the edited one is
written to voices/effects/. The edit of each effect comes from the "edit" object of its entry in the "effects" section
of the catalogue (all fields optional):

    "edit": {"start": 0.15, "end": 1.8, "fadeOut": 0.15, "gateDb": -33, "peakDb": -6}

    start, end   seconds of the raw recording to keep (default: all of it)
    segments     instead of start/end: [[start, end], ...] pieces of the raw recording joined in this order
                 (e.g. to bring three knocks closer together)
    notes        instead: [{"ratio": 0.6, "at": 0.0}, ...] the raw recording played as notes, each pitched by its
                 ratio, started at "at" seconds and damped with "noteDecay" seconds (default 0.3); "end" is the length
                 (e.g. a hi-lo "ding-dong" chime from a single "ding")
    fadeOut      seconds of linear fade at the end (default 0.05, avoids a click)
    gateDb       noise gate: the passages quieter than this (RMS, dBFS) are attenuated by 30 dB (default: no gate)
    peakDb       the peak is normalised to this level in dBFS (default: unchanged)

Always starting from the raw recording makes it idempotent. Without arguments it edits every effect of the catalogue
that has a raw recording; a raw recording missing is first taken from the current final file.

    python voices/effect_edit.py [--lang en] [--only doorKnock,paChime]
"""
import argparse
import json
import shutil
import sys
import wave
from pathlib import Path

import numpy as np

VOICES_DIR = Path(__file__).resolve().parent
RAW_DIR = VOICES_DIR / 'build' / 'raw' / 'effects'
EFFECTS_DIR = VOICES_DIR / 'effects'


def snake_case(phrase: str) -> str:
    out = []
    for char in phrase:
        out.append('_' + char.lower() if char.isupper() or char.isdigit() else char)
    return ''.join(out)


def effect_file(effect: str) -> str:
    return f'vcrew_effect_{snake_case(effect)}.wav'


def read_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), 'rb') as wav:
        if wav.getsampwidth() != 2 or wav.getnchannels() != 1:
            sys.exit(f'{path}: 16 bit mono expected')
        rate = wav.getframerate()
        samples = np.frombuffer(wav.readframes(wav.getnframes()), dtype='<i2').astype(np.float64) / 32768.0
    return samples, rate


def write_wav(path: Path, samples: np.ndarray, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = (np.clip(samples, -1.0, 1.0) * 32767.0).round().astype('<i2')
    with wave.open(str(path), 'wb') as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(pcm.tobytes())


def splice(samples: np.ndarray, rate: int, segments: list) -> np.ndarray:
    """Joins the [start, end] pieces (seconds), each with 5 ms fades so the joints do not click"""
    pieces = []
    ramp = max(1, int(0.005 * rate))
    for start, end in segments:
        piece = samples[max(0, int(start * rate)):min(len(samples), int(end * rate))].copy()
        n = min(ramp, len(piece) // 2)
        if n:
            piece[:n] *= np.linspace(0.0, 1.0, n)
            piece[-n:] *= np.linspace(1.0, 0.0, n)
        pieces.append(piece)
    return np.concatenate(pieces) if pieces else samples[:0].copy()


def notes(samples: np.ndarray, rate: int, spec: dict) -> np.ndarray:
    """Plays the raw recording as several notes: each one pitched by its ratio (resampling), started at its time and
    damped (exponential decay, no ring), e.g. a hi-lo chime from a single "ding"""
    decay = float(spec.get('noteDecay', 0.3))
    length = int(float(spec.get('end', 2.0)) * rate)
    out = np.zeros(length)
    for note in spec['notes']:
        ratio, at = float(note['ratio']), int(float(note.get('at', 0.0)) * rate)
        if at >= length:
            continue
        pitched = np.interp(np.arange(0, len(samples) - 1, ratio), np.arange(len(samples)), samples)[: length - at]
        pitched *= np.exp(-np.arange(len(pitched)) / (decay * rate))
        out[at : at + len(pitched)] += pitched
    return out


def edit(samples: np.ndarray, rate: int, spec: dict) -> np.ndarray:
    if 'notes' in spec:
        out = notes(samples, rate, spec)
    elif 'segments' in spec:
        out = splice(samples, rate, spec['segments'])
    else:
        start = int(float(spec.get('start', 0.0)) * rate)
        end = int(float(spec['end']) * rate) if 'end' in spec else len(samples)
        out = samples[max(0, start):min(len(samples), end)].copy()

    if 'gateDb' in spec and len(out):
        window = max(1, int(0.02 * rate))
        power = np.convolve(out ** 2, np.ones(window) / window, mode='same')
        level = 10.0 * np.log10(power + 1e-12)
        gain = np.where(level < float(spec['gateDb']), 10.0 ** (-30.0 / 20.0), 1.0)
        smooth = max(1, int(0.01 * rate))  # 10 ms, no clicks at the gate edges
        gain = np.convolve(gain, np.ones(smooth) / smooth, mode='same')
        out *= gain

    fade = min(len(out), int(float(spec.get('fadeOut', 0.05)) * rate))
    if fade > 0:
        out[-fade:] *= np.linspace(1.0, 0.0, fade)

    if 'peakDb' in spec and len(out):
        peak = np.abs(out).max()
        if peak > 0:
            out *= 10.0 ** (float(spec['peakDb']) / 20.0) / peak
    return out


def process_file(raw: Path, final: Path, spec: dict) -> None:
    samples, rate = read_wav(raw)
    write_wav(final, edit(samples, rate, spec), rate)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--lang', default='en', help='catalogue with the effects (default: en)')
    parser.add_argument('--only', help='comma separated effect ids (default: all)')
    args = parser.parse_args()
    catalogue = json.loads((VOICES_DIR / args.lang / 'phrases.json').read_text(encoding='utf-8'))
    only = set(args.only.split(',')) if args.only else None
    for effect, config in catalogue.get('effects', {}).items():
        if only and effect not in only:
            continue
        raw, final = RAW_DIR / effect_file(effect), EFFECTS_DIR / effect_file(effect)
        if not raw.is_file():
            if not final.is_file():
                print(f'{effect}: no recording, skipped')
                continue
            raw.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(final, raw)  # the current file becomes the raw one, before any edit
        process_file(raw, final, config.get('edit', {}))
        with wave.open(str(final), 'rb') as wav:
            print(f'{effect}: {wav.getnframes() / wav.getframerate():.2f} s -> {final.relative_to(VOICES_DIR)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
