---
name: voice-recognition-change
description: Use when changing how spoken orders, checklist responses or briefings are recognized - accepted phrase variants, aliases, grammar, Spanish/English models, or the outcome of a heard phrase.
---

# Change voice recognition

Vosk, offline, English (`models/vosk/en`) and Spanish (`models/vosk/es`); install with `scripts\fetch_vosk.ps1` (tests that
need the model are skipped without it). Spanish runs two models together (`infrastructure/speech/MultiDecoder`): the
Spanish one and the English one for the lines said in English with an accent (`"recognize": "en"` in `voices/es/phrases.json`).

## Where

- `app/src/application/voice/SpeechWords.cpp/.h`: word tables per language. `orderPhraseVariants(phraseId, language)`: other
  ways to give an order of the catalogue ("despegue" / "takeoff"); `actionLabelVariants(label, language)`: variants of a primary
  action that has no phrase ("flight controls check", "prueba de mandos"); `startFlightPhrases`, `briefingStartPhrases`,
  `recognitionSpelling` (words the model's vocabulary lacks), `withoutEdgeUnknown`.
- `app/src/application/VoiceControl.cpp/.h`: judges each `SpeechResult`; `VoiceHeard::Outcome` (Unknown, NoAction, Primary,
  BriefingStart, Dictation, Order, Command...). A new kind of phrase needs an outcome and handling in `CrewSession`.
- `app/src/application/CrewSession.cpp`: builds the grammar from the primary phrases, free orders and variants.
- `app/src/application/voice/SpokenAutoflightOrder.cpp`, `SpokenNumbers*.cpp`, `SpokenBriefing.cpp`, aircraft
  `briefing/*SpokenBriefing*.cpp`: parsers of dictated text.
- `[unk]`: Vosk marks words outside the grammar. `withoutEdgeUnknown` strips them at the edges only when at least two words
  are left; an `[unk]` inside a phrase is not understood. Rejection of noise relies on `[unk]`, not on the confidence (0.6).

## Procedure

1. Add the variant or word in `SpeechWords.cpp` for the language (en and es). A phrase with words absent from the model's
   vocabulary needs a `recognitionSpelling` entry; `scripts\vosk_oov.py` lists out-of-vocabulary words.
2. Unit tests (no engine, fakes in `app/tests/fakes/VoiceFakes.h`): `SpeechTextTest`, `VoiceControlTest`,
   `CrewSessionVoiceTest`, `CrewSessionVoiceEsTest`, `CrewSessionApproachVoiceTest`, `CrewSessionAutoflightTest`,
   `SpokenAutoflightOrderTest`. Add the phrase and its expected outcome.
3. Quick manual check of an autoflight order without a microphone:
   `virtualcrew-testbench.exe --order "heading two seven zero" --language en` (prints the parse, the readback and whether the
   grammar offers it); `--language es` for Spanish. Run through `cmd /c "... > file 2>&1"`.
4. With the model installed, the real engine tests: `vc_qt_tests.exe --gtest_filter=*Vosk*:*VoicePath*` (`VoskFullGrammarTest.cpp`
   feeds our own recordings through the whole path: session -> VoiceControl -> recognizer thread -> session).
   Live: `virtualcrew-testbench.exe --listen [--language es] [--expect "en:up and off;es:tren arriba"]`, or `--listen-file <wav>`
   (`--dictation` for briefings).
5. Keep the manual chapter *Voice recognition* and the *Autoflight commands* list in step (`manual-update` skill); Spanish
   aliases are documented in `manual_es.html`.
