# Voices of the virtual crew

Voice recordings of the crew (captain/first officer phrases, checklist responses, briefing, PA, numbers, alphabet),
generated with the [Piper](https://github.com/OHF-Voice/piper1-gpl) speech synthesiser, and of the cabin crew (the
flight attendant: interphone calls and cabin announcements) and the cabin sound effects, generated with
[ElevenLabs](https://elevenlabs.io), plus the dispatcher voice ("Brian", folder `<lang>/dispatcher/`, ElevenLabs; not a pilot voice) (see [Cabin crew](#cabin-crew-voices-and-sound-effects)).

## Contents

Everything language-specific lives in a folder per language, named with the language code (`en`, later `es`, `de`...):

| Path | What |
| --- | --- |
| `<lang>/phrases.json` | Single source of the phrases of the language: `language` (`code`, readable `name`), `voices` (voice -> `{ "model": <Piper model> }`, or `{ "engine": "elevenlabs", "elevenlabsVoiceId": ... }` for the flight attendant), `lines` (id -> `{text}`, the cabin lines also `speaker`, `engine`, `channel`) and `effects` (id -> `{prompt, durationSeconds}`). `text` is what is spoken, written for the synthesiser. |
| `<lang>/male/`, `<lang>/female/` | Generated WAV files of the pilots (16-bit mono, 22.05 kHz, silence trimmed). Committed, the app plays them. |
| `<lang>/attendant-female/`, `<lang>/attendant-male/` | The flight attendant (ElevenLabs), two voices to choose from in the settings. |
| `effects/` | Sound effects shared by all the languages (`vcrew_effect_<snake>.wav`): door knock, PA chime, interphone chime. |
| `generate_voices.py` | Piper generator: `<lang>/phrases.json` -> WAV files (`--lang`, default `en`). Skips the ElevenLabs voices and lines. |
| `generate_elevenlabs.py` | ElevenLabs generator of the cabin crew lines and the sound effects. |
| `pa_effect.py` | Loudspeaker effect of the cabin PA lines (band-pass, compression, saturation, small-room reverb). |
| `effect_edit.py` | Cut, noise gate, fade out and level of the sound effects, from the `edit` object of each effect in the catalogue. The raw effects are kept in `voices/build/raw/effects/`; run it again after changing an `edit`, no API call. |
| `check_catalogue.py` | Checks that the phrase ids used in `app/src` exist in `<lang>/phrases.json` (`--lang`, default `en`); lists the cabin recordings not generated yet. |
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
| `doorKnock` (effect) | `effects/vcrew_effect_door_knock.wav` |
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

## Adding a language

1. Create `voices/<code>/phrases.json` (copy `en/phrases.json`) and translate the `text` of every line; keep the ids.
   Set `language` (`code`, `name` as the speakers write it, e.g. `"Español"`) and, for every voice, the Piper
   `model` of that language (path in `rhasspy/piper-voices` without extension, e.g. `es/es_ES/davefx/medium/es_ES-davefx-medium`).
2. `python voices/generate_voices.py --lang <code>` and commit the WAV files.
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
- `effects` (id -> `prompt`, `durationSeconds`): `doorKnock` (two knocks on the cockpit door), `paChime` (cabin PA chime)
  and `interphoneChime` (call from the cabin). Generated with the ElevenLabs sound effects into `voices/effects/`.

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

### Cabin crew audio (ElevenLabs)

The flight attendant voices (`<lang>/attendant-female`, `<lang>/attendant-male`) and the sound effects (`effects`) were
generated with [ElevenLabs](https://elevenlabs.io) text to speech and sound effects, using the voices "Alice" (female)
and "Daniel" (male) of the ElevenLabs voice library. They were created with a free ElevenLabs plan, which requires
attribution and does not allow commercial use. These audio files are not covered by the GPL of Virtual Crew and are
distributed under the [ElevenLabs terms of service](https://elevenlabs.io/terms); anyone reusing them must comply with
those terms. The PA lines are post-processed (loudspeaker effect, `pa_effect.py`) and the effects edited (`effect_edit.py`).
