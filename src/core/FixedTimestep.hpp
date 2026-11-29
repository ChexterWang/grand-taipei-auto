#pragma once
#include <algorithm>

namespace gta::core {

/// Fixed-timestep accumulator (60 Hz default) to guarantee deterministic
/// physics, drift charge, and collision regardless of monitor refresh rate.
class FixedTimestep {
public:
    explicit FixedTimestep(double stepSec = 1.0 / 60.0, double maxFrameSec = 0.05)
        : stepSec_(stepSec), maxFrameSec_(maxFrameSec) {}

    /// Feed raw frame delta time; returns how many fixed physics steps to execute.
    int accumulate(double rawDt) {
        const double clamped = std::clamp(rawDt, 0.0, maxFrameSec_);
        accumulator_ += clamped;
        int steps = 0;
        while (accumulator_ >= stepSec_) {
            accumulator_ -= stepSec_;
            ++steps;
        }
        return steps;
    }

    double stepSeconds() const { return stepSec_; }
    double interpolationAlpha() const { return accumulator_ / stepSec_; }
    void reset() { accumulator_ = 0.0; }

private:
    double stepSec_;
    double maxFrameSec_;
    double accumulator_ = 0.0;
};

} // namespace gta::core
