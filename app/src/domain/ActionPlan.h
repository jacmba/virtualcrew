#pragma once

#include <cstdint>
#include <deque>
#include <string_view>

#include "CockpitAction.h"
#include "CrewTypes.h"

namespace vc::domain {

/** Deterministic pseudo-random number from a seed and an index (the same on every platform) */
std::uint32_t hashed(std::uint32_t seed, std::uint32_t index);
/** Seed from a text, e.g. the identifier of a flow */
std::uint32_t seedOf(std::string_view text);

/**
 * A human pause between two gestures, 400 to 700 ms, deterministic: hashed from the seed and the index of the gesture
 * (so that the tests and the timelines are reproducible).
 */
int humanPauseMs(std::uint32_t seed, std::uint32_t index);

/**
 * The primitive actions of gestures scheduled in time: the gestures follow each other after a human pause, the
 * primitives of a gesture GESTURE_STEP_MS apart. The first primitive is due at the start time.
 */
class ActionPlan {
public:
    static ActionPlan of(const Gestures& gestures, TimeMs start, std::uint32_t seed);

    /** Adds the actions of another plan */
    void add(const ActionPlan& other);
    /** The actions due at this time, removed from the plan */
    CockpitActions takeDue(TimeMs now);
    void clear() { entries_.clear(); }

    [[nodiscard]] bool empty() const { return entries_.empty(); }
    /** Time of the last action, the start time if there is none */
    [[nodiscard]] TimeMs end() const { return end_; }

private:
    struct Entry {
        TimeMs at = 0;
        CockpitAction action;
    };

    std::deque<Entry> entries_;
    TimeMs end_ = 0;
};

}  // namespace vc::domain
