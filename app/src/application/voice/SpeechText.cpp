#include "application/voice/SpeechText.h"

#include <cctype>

namespace vc::app {

std::string normalizeSpeech(std::string_view text) {
    std::string result;
    bool pendingSpace = false;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 || c == '\'') {
            if (pendingSpace && !result.empty()) {
                result += ' ';
            }
            pendingSpace = false;
            result += static_cast<char>(std::tolower(byte));
        } else {
            pendingSpace = true;
        }
    }
    return result;
}

}  // namespace vc::app
