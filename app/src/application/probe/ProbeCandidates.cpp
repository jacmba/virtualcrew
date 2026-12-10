#include "application/probe/ProbeCandidates.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace vc::app {

namespace {

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

}  // namespace

ProbeCandidates parseProbeCandidates(std::string_view text) {
    ProbeCandidates result;
    std::set<std::string> seen;
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
    }

    std::size_t lineNumber = 0;
    std::size_t position = 0;
    while (position <= text.size()) {
        const std::size_t newline = text.find('\n', position);
        const std::size_t end = newline == std::string_view::npos ? text.size() : newline;
        std::string_view raw = text.substr(position, end - position);
        position = end + 1;
        ++lineNumber;

        if (const auto hash = raw.find('#'); hash != std::string_view::npos) {
            raw = raw.substr(0, hash);
        }
        const std::string line = trim(raw);
        if (line.empty()) {
            continue;
        }

        VariableSpec spec;
        const std::string prefix = line.substr(0, 2);
        if (prefix == "L:") {
            // A local variable is always a number: a unit after a comma is not meaningful, drop it
            spec.name = trim(std::string_view(line).substr(0, line.find(',')));
            spec.unit = "number";
        } else if (prefix == "A:") {
            const auto comma = line.find(',');
            spec.name = trim(std::string_view(line).substr(0, comma));
            spec.unit = comma == std::string::npos ? std::string() : trim(std::string_view(line).substr(comma + 1));
            if (spec.unit.empty()) {
                spec.unit = "number";
            }
        } else {
            result.errors.push_back("line " + std::to_string(lineNumber) + ": expected L:NAME or A:NAME, unit but found \"" +
                                    line + "\"");
            continue;
        }
        if (spec.name.size() <= 2) {
            result.errors.push_back("line " + std::to_string(lineNumber) + ": the variable has no name");
            continue;
        }
        if (seen.insert(spec.name).second) {
            result.variables.push_back(std::move(spec));
        }
    }
    return result;
}

}  // namespace vc::app
