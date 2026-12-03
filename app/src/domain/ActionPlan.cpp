#include "ActionPlan.h"

#include <algorithm>

namespace vc::domain {

std::uint32_t hashed(std::uint32_t seed, std::uint32_t index) {
    // FNV-1a over the bytes of the two numbers, then a final mix
    std::uint32_t hash = 2166136261u;
    for (const std::uint32_t value : {seed, index}) {
        for (int shift = 0; shift < 32; shift += 8) {
            hash ^= (value >> shift) & 0xFFu;
            hash *= 16777619u;
        }
    }
    hash ^= hash >> 15;
    hash *= 2246822519u;
    hash ^= hash >> 13;
    return hash;
}

std::uint32_t seedOf(std::string_view text) {
    std::uint32_t hash = 2166136261u;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 16777619u;
    }
    return hash;
}

int humanPauseMs(std::uint32_t seed, std::uint32_t index) {
    return 400 + 100 * static_cast<int>(hashed(seed, index) % 4);
}

ActionPlan ActionPlan::of(const Gestures& gestures, TimeMs start, std::uint32_t seed) {
    ActionPlan plan;
    plan.end_ = start;
    TimeMs at = start;
    for (std::size_t g = 0; g < gestures.size(); ++g) {
        const auto& gesture = gestures[g];
        if (gesture.primitives.empty()) {
            continue;
        }
        if (!plan.entries_.empty()) {
            at += gesture.pauseBeforeMs.value_or(humanPauseMs(seed, static_cast<std::uint32_t>(g)));
        }
        for (std::size_t p = 0; p < gesture.primitives.size(); ++p) {
            if (p > 0) {
                at += GESTURE_STEP_MS;
            }
            CockpitAction action = gesture.primitives[p];
            action.continuesGesture = p > 0;
            plan.entries_.push_back({at, std::move(action)});
        }
    }
    plan.end_ = at;
    return plan;
}

void ActionPlan::add(const ActionPlan& other) {
    for (const auto& entry : other.entries_) {
        entries_.push_back(entry);
    }
    std::stable_sort(entries_.begin(), entries_.end(),
                     [](const Entry& a, const Entry& b) { return a.at < b.at; });
    end_ = std::max(end_, other.end_);
}

CockpitActions ActionPlan::takeDue(TimeMs now) {
    CockpitActions due;
    while (!entries_.empty() && entries_.front().at <= now) {
        due.push_back(std::move(entries_.front().action));
        entries_.pop_front();
    }
    return due;
}

}  // namespace vc::domain
