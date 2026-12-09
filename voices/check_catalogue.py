#!/usr/bin/env python3
"""
Checks that the phrase ids used by the code exist in voices/<lang>/phrases.json.

Usage:  python voices/check_catalogue.py [--lang en]   (no dependencies, exit code 1 if something is missing)

It scans app/src/**/*.cpp and *.h for string literals and reports two kinds of findings:

- MISSING (certain-ish): a camelCase literal that is the first argument of a phrase call -- Utterance::pf( / pm(,
  respond(, say(, callout(, order( -- or the value of a field whose name contains "phrase", and that is not in the
  catalogue.
- SUSPECT (heuristic): any other literal that starts with a phrase prefix (resp, br, ap, num, rwy, alpha, pa followed
  by an uppercase letter or digit) and is not in the catalogue. The "cl" prefix is NOT checked this way, because
  "clParkingBrake"-like literals are checklist item ids, not phrases (they are only checked in a phrase call).
  Also reported: catalogue entries never mentioned as a literal in the code (UNUSED, informational, because
  phrases composed at run time such as "num" + digit are legitimately not found).

The cabin crew lines ("engine": "elevenlabs", spoken by the flight attendant) and the sound effects ("effects") are
checked like the others (calls Utterance::interphone( / pa( / dispatcher( / effect( / cabinEffect(, and the helpers announce( / call(
of the cabin monitor). Their recordings are produced later with generate_elevenlabs.py: the ones still missing are
listed apart (CABIN RECORDINGS NOT GENERATED), informational, they never make the check fail.

Limits: it is a regex scan, not a C++ parser. Phrase ids built at run time ("alpha" + letter), passed through
variables, or in calls it does not know about are not seen; literals in comments are scanned too; multi-line calls
are handled only if the literal follows the opening parenthesis (whitespace/newlines allowed).
"""

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'app' / 'src'
VOICES = ROOT / 'voices'

ID = r'[a-z][a-z0-9]*(?:[A-Z0-9][a-z0-9]*)*'
CALL = re.compile(r'\b(?:Utterance::)?(?:pf|pm|interphone|pa|dispatcher|effect|cabinEffect|respond|say|callout|order|phrase\w*)\s*\(\s*"(' + ID + r')"')
# helpers of the cabin monitor: announce(output, "phrase"), call(output, "phrase")
HELPER = re.compile(r'\b(?:announce|call)\s*\(\s*\w+\s*,\s*"(' + ID + r')"')
CALL_TERNARY = re.compile(r'\b(?:Utterance::)?(?:pf|pm|respond|say|callout|order)\s*\([^;"]*\?\s*"(' + ID + r')"\s*:\s*"(' + ID + r')"')
FIELD = re.compile(r'\b\w*[Pp]hrase\w*\s*=\s*"(' + ID + r')"')
PREFIXED = re.compile(r'"((?:resp|br|ap|num|rwy|alpha|pa)(?:[A-Z0-9][A-Za-z0-9]*))"')
ANY_LITERAL = re.compile(r'"(' + ID + r')"')


def snake_case(phrase: str) -> str:
    """Same rule as QtVoicePlayer::snakeCase"""
    return re.sub(r'([A-Z0-9])', r'_\1', phrase).lower()


def file_name(voice: str, phrase: str) -> str:
    return f'vcrew_{voice}_{snake_case(phrase)}.wav'


def line_of(text: str, pos: int) -> int:
    return text.count('\n', 0, pos) + 1


def main() -> int:
    parser = argparse.ArgumentParser(description='Checks the phrase ids used by the code against a language catalogue')
    parser.add_argument('--lang', default='en', help='language folder under voices/ (default: en)')
    args = parser.parse_args()
    catalogue = VOICES / args.lang / 'phrases.json'
    if not catalogue.is_file():
        print(f'No catalogue for language "{args.lang}": {catalogue} not found')
        return 2
    data = json.loads(catalogue.read_text(encoding='utf-8'))
    known = set(data['lines']) | set(data.get('effects', {}))
    missing: dict[str, list[str]] = {}
    suspect: dict[str, list[str]] = {}
    seen: set[str] = set()

    for path in sorted(SRC.rglob('*')):
        if path.suffix not in ('.cpp', '.h'):
            continue
        text = path.read_text(encoding='utf-8', errors='ignore')
        rel = path.relative_to(ROOT).as_posix()
        seen.update(m.group(1) for m in ANY_LITERAL.finditer(text))

        certain = set()
        for regex in (CALL, CALL_TERNARY, FIELD, HELPER):
            for m in regex.finditer(text):
                for group in m.groups():
                    if group and group not in known:
                        certain.add((group, line_of(text, m.start())))
        for phrase, line in certain:
            missing.setdefault(phrase, []).append(f'{rel}:{line}')
        flagged = {phrase for phrase, _ in certain}

        for m in PREFIXED.finditer(text):
            phrase = m.group(1)
            if phrase not in known and phrase not in flagged:
                suspect.setdefault(phrase, []).append(f'{rel}:{line_of(text, m.start())}')

    def show(title: str, found: dict[str, list[str]]) -> None:
        print(f'{title}: {len(found)}')
        for phrase, places in sorted(found.items()):
            print(f'  {phrase}  ({", ".join(places[:3])}{" ..." if len(places) > 3 else ""})')

    show('MISSING (phrase calls with an id not in the catalogue)', missing)
    show('SUSPECT (phrase-like literals not in the catalogue)', {k: v for k, v in suspect.items() if k not in missing})
    unused = sorted(known - seen)
    print(f'UNUSED (catalogue ids never written as a literal in app/src, informational): {len(unused)}')
    if unused:
        print('  ' + ', '.join(unused))

    # the cabin crew recordings, produced with ElevenLabs later: informational
    not_generated = []
    for voice, config in data['voices'].items():
        if config.get('engine') != 'elevenlabs':
            continue
        for phrase, line in data['lines'].items():
            if line.get('speaker', 'attendant') != voice.split('-')[0]:
                continue  # the lines of the dispatcher are not recorded in the voices of the flight attendant
            if line.get('engine') == 'elevenlabs' and not (VOICES / args.lang / voice / file_name(voice, phrase)).is_file():
                not_generated.append(f'{voice}/{phrase}')
    for effect in data.get('effects', {}):
        if not (VOICES / 'effects' / f'vcrew_effect_{snake_case(effect)}.wav').is_file():
            not_generated.append(f'effects/{effect}')
    print(f'CABIN RECORDINGS NOT GENERATED (ElevenLabs, informational: the app uses the other flight attendant voice, or silence): {len(not_generated)}')
    if not_generated:
        print('  ' + ', '.join(not_generated))
    return 1 if missing else 0


if __name__ == '__main__':
    sys.exit(main())
