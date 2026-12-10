#pragma once

#include <string_view>

namespace vc::app {

/**
 * The captain closes his part of the briefing: "any questions" (also just "questions" at the end of what he says,
 * "that's all", "end of briefing"). Text as the recognizer heard it.
 */
[[nodiscard]] bool endsBriefingDictation(std::string_view text);
/** The same in the language of the voice ("es": "alguna pregunta", "eso es todo", "fin del briefing") */
[[nodiscard]] bool endsBriefingDictation(std::string_view text, std::string_view language);

/** The captain gives up the briefing: "cancel briefing", "cancel the briefing" */
[[nodiscard]] bool cancelsBriefingDictation(std::string_view text);
/** The same in the language of the voice ("es": "cancela el briefing", "cancelar briefing") */
[[nodiscard]] bool cancelsBriefingDictation(std::string_view text, std::string_view language);

}  // namespace vc::app
