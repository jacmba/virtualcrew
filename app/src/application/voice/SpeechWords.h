#pragma once

#include <map>
#include <string>
#include <vector>

namespace vc::app {

/**
 * The word tables of the speech recognition, one per voice language: what the captain says that the code writes by
 * itself (the global words, the briefing, the number words of the responses) and the spellings the recognition models
 * need. English is the reference; the Spanish voice pack ("es") says its checklists in English with a Spanish accent
 * and everything else in Spanish, so it is recognized by two models, see recognitionLanguages().
 */

/**
 * Name of the text variable by which the session tells an aircraft module the language of the voice recognition
 * ("en", "es"), so that it writes the numbers of the spoken forms of a response in that language
 */
inline constexpr const char* SPEECH_LANGUAGE_VARIABLE = "VC:SPEECH_LANGUAGE";

/** A phrase the captain can say, with the language of the model that listens for it */
struct RecognizedPhrase {
    std::string text;
    /** Language of the recognition model ("en", "es"); empty: the voice language */
    std::string language;
    /** False: shown to the captain but the models cannot hear it (a phrase of two languages with words of neither) */
    bool recognized = true;

    RecognizedPhrase() = default;
    explicit RecognizedPhrase(std::string text, std::string language = {}, bool recognized = true)
        : text(std::move(text)), language(std::move(language)), recognized(recognized) {}

    bool operator==(const RecognizedPhrase&) const = default;
};

/** The language of each word of a phrase put together from phrases of several languages (lowercase words) */
using WordLanguages = std::map<std::string, std::string>;

/** The words of a normalized text (see normalizeSpeech) */
[[nodiscard]] std::vector<std::string> wordsOf(const std::string& normalizedText);

/** The languages the application knows word tables of: the voice recognition works with these voice languages */
[[nodiscard]] bool hasSpeechWords(const std::string& language);

/**
 * The recognition models a voice language needs, the language of the voice first: English alone for "en"; Spanish and
 * English for "es" (its checklists are English with a Spanish accent)
 */
[[nodiscard]] std::vector<std::string> recognitionLanguages(const std::string& voiceLanguage);

/** Words that are always understood, whatever the crew is doing: they have no action yet (tests of the recognizer) */
[[nodiscard]] const std::vector<std::string>& globalVoicePhrases(const std::string& language);
/** The text is a global phrase of any language */
[[nodiscard]] bool isGlobalVoicePhrase(const std::string& text);

/** The phrases that ask for the departure or the approach briefing, normalized text */
[[nodiscard]] std::vector<std::string> briefingStartPhrases(const std::string& language, bool departure);

/** What closes a briefing after the crew has answered: the phrase to show and other forms accepted */
struct BriefingCompletion {
    std::string say;
    std::vector<std::string> alsoAccepted;
};
[[nodiscard]] BriefingCompletion briefingCompletion(const std::string& language, bool departure);
/** The phrase that ends the dictation, to tell the captain: "any questions" */
[[nodiscard]] std::string anyQuestionsPhrase(const std::string& language);

/** The word of a number phrase of the catalogue as said in the language: "numOne" -> "one" / "uno" */
[[nodiscard]] std::string numberWord(const std::string& language, const std::string& phraseId);
/** "kilograms" / "kilos" */
[[nodiscard]] std::string kilosWord(const std::string& language);
/** The word is one of the number words (or "kilos") of the language, e.g. "cuatrocientos" */
[[nodiscard]] bool isNumberWord(const std::string& language, const std::string& word);

/**
 * The words of a phrase as the recognition model of the language knows them. A model ignores the words that are not in
 * its vocabulary, so "flaps cinco" would become "cinco": the Spanish model has no "flaps" but has "flap". The words
 * without an entry stay as they are. See voices/README.md for how the table was made.
 */
[[nodiscard]] std::string recognitionSpelling(const std::string& language, const std::string& normalizedPhrase);
/** The table itself (word -> word of the vocabulary), for the checks */
[[nodiscard]] const std::map<std::string, std::string>& recognitionSpellings(const std::string& language);
/** The model of the language hears the word of another language as it is said (the English "green light" in the Spanish model) */
[[nodiscard]] bool hearsForeignWord(const std::string& language, const std::string& word);
/**
 * The engine of the language drops words of the phrase it hears (the Spanish model loses "el" and "libre" of "libre por
 * la izquierda"): a result that is a part of one phrase of the grammar, and only of that one, is that phrase
 */
[[nodiscard]] bool allowsPartialMatch(const std::string& language);

/**
 * What the engine heard without the "[unk]" words (the words outside the grammar) at its start and its end: the breath,
 * the noise or the word next to the phrase that the model could not place ("[unk] flight control check [unk]" ->
 * "flight control check"). Only when at least two words are left: a lone word between "[unk]" is too little to be the
 * phrase, and an "[unk]" inside the phrase ("before [unk] checklist") stays, it is not understood. A text of "[unk]"
 * alone, or with no word left, is returned as it is.
 */
[[nodiscard]] std::string withoutEdgeUnknown(const std::string& heard);

/**
 * The other forms in which the captain says the label of a primary action that has no phrase of the catalogue (the
 * "Flight control check" the interface shows), normalized, with the language of the model that listens: "flight
 * controls check", "control check", and in the Spanish voice "prueba de mandos". The label itself is not in the list.
 */
[[nodiscard]] std::vector<RecognizedPhrase> actionLabelVariants(const std::string& normalizedLabel,
                                                                const std::string& voiceLanguage);

/**
 * Other forms in which the captain gives an order of the catalogue (`phraseId`, e.g. "takeoff"), with the language of
 * the model that listens: in the Spanish voice the takeoff is "despegue" or "takeoff" (English word, the English model
 * hears it), "a la vista, sigo" at the minimums is "sigo" too. The phrase itself is not in the list.
 */
[[nodiscard]] std::vector<RecognizedPhrase> orderPhraseVariants(const std::string& phraseId,
                                                                const std::string& voiceLanguage);

/**
 * What the captain says to start the flight (the Start flight button): "let's get started" in English, "vamos al lío" or
 * "empecemos" in Spanish, normalized, in the language (the voice language) of the model that listens
 */
[[nodiscard]] std::vector<std::string> startFlightPhrases(const std::string& language);

/**
 * The phrase (normalized text) for the recognizers: one RecognizedPhrase tagged with the language it is recognized in.
 * A phrase of one language is tagged with it. A phrase mixing languages ("uno dos mil cuatrocientos kilos pumps on")
 * is recognized in the language of its numbers (the voice language) when the model hears all the foreign words;
 * otherwise it is returned with `recognized` false (shown, not in any grammar).
 * `known` tells the language of the words of the phrase (from the catalogue); the other words are English, except
 * the number words of the voice language.
 */
[[nodiscard]] RecognizedPhrase recognitionForm(const std::string& normalizedText, const WordLanguages& known,
                                           const std::string& voiceLanguage);

}  // namespace vc::app
