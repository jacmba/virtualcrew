#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "application/ports/VirtualPurserPort.h"
#include "domain/CrewTypes.h"

namespace vc::app {

/**
 * Policy: while the Virtual Crew cabin crew works for an aircraft that has a virtual purser of its own (the Fenix), the
 * purser of the aircraft is switched off for the session, so that the two do not say the same announcements, arm the doors,
 * drive the FAP or call "cabin ready" twice. What was on is remembered and put back exactly when the
 * cabin crew stops working (setting off, other aircraft, simulator gone, application closing). Nothing is saved in the
 * aircraft: if the restore never happens the aircraft starts as the user configured it.
 *
 * Driven by update() at every tick of the session; every request is asynchronous. While the aircraft does not answer the
 * switch off is tried again every RETRY_MS (the Fenix may load after the application connects).
 */
class VirtualPurserControl {
public:
    static constexpr domain::TimeMs RETRY_MS = 5000;
    static constexpr int MAX_RESTORE_ATTEMPTS = 3;
    /** The restore when the application closes waits this long at most */
    static constexpr int SHUTDOWN_TIMEOUT_MS = 1000;

    /** `log(warning, text)` */
    using Log = std::function<void(bool, const std::string&)>;

    VirtualPurserControl(VirtualPurserPort& port, Log log);
    ~VirtualPurserControl();
    VirtualPurserControl(const VirtualPurserControl&) = delete;
    VirtualPurserControl& operator=(const VirtualPurserControl&) = delete;

    /** `wanted`: the cabin crew works for an aircraft with a virtual purser and the simulator is connected */
    void update(bool wanted, domain::TimeMs now);

    /** The application closes: puts back what was switched off, waiting for the answer SHUTDOWN_TIMEOUT_MS at most */
    void shutdown();

    /** Settings switched off and not put back yet (for the tests) */
    [[nodiscard]] const std::vector<PurserSetting>& switchedOff() const { return switchedOff_; }

private:
    void disable(domain::TimeMs now);
    void restore(domain::TimeMs now);

    VirtualPurserPort& port_;
    Log log_;
    /** The callbacks of the port may come after this object: they check this token */
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    bool wanted_ = false;
    bool busy_ = false;       // a request is in flight
    bool done_ = false;       // switched off in this episode: nothing more to do until the episode ends
    bool warned_ = false;     // the failure of this episode was logged
    domain::TimeMs nowMs_ = 0;
    domain::TimeMs nextTryMs_ = 0;
    domain::TimeMs restoreNextMs_ = 0;
    int restoreAttempts_ = 0;
    /** The settings that were on and that this object switched off, with their value to restore (on) */
    std::vector<PurserSetting> switchedOff_;
};

}  // namespace vc::app
