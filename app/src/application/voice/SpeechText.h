#pragma once

#include <string>
#include <string_view>

namespace vc::app {

/**
 * Words as the recognizer sees them: lowercase letters and digits and apostrophes, one space between words, nothing
 * else ("Clear on the left." -> "clear on the left", "Line-up" -> "line up").
 */
[[nodiscard]] std::string normalizeSpeech(std::string_view text);

}  // namespace vc::app
