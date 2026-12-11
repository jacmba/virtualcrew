#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vc::app {

/** One setting of the aircraft's own cabin announcements ("virtual purser") and whether it is on */
struct PurserSetting {
    std::string key;
    bool on = false;

    bool operator==(const PurserSetting&) const = default;
};

/**
 * The virtual purser of an aircraft that has one of its own (the Fenix A32X: announcements, doors arming,
 * FAP control and the cabin ready call), reached through the gateway of the aircraft (driven port). The settings are only
 * changed for the session of the aircraft, never saved, so a restore that does not happen leaves the user's settings
 * untouched. The callbacks come on the thread that owns the adapter.
 */
class VirtualPurserPort {
public:
    virtual ~VirtualPurserPort() = default;

    /** nullopt: the aircraft does not answer (not loaded, gateway off) or the answer is not understood */
    using ReadDone = std::function<void(std::optional<std::vector<PurserSetting>>)>;
    /** true: every setting was written */
    using WriteDone = std::function<void(bool)>;

    /** The current value of every setting of the purser the aircraft has */
    virtual void readVirtualPurser(ReadDone done) = 0;
    /** Writes these values (for this session only) */
    virtual void writeVirtualPurser(std::vector<PurserSetting> settings, WriteDone done) = 0;
    /** Same, waiting for the answer at most `timeoutMs` (the application is closing); false if not all written in time */
    virtual bool writeVirtualPurserBlocking(const std::vector<PurserSetting>& settings, int timeoutMs) = 0;
};

}  // namespace vc::app
