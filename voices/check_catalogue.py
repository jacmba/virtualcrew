#!/usr/bin/env python3
"""
Checks that the phrase ids used by the code exist in voices/<lang>/phrases.json.

Usage:  python voices/check_catalogue.py [--lang en]   (no dependencies, exit code 1 if something is missing)

A catalogue of another language than English must have exactly the line ids of the English one (voices/en/phrases.json),
with a non-empty "text", and the same "speaker", "channel" attributes (differences of "engine" are allowed: the Spanish
cabin crew is Piper); an optional "speak" (what the synthesiser reads) must be a non-empty string, and an optional "recognize" (the
language of the speech model that listens for the line, when it differs from the language of the catalogue: English
said with an accent) must be "en" or "es", and only in a catalogue of another language. Otherwise it fails.

It scans app/src/**/*.cpp and *.h for string literals and reports two kinds of findings:

- MISSING (certain-ish): a camelCase literal that is the first argument of a phrase call -- Utterance::pf( / pm(,
  respond(, say(, callout(, order( -- or the value of a field whose name contains "phrase", and that is not in the
  catalogue.
- SUSPECT (heuristic): any other literal that starts with a phrase prefix (resp, br, ap, num, rwy, alpha, pa followed
  by an uppercase letter or digit) and is not in the catalogue. The "cl" prefix is NOT checked this way, because
  "clParkingBrake"-like literals are checklist item ids, not phrases (they are only checked in a phrase call).
  Also reported: catalogue entries never mentioned as a literal in the code (UNUSED, informational, because
  phrases composed at run time such as "num" + digit are legitimately not found).

The cabin crew lines ("engine": "elevenlabs", spoken by the flight attendant) and the language independent sound effects (voices/common/effects.json) are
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
from vcatalogue import engine_of, speaks  # noqa: E402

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
    common = VOICES / 'common' / 'effects.json'
    effects = json.loads(common.read_text(encoding='utf-8')).get('effects', {}) if common.is_file() else {}
    known = set(data['lines']) | set(effects)

    # a translation has the ids and roles of the English catalogue
    problems: list[str] = []
    for phrase, line in data['lines'].items():
        if not isinstance(line.get('text'), str) or not line['text'].strip():
            problems.append(f'{phrase}: empty or missing "text"')
        if 'speak' in line and (not isinstance(line['speak'], str) or not line['speak'].strip()):
            problems.append(f'{phrase}: "speak" must be a non-empty string')
        if 'recognize' in line:
            if line['recognize'] not in ('en', 'es'):
                problems.append(f'{phrase}: "recognize" must be "en" or "es"')
            elif args.lang == 'en':
                problems.append(f'{phrase}: "recognize" only makes sense in a catalogue of another language')
    if args.lang != 'en':
        english_path = VOICES / 'en' / 'phrases.json'
        english = json.loads(english_path.read_text(encoding='utf-8'))['lines']
        problems += [f'{p}: not in the {args.lang} catalogue' for p in sorted(set(english) - set(data['lines']))]
        problems += [f'{p}: not in the English catalogue' for p in sorted(set(data['lines']) - set(english))]
        for phrase in sorted(set(english) & set(data['lines'])):
            for attribute in ('speaker', 'channel'):
                if english[phrase].get(attribute) != data['lines'][phrase].get(attribute):
                    problems.append(f'{phrase}: "{attribute}" differs from the English catalogue')
    print(f'CATALOGUE PROBLEMS (ids/attributes against English, texts): {len(problems)}')
    for problem in problems:
        print(f'  {problem}')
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

    # recordings not generated yet (informational): the ElevenLabs ones are listed, the Piper ones counted
    not_generated = []
    piper_missing: dict[str, int] = {}
    for voice, config in data['voices'].items():
        for phrase, line in data['lines'].items():
            if not speaks(voice, line) or engine_of(line) != engine_of(config):
                continue  # a voice only records the lines of its role, with the engine of the line
            if (VOICES / args.lang / voice / file_name(voice, phrase)).is_file():
                continue
            if engine_of(config) == 'elevenlabs':
                not_generated.append(f'{voice}/{phrase}')
            else:
                piper_missing[voice] = piper_missing.get(voice, 0) + 1
    for effect in effects:  # language independent: voices/common/effects.json
        if not (VOICES / 'common' / 'effects' / f'vcrew_effect_{snake_case(effect)}.wav').is_file():
            not_generated.append(f'common/effects/{effect}')
    print(f'CABIN RECORDINGS NOT GENERATED (ElevenLabs, informational: the app uses the other flight attendant voice, or silence): {len(not_generated)}')
    if not_generated:
        print('  ' + ', '.join(not_generated))
    for voice, count in piper_missing.items():
        print(f'PIPER RECORDINGS NOT GENERATED (informational, generate_voices.py --lang {args.lang}): {voice}: {count}')
    return 1 if missing or problems else 0


if __name__ == '__main__':
    sys.exit(main())
