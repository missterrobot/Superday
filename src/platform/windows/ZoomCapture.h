#pragma once

#include <cstdint>

namespace ic {

// An endpoint can contain other applications, even if a scan found only Zoom.
// Neither a device ID nor a mixed-device fallback belongs in this decision.
class ZoomCapture {
public:
    using Pid = std::uint32_t;
    enum class Action { Wait, Keep, Activate, Fail };

    void observe(Pid pid) {
        if (pid && pid_ && pid_ != pid)
            ambiguous_ = true;
        if (pid)
            pid_ = pid;
    }

    Pid target() const { return ambiguous_ ? 0 : pid_; }

    Action decide(bool supported, Pid current) const {
        if (!supported)
            return Action::Fail;
        if (!target())
            return Action::Wait;
        return target() == current ? Action::Keep : Action::Activate;
    }

private:
    Pid pid_ = 0;
    bool ambiguous_ = false;
};

} // namespace ic
