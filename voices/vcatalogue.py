"""Shared helpers of the voice scripts: file names, and which voice speaks which line of a catalogue."""

import json
import re
import sys
from pathlib import Path

VOICES_DIR = Path(__file__).resolve().parent
RAW_DIR = VOICES_DIR / 'build' / 'raw'


def snake_case(phrase: str) -> str:
    """Same rule as QtVoicePlayer::snakeCase: underscore before each uppercase letter or digit, then lower case"""
    return re.sub(r'([A-Z0-9])', r'_\1', phrase).lower()


def file_name(voice: str, phrase: str) -> str:
    return f'vcrew_{voice}_{snake_case(phrase)}.wav'


def load_catalogue(lang: str) -> dict:
    path = VOICES_DIR / lang / 'phrases.json'
    if not path.is_file():
        sys.exit(f'No catalogue for language "{lang}": {path} not found')
    return json.loads(path.read_text(encoding='utf-8'))


def voice_role(voice: str) -> str:
    """Who a voice is: "attendant" (attendant-female, attendant-male), "dispatcher", otherwise "crew" (the pilots)"""
    if voice.startswith('attendant'):
        return 'attendant'
    return 'dispatcher' if voice == 'dispatcher' else 'crew'


def line_role(line: dict) -> str:
    """The "speaker" of a line; the lines without one are said by the pilots"""
    return line.get('speaker', 'crew')


def speaks(voice: str, line: dict) -> bool:
    """A voice speaks the lines of its role only (pilot voices: crew lines, attendant-*: attendant lines...)"""
    return voice_role(voice) == line_role(line)


def engine_of(config: dict) -> str:
    """"piper" (default) or "elevenlabs", of a voice or of a line"""
    return config.get('engine', 'piper')


def spoken_text(line: dict) -> str:
    """What the synthesiser reads: "speak" if the line has it (respelled text), otherwise "text" """
    return line.get('speak') or line['text']
