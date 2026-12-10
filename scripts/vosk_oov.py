#!/usr/bin/env python3
"""
Lists the words of a grammar that a Vosk model does not know ("Ignoring word missing in vocabulary").

Usage:  python scripts/vosk_oov.py <model folder> <word> [<word> ...]      (or the words on stdin, one per line)
Needs third_party/vosk (scripts/fetch_vosk.ps1). The engine reports the unknown words on stderr, so the script runs
itself again as a child process (--probe) with the stderr piped.
"""
import ctypes
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / 'third_party' / 'vosk' / 'bin'


def probe(model_path: str, words: list[str]) -> None:
    os.add_dll_directory(str(BIN))
    lib = ctypes.CDLL(str(BIN / 'libvosk.dll'))
    lib.vosk_model_new.restype = ctypes.c_void_p
    lib.vosk_model_new.argtypes = [ctypes.c_char_p]
    lib.vosk_recognizer_new_grm.restype = ctypes.c_void_p
    lib.vosk_recognizer_new_grm.argtypes = [ctypes.c_void_p, ctypes.c_float, ctypes.c_char_p]
    lib.vosk_set_log_level.argtypes = [ctypes.c_int]
    lib.vosk_set_log_level(0)
    model = lib.vosk_model_new(model_path.encode())
    if not model:
        sys.exit('model not loaded')
    grammar = json.dumps(words + ['[unk]'], ensure_ascii=False).encode('utf-8')
    lib.vosk_recognizer_new_grm(model, 16000.0, grammar)


def main() -> int:
    if len(sys.argv) >= 3 and sys.argv[1] == '--probe':
        probe(sys.argv[2], json.loads(Path(sys.argv[3]).read_text(encoding='utf-8')))
        return 0
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    model = sys.argv[1]
    words = sys.argv[2:] or [w.strip() for w in sys.stdin if w.strip()]
    words = sorted(set(words))
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        listing = Path(tmp) / 'words.json'
        listing.write_text(json.dumps(words, ensure_ascii=False), encoding='utf-8')
        run = subprocess.run([sys.executable, '-I', __file__, '--probe', model, str(listing)], capture_output=True)
    log = (run.stdout + run.stderr).decode('utf-8', errors='replace')
    missing = sorted(set(re.findall(r"missing in vocabulary:? '?([^'\s]+)'?", log)))
    if run.returncode != 0 and not missing:
        print(log)
        return 1
    for word in missing:
        print(word)
    print(f'{len(missing)} of {len(words)} words are not in the vocabulary', file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main())
