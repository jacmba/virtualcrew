# Voices of the virtual crew

Voice recordings of the crew (captain/first officer phrases, checklist responses, briefing, PA, numbers, alphabet),
generated with the [Piper](https://github.com/OHF-Voice/piper1-gpl) speech synthesiser, and of the cabin crew (the
flight attendant: interphone calls and cabin announcements) and the cabin sound effects, generated with
[ElevenLabs](https://elevenlabs.io), plus the dispatcher voice ("Brian", folder `<lang>/dispatcher/`, ElevenLabs; not a pilot voice) (see [Cabin crew](#cabin-crew-voices-and-sound-effects)).

## Contents

Everything language-specific lives in a folder per language, named with the language code (`en`, `es`, later `de`...):

| Path | What |
| --- | --- |
| `<lang>/phrases.json` | Single source of the phrases of the language: `language` (`code`, readable `name`), `voices` (voice -> `{ "model": <Piper model> }`, or `{ "engine": "elevenlabs", "elevenlabsVoiceId": ... }` for the flight attendant), `lines` (id -> `{text}`, the cabin lines also `speaker`, `engine`, `channel`) and nothing about the sound effects (language independent, see `common/`). `text` is the real text of the phrase (shown in the app, used by the voice recognition) and, unless the line has `speak`, what is spoken, written for the synthesiser. Optional `speak`: what the synthesiser reads instead (see [Display text and synthesis text](#display-text-and-synthesis-text)). Optional `recognize` (`"en"`/`"es"`): the speech model that listens for the line when it is not the language of the catalogue (see [Voice recognition in a non-English catalogue](#voice-recognition-in-a-non-english-catalogue)). Optional top-level `bilingualPa: true` (see [Spanish](#spanish-es)). A voice may also have `speaker` and `pitchSemitones`. |
| `<lang>/male/`, `<lang>/female/` | Generated WAV files of the pilots (16-bit mono, 22.05 kHz, silence trimmed). Committed, the app plays them. |
| `<lang>/attendant-female/`, `<lang>/attendant-male/` | The flight attendant (ElevenLabs), two voices to choose from in the settings. |
| `common/effects.json` | Catalogue of the language independent sound effects: `effects` (id -> `{prompt, durationSeconds, edit}`). |
| `common/effects/` | Sound effects shared by all the languages (`vcrew_effect_<snake>.wav`): door knock, PA chime, interphone chime. |
| `generate_voices.py` | Piper generator: `<lang>/phrases.json` -> WAV files (`--lang`, default `en`). Skips the ElevenLabs voices and lines; every voice only generates the lines of its role; applies the PA effect to the Piper PA lines. |
| `vcatalogue.py` | Helpers shared by the scripts (file names, which voice speaks which line). |
| `generate_elevenlabs.py` | ElevenLabs generator of the cabin crew lines and the sound effects. |
| `pa_effect.py` | Loudspeaker effect of the cabin PA lines (band-pass, compression, saturation, small-room reverb). |
| `effect_edit.py` | Cut, noise gate, fade out and level of the sound effects, from the `edit` object of each effect in the catalogue. The raw effects are kept in `voices/build/raw/common/effects/`; run it again after changing an `edit`, no API call. |
| `check_catalogue.py` | Checks that the phrase ids used in `app/src` exist in `<lang>/phrases.json` (`--lang`, default `en`); lists the recordings not generated yet. A non-English catalogue must have the same line ids, `speaker` and `channel` as the English one; an optional `recognize` must be `"en"` or `"es"`. |
| `requirements.txt` | Python dependencies (`piper-tts==1.8.0`, `numpy`). |
| `.venv/`, `build/` | Local virtual environment and downloaded models (git-ignored). |

The app offers as "Voice language" (settings) every folder of `voices/` that contains a `phrases.json`, named by
`language.name`. If the language of the settings is not installed it falls back to `en`.

## File naming

The app plays `voices/<lang>/<voice>/vcrew_<voice>_<snake>.wav`. `<snake>` is the phrase id with an underscore inserted
before every uppercase letter or digit, then lower-cased (`QtVoicePlayer::snakeCase`):

| id | file (language `en`) |
| --- | --- |
| `positiveRate` | `en/male/vcrew_male_positive_rate.wav` |
| `v1` | `en/male/vcrew_male_v_1.wav` |
| `attendantDescent` (flight attendant, female) | `en/attendant-female/vcrew_attendant-female_attendant_descent.wav` |
| `doorKnock` (effect) | `common/effects/vcrew_effect_door_knock.wav` |
| `alphaA` | `en/male/vcrew_male_alpha_a.wav` |
| `flapsOne` | `en/female/vcrew_female_flaps_one.wav` |

## Setup

```
python -m venv voices/.venv
voices/.venv/Scripts/pip install -r voices/requirements.txt
voices/.venv/Scripts/python voices/generate_voices.py --lang en
```

(Linux/macOS: `voices/.venv/bin/...`.) The first run downloads the Piper models of the language from huggingface.co
(rhasspy/piper-voices) into `voices/build/piper-models`. Generating everything takes a few minutes.

## Adding or changing a phrase

1. Edit `<lang>/phrases.json`: add `"myPhraseId": { "text": "What is said." }` (camelCase id; spell out numbers and
   abbreviations the way they should be pronounced, e.g. `"Vee one."`, `"R T O."`).
2. `voices/.venv/Scripts/python voices/generate_voices.py --lang <lang> --only myPhraseId` (several ids separated by
   commas; without `--only` everything is regenerated).
3. Optionally `python voices/check_catalogue.py --lang <lang>` to verify the code only uses ids of the catalogue.
4. Commit `phrases.json` and the new WAV files of the voice folders.

Files of the voice folders that are no longer in `phrases.json` are deleted by the generator. Very short phrases
sometimes make the medium models babble after the word; the generator detects this, retries and tries other final
punctuation. If a phrase still sounds wrong, change its `text` (e.g. add a final `!`) and regenerate it.

## Display text and synthesis text

A line may have an optional `"speak"` field: what the synthesiser reads. `"text"` stays the real text (shown in the app,
used for the voice recognition grammar). `generate_voices.py` synthesises `speak` when present, otherwise `text`.
In Spanish the checklist rows are English: `text` is the English original and `speak` is the English respelled with
Spanish spelling ("Flight deck door?" -> "¿Flait dek dor?"), so the Spanish voice reads English with a Spanish accent.

## Voice settings: models, speakers, pitch, roles

Each entry of `voices` in `phrases.json` is a Piper voice (`"model"`, no `engine` or `"engine": "piper"`) or an ElevenLabs
voice (`"engine": "elevenlabs"`). Optional fields of a Piper voice:

- `"speaker": <int>`: speaker id of a multi-speaker model (`es_ES-sharvard-medium`: 0 = M, 1 = F).
- `"pitchSemitones": <float>`: raises (or lowers) the pitch and formants **without changing the duration**. The phrase is
  synthesised slower by r = 2^(semitones/12) (`length_scale`) and the result is resampled by 1/r, before trimming and the
  PA effect. It tells apart two voices that share a model and speaker (Spanish `attendant-female` is `female` + 2 semitones).

Which voice speaks which line: the pilot voices (`male`, `female`) the lines without `speaker`; `attendant-*` the lines with
`"speaker": "attendant"`; `dispatcher` the lines with `"speaker": "dispatcher"`. A line is only generated for the voices
that speak it, and only if its `engine` is the engine of the voice. The lines of a Piper voice with `"channel": "pa"` get
the loudspeaker effect at generation time: `generate_voices.py` writes the raw take to `voices/build/raw/<lang>/<voice>/`
and calls `pa_effect.py`, which writes the processed file to the voice folder. `pa_effect.py` itself processes the PA lines of
every voice, whatever the engine, from the raw takes (to tune the effect without generating again).

## Spanish (`es`)

`voices/es/phrases.json` (Spanish from Spain) was made from the reviewed table `es/translation-review.md`:

- Callouts, briefing, crew conversation, numbers, runway sides: Spanish. Checklists (titles, items, responses): English
  with a Spanish accent (`text` English, `speak` respelled). The ICAO alphabet has the standard word as `text` and the
  respelled one as `speak`. "Comandante", never "capitán".
- Numbers: Spanish hundreds are irregular, so there is one phrase per hundred, `numHundreds1`..`numHundreds9` ("cien",
  "doscientos"... / English "one hundred"...), used by `phrases::number()`; thousands are digit by digit + `numThousand`
  ("uno dos mil cuatrocientos").
- Voices (all Piper): `male` = `es_ES-davefx-medium`; `female`, `attendant-female` (+2 semitones), `attendant-male` and
  `dispatcher` = `es_ES-sharvard-medium` (speaker 1 = F, 1, 0 = M, 0 = M).
- Bilingual PAs: `"bilingualPa": true` makes the app play every cabin PA (`"channel": "pa"`) in Spanish and then, after
  0.8 s, the English recording of the same line in the same attendant voice (`en/attendant-<variant>/`), as real Spanish
  crews do. The duration the app reports for the PA is the total of both parts. If the English recording is missing only the
  Spanish one is played.
- Voice recognition (Vosk) works in Spanish with two models listening together (`MultiDecoder`): the Spanish one
  (`vosk-model-small-es-0.42`) and the English one for the lines said in English with an accent. See
  [Voice recognition in a non-English catalogue](#voice-recognition-in-a-non-english-catalogue).

Generate with `voices/.venv/Scripts/python voices/generate_voices.py --lang es`; `python voices/check_catalogue.py --lang es`
checks the ids against the English catalogue.

## Voice recognition in a non-English catalogue

The speech recognizer is given the text of what the captain has to say. In the Spanish pack the language of that text is not
always Spanish, so the catalogue says which Vosk model listens for each line.

**`recognize`**: optional field of a line (`"en"` or `"es"`, only in a catalogue of another language; `check_catalogue.py`
validates it). It is the language of the model that listens for the line when it is not the language of the catalogue:
`"recognize": "en"` marks English said with a Spanish accent (checklist titles, challenges and responses). Lines without it are
recognized by the model of the catalogue language. The captain's checklist phrases are English, so a Spanish flight has the
English model listening for them and the Spanish one for the briefing phrases, the numbers and the global words (`repite`,
`espera`...).

**Mixed-language phrases.** A phrase composed of both languages ("uno dos mil cuatrocientos kilos pumps on") is recognized by
the model of its numbers (Spanish) only if every foreign word is one that this model has (`HEARS_ENGLISH_ES` in
`application/voice/SpeechWords.cpp`: green, light, on, off, set, up, down, auto, max, vee, ref, clear, cut, check, pumps,
flaps). Otherwise the phrase is shown in the hint but kept out of the grammars ("heading dos siete cero altimeter uno cero uno
tres"); its alternative with only the numbers ("dos siete cero uno cero uno tres") and "checked" still work.

**Out-of-vocabulary (OOV) words.** A word that the model does not have is dropped from the grammar ("Ignoring word missing in
vocabulary") and the phrase can no longer be recognized as written. `SPELLINGS_ES` (same file) maps the words of Spanish
phrases to the spelling the model has, only for the recognizer (the text shown is unchanged):

| Written | The Spanish model hears |
|---|---|
| flaps | flap |
| pumps | pump |
| reversas | reversa |
| aerofrenos | aero frenos |
| rnav | erre nav |
| ndb | ene de be |

Check the vocabulary of a model after adding or changing phrases:

```
python scripts/vosk_oov.py models/vosk/es flaps pumps aerofrenos   # lists the words the model does not know
python scripts/vosk_oov.py models/vosk/en detent
```

(needs `third_party/vosk`, `scripts/fetch_vosk.ps1`). Add a spelling to `SPELLINGS_ES` for each Spanish word it reports, or
change the phrase. The English model has no "detent": the response "idle detent" cannot be recognized as such, so the item
accepts "idle" as an alternative (`alsoSaid` in `B38mChecklists.cpp`), in the English and in the Spanish pack alike. Do not
lower the global confidence threshold (0.6) for a word the model lacks: give an alternative phrase.

**Partial match (Spanish only).** Spanish speech is recognized less reliably, so a Spanish result that is not exactly a phrase
of the grammar is accepted when what was heard is an ordered part of exactly one phrase of the same language, with at least two
words and at least half of its words ("briefing de salida" is accepted for "preparado para el briefing de salida", "el motor" is not
accepted for "arrancamos el motor uno" or "arrancamos el motor dos" because two phrases fit; the words must keep the
order of the phrase). If two phrases fit, nothing is accepted. English keeps the exact
match.

## Adding a language

1. Create `voices/<code>/phrases.json` (copy `en/phrases.json`) and translate the `text` of every line; keep the ids.
   Set `language` (`code`, `name` as the speakers write it, e.g. `"Español"`) and, for every voice, the Piper
   `model` of that language (path in `rhasspy/piper-voices` without extension, e.g. `es/es_ES/davefx/medium/es_ES-davefx-medium`).
2. `python voices/generate_voices.py --lang <code>` and commit the WAV files. `python voices/check_catalogue.py --lang <code>` verifies the ids against English.
3. Add the license of the models to this file and to `THIRD-PARTY-NOTICES.txt`. The language appears in the settings
   by itself (installer and build include every language folder).

## Cabin crew voices and sound effects

The cabin crew is one flight attendant with two voices (female by default, male: setting "Flight attendant voice"),
produced with ElevenLabs. Their lines are marked in `<lang>/phrases.json`:

```json
"attendantDescent": { "text": "...", "speaker": "attendant", "engine": "elevenlabs", "channel": "pa" }
```

- `channel: "pa"`: an announcement to the cabin, played on the cabin channel (parallel to the cockpit, quieter,
  "heard through the door"). After the generation `pa_effect.py` gives it the sound of a cabin loudspeaker: band-pass
  300-3400 Hz, light compression and saturation, a short small-room reverb. The unprocessed recording is kept in the
  git-ignored `voices/build/raw/<lang>/<voice>/`, the processed one is written to the final folder.
- `channel: "interphone"`: the flight attendant talking to the cockpit (cabin ready, doors armed, cabin secure). Not
  processed. They go through the normal speech queue like the pilots.
- `common/effects.json`, `effects` (id -> `prompt`, `durationSeconds`, `edit`): `doorKnock` (two knocks on the cockpit door), `paChime` (cabin PA chime)
  and `interphoneChime` (call from the cabin). Generated with the ElevenLabs sound effects into `voices/common/effects/`.

The voices of the two variants are in the `voices` section (`attendant-female`: Alice, `attendant-male`: Daniel,
`elevenlabsVoiceId`). The app does not need the recordings: a missing one is logged once, plays silence and lasts as long
as the text takes to be read (about 150 words per minute), so the timing of the flight is the same.

Workflow (the API key stays in your user environment, never in a file of the repository):

```
setx ELEVENLABS_API_KEY "<your key>"          (once; open a new terminal afterwards)
voices/.venv/Scripts/python voices/generate_elevenlabs.py --dry-run --effects     what would be generated, characters
voices/.venv/Scripts/python voices/generate_elevenlabs.py --sample                one short line per voice, to listen to
voices/.venv/Scripts/python voices/generate_elevenlabs.py --effects               every missing line and effect
voices/.venv/Scripts/python voices/check_catalogue.py                             lists what is still missing
```

`generate_elevenlabs.py` options: `--lang en`, `--variant female|male|all`, `--only id1,id2`, `--effects`,
`--effects-only`, `--force` (regenerate what exists), `--dry-run`, `--sample [id]` (writes to `voices/build/sample/`, the
PA effect applied to a PA line, nothing is added to the repository). It skips files that exist, retries rate limits
(429) with a growing delay and applies `pa_effect.py` to the PA lines by itself. To process the PA lines again (e.g.
after tuning the effect) without calling the API: `voices/.venv/Scripts/python voices/pa_effect.py [--voice attendant-female] [--only id]`
(always starts from the raw recordings, so it can be repeated). `pa_effect.py --input raw.wav --output out.wav` tries
the effect on one file.

The text of a line is changed in `phrases.json` and the line regenerated with `--only <id> --force`. Commit the WAV
files of the final folders (not `voices/build/`). The sound effects and ElevenLabs recordings are generated under the
terms of the ElevenLabs plan of the person who generates them: check that the plan allows the use you intend (commercial
use of the distributed audio needs a plan that includes it).

## Voices and licenses

English (`en`):

| Voice | Piper model | License of the training data |
| --- | --- | --- |
| male | `en_US-joe-medium` | CC0 |
| female | `en_US-kristin-medium` | Public domain |

The models come from <https://huggingface.co/rhasspy/piper-voices>. Only voices whose data allows redistribution of
the generated audio are used. Piper itself (`piper-tts`) is GPL-3.0 licensed; it is only a build-time tool and is not
shipped with the app.

Spanish (`es`):

| Voice | Piper model | License of the training data |
| --- | --- | --- |
| male | `es_ES-davefx-medium` | CC0 |
| female, attendant-female (+2 semitones), attendant-male, dispatcher | `es_ES-sharvard-medium` (speakers 1, 1, 0, 0) | CC BY 3.0, attribution required (<https://datashare.ed.ac.uk/handle/10283/574>), see `THIRD-PARTY-NOTICES.txt` |

### Cabin crew audio (ElevenLabs, English)

The flight attendant voices (`<lang>/attendant-female`, `<lang>/attendant-male`) and the sound effects (`common/effects`) were
generated with [ElevenLabs](https://elevenlabs.io) text to speech and sound effects, using the voices "Alice" (female)
and "Daniel" (male) of the ElevenLabs voice library. They were created with a free ElevenLabs plan, which requires
attribution and does not allow commercial use. These audio files are not covered by the GPL of Virtual Crew and are
distributed under the [ElevenLabs terms of service](https://elevenlabs.io/terms); anyone reusing them must comply with
those terms. The PA lines are post-processed (loudspeaker effect, `pa_effect.py`) and the effects edited (`effect_edit.py`).
