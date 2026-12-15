#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace visual_spc {
struct FrameSample {
    double interval, cpu, wait, present, gpu;
};
struct TimingSummary {
    unsigned samples = 0, late = 0;
    double interval = 0, p95 = 0, cpu = 0, wait = 0, present = 0, gpu = -1, targetHz = 0;
};

// Intervals are between completed Present calls. DXGI may queue, discard or
// compose those frames, so this is submission cadence, not scanout telemetry.
class FrameTiming {
    std::array<double, 1024> intervals_{};
    unsigned count_ = 0, late_ = 0, gpuCount_ = 0;
    double rate_ = 0, elapsed_ = 0, cpu_ = 0, wait_ = 0, present_ = 0, gpu_ = 0;
    void clearWindow() {
        count_ = late_ = gpuCount_ = 0;
        elapsed_ = cpu_ = wait_ = present_ = gpu_ = 0;
    }
public:
    TimingSummary summary;
    void reset() {
        clearWindow();
        rate_ = 0;
        summary = {};
    }
    void record(FrameSample frame, double targetHz) {
        if (rate_ != targetHz) {
            const bool crossing = rate_ != 0;
            reset();
            rate_ = summary.targetHz = targetHz;
            if (crossing) return;
        }
        if (!(frame.interval > 0 && targetHz > 0)) return;
        intervals_[count_++] = frame.interval;
        elapsed_ += frame.interval;
        cpu_ += frame.cpu;
        wait_ += frame.wait;
        present_ += frame.present;
        if (frame.gpu >= 0) { gpu_ += frame.gpu; ++gpuCount_; }
        if (frame.interval > 1500.0 / targetHz) ++late_;
        if (elapsed_ < 999.999 && count_ < intervals_.size()) return;
        const auto p95 = (count_ * 95 + 99) / 100 - 1;
        std::nth_element(intervals_.begin(), intervals_.begin() + p95, intervals_.begin() + count_);
        summary = {count_, late_, elapsed_ / count_, intervals_[p95], cpu_ / count_,
                   wait_ / count_, present_ / count_, gpuCount_ ? gpu_ / gpuCount_ : -1, targetHz};
        clearWindow();
    }
};
}
