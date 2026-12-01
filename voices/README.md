# Voices of the virtual crew

Voice recordings of the crew (captain/first officer phrases, checklist responses, briefing, PA, numbers, alphabet),
generated with the [Piper](https://github.com/OHF-Voice/piper1-gpl) speech synthesiser.

## Contents

| Path | What |
| --- | --- |
| `phrases.json` | Single source of the phrases: `voices` (male, female) and `lines` (id -> `{text}`). `text` is what is spoken, written for the synthesiser. |
| `male/`, `female/` | Generated WAV files (16-bit mono, 22.05 kHz, silence trimmed). Committed, the app plays them. |
| `generate_voices.py` | Generator: `phrases.json` -> WAV files. |
| `check_catalogue.py` | Checks that the phrase ids used in `app/src` exist in `phrases.json`. |
| `requirements.txt` | Python dependency (`piper-tts==1.8.0`). |
| `.venv/`, `build/` | Local virtual environment and downloaded models (git-ignored). |

## File naming

The app plays `voices/<voice>/vcrew_<voice>_<snake>.wav`. `<snake>` is the phrase id with an underscore inserted before
every uppercase letter or digit, then lower-cased (`QtVoicePlayer::snakeCase`):

| id | file |
| --- | --- |
| `positiveRate` | `vcrew_male_positive_rate.wav` |
| `v1` | `vcrew_male_v_1.wav` |
| `alphaA` | `vcrew_male_alpha_a.wav` |
| `flapsOne` | `vcrew_female_flaps_one.wav` |

## Setup

```
python -m venv voices/.venv
voices/.venv/Scripts/pip install -r voices/requirements.txt
voices/.venv/Scripts/python voices/generate_voices.py
```

(Linux/macOS: `voices/.venv/bin/...`.) The first run downloads the two Piper models from huggingface.co
(rhasspy/piper-voices) into `voices/build/piper-models`. Generating everything takes a few minutes.

## Adding or changing a phrase

1. Edit `phrases.json`: add `"myPhraseId": { "text": "What is said." }` (camelCase id; spell out numbers and
   abbreviations the way they should be pronounced, e.g. `"Vee one."`, `"R T O."`).
2. `voices/.venv/Scripts/python voices/generate_voices.py --only myPhraseId` (several ids separated by commas;
   without `--only` everything is regenerated).
3. Optionally `python voices/check_catalogue.py` to verify the code only uses ids of the catalogue.
4. Commit `phrases.json` and the new WAV files in `male/` and `female/`.

Files of the voice folders that are no longer in `phrases.json` are deleted by the generator. Very short phrases
sometimes make the medium models babble after the word; the generator detects this, retries and tries other final
punctuation. If a phrase still sounds wrong, change its `text` (e.g. add a final `!`) and regenerate it.

## Voices and licenses

| Voice | Piper model | License of the training data |
| --- | --- | --- |
| male | `en_US-joe-medium` | CC0 |
| female | `en_US-kristin-medium` | Public domain |

The models come from <https://huggingface.co/rhasspy/piper-voices>. Only voices whose data allows redistribution of
the generated audio are used. Piper itself (`piper-tts`) is GPL-3.0 licensed; it is only a build-time tool and is not
shipped with the app.
