#include "VirtualPurserControl.h"

#include <algorithm>

namespace vc::app {

namespace {

constexpr domain::TimeMs RESTORE_RETRY_MS = 2000;

}  // namespace

VirtualPurserControl::VirtualPurserControl(VirtualPurserPort& port, Log log) : port_(port), log_(std::move(log)) {}

VirtualPurserControl::~VirtualPurserControl() {
    *alive_ = false;
}

void VirtualPurserControl::update(bool wanted, domain::TimeMs now) {
    nowMs_ = now;
    wanted_ = wanted;
    if (busy_ || !*alive_) {
        return;  // the answer of the request in flight decides what comes next
    }
    if (wanted) {
        if (!done_ && now >= nextTryMs_) {
            disable(now);
        }
        return;
    }
    // the episode is over: the next one starts clean
    done_ = false;
    warned_ = false;
    nextTryMs_ = 0;
    if (!switchedOff_.empty() && now >= restoreNextMs_) {
        restore(now);
    }
}

void VirtualPurserControl::disable(domain::TimeMs) {
    busy_ = true;
    const std::weak_ptr<bool> weak = alive_;
    port_.readVirtualPurser([this, weak](std::optional<std::vector<PurserSetting>> current) {
        const auto token = weak.lock();
        if (!token || !*token) {
            return;
        }
        busy_ = false;
        if (!wanted_) {
            return;  // it stopped meanwhile: nothing was changed by this attempt
        }
        if (!current) {
            nextTryMs_ = nowMs_ + RETRY_MS;
            if (!warned_) {
                warned_ = true;
                log_(true, "Fenix Virtual Purser: the settings cannot be read (the aircraft is not loaded or its gateway "
                           "is off), trying again");
            }
            return;
        }
        // only what is on is switched off, and remembered: what the user had off stays as it is
        std::vector<PurserSetting> off;
        for (const auto& setting : *current) {
            if (!setting.on) {
                continue;
            }
            off.push_back({setting.key, false});
            const bool known = std::any_of(switchedOff_.begin(), switchedOff_.end(),
                                           [&setting](const PurserSetting& s) { return s.key == setting.key; });
            if (!known) {
                switchedOff_.push_back({setting.key, true});
            }
        }
        if (off.empty()) {
            done_ = true;
            if (switchedOff_.empty()) {
                log_(false, "Fenix Virtual Purser: already off, nothing to change");
            }
            return;
        }
        busy_ = true;
        port_.writeVirtualPurser(std::move(off), [this, weak](bool ok) {
            const auto alive = weak.lock();
            if (!alive || !*alive) {
                return;
            }
            busy_ = false;
            if (ok) {
                done_ = true;
                log_(false,
                     "Fenix Virtual Purser: disabled while the Virtual Crew cabin crew is on (announcements, doors, FAP, "
                     "cabin ready call)");
            } else {
                nextTryMs_ = nowMs_ + RETRY_MS;
                if (!warned_) {
                    warned_ = true;
                    log_(true, "Fenix Virtual Purser: switching it off failed, trying again");
                }
            }
        });
    });
}

void VirtualPurserControl::restore(domain::TimeMs) {
    busy_ = true;
    const std::weak_ptr<bool> weak = alive_;
    port_.writeVirtualPurser(switchedOff_, [this, weak](bool ok) {
        const auto token = weak.lock();
        if (!token || !*token) {
            return;
        }
        busy_ = false;
        if (ok) {
            switchedOff_.clear();
            restoreAttempts_ = 0;
            log_(false, "Fenix Virtual Purser: restored");
        } else if (++restoreAttempts_ >= MAX_RESTORE_ATTEMPTS) {
            // the aircraft is most likely gone: the change was for its session only, nothing is left to undo
            switchedOff_.clear();
            restoreAttempts_ = 0;
            log_(true, "Fenix Virtual Purser: it could not be restored (the aircraft does not answer; nothing was saved in "
                       "its settings)");
        } else {
            restoreNextMs_ = nowMs_ + RESTORE_RETRY_MS;
        }
    });
}

void VirtualPurserControl::shutdown() {
    wanted_ = false;
    if (!switchedOff_.empty()) {
        if (port_.writeVirtualPurserBlocking(switchedOff_, SHUTDOWN_TIMEOUT_MS)) {
            log_(false, "Fenix Virtual Purser: restored");
        } else {
            log_(true, "Fenix Virtual Purser: it could not be restored (the aircraft does not answer; nothing was saved in "
                       "its settings)");
        }
        switchedOff_.clear();
    }
    *alive_ = false;  // the answers still in flight are ignored
}

}  // namespace vc::app
