---
name: add-voice-phrase
description: Use when a new spoken line (callout, order, response, briefing word, cabin or dispatcher line) is needed by the code, or when a recording must be added or regenerated in voices/en and voices/es.
---

# Add a voice phrase

Catalogue: `voices/<lang>/phrases.json` (`en` is the reference; `es` must have exactly the same ids). Files:
`voices/<lang>/<voice>/vcrew_<voice>_<snake_case_id>.wav` (committed). Details: `voices/README.md`.

1. Pick a camelCase id, check it is not taken: `grep -n '"myId"' voices/en/phrases.json`.
2. English: add `"myId": { "text": "What is said." }` to `voices/en/phrases.json`. Spell numbers and abbreviations the way they
   are pronounced ("Vee one.", "R T O."). Cabin and dispatcher lines also need `speaker` (`attendant` / `dispatcher`),
   `engine` and `channel` like their neighbours.
3. Spanish (`voices/es/phrases.json`), same id:
   - Callout, order, conversation, number: Spanish `text` ("comandante", never "capitan"; Spanish from Spain).
   - Checklist item, response, mode name or FMA call: English. `"text"` is the English original, `"speak"` the English
     respelled with Spanish spelling ("Flight deck door?" -> "¿Flait dek dor?"), and `"recognize": "en"` so the English
     Vosk model listens for it. Same for acronyms spelled as letters.
4. Generate (Piper, captain/FO and the Spanish cabin voices), from the repo root:
   `voices\.venv\Scripts\python voices\generate_voices.py --lang en --only myId` and the same with `--lang es`.
   First time: `python -m venv voices\.venv` and `voices\.venv\Scripts\pip install -r voices\requirements.txt`.
   English cabin crew, dispatcher and effects use ElevenLabs (`voices/generate_elevenlabs.py --dry-run --only myId` first;
   free quota is about 10,000 characters a month; key in the user environment variable `ELEVENLABS_API_KEY`, never print it).
5. Check: `python voices\check_catalogue.py --lang en` and `--lang es` (ids used in `app/src` exist, es matches en).
6. Use it in code as a `PhraseId`: `Utterance::pf("myId")` / `pm(...)`, `callout`, `order`, `respond`, `say` (see
   `app/src/domain/Utterance.h`). The id is the literal string; no enum to extend.
7. Listen to the new WAV files if possible; if a short phrase babbles, change its `text` (final `!`) and regenerate.
8. Tests: the flight tests (`app/tests/aircraft`) and `PhrasesTest` should still pass; add an assertion for the new phrase where
   the behaviour is tested. Note the change in `CHANGELOG.md` and in the manual if the user hears it.
9. Keep CRLF in `phrases.json`; the WAV files and `phrases.json` are committed by the user, not by you.
