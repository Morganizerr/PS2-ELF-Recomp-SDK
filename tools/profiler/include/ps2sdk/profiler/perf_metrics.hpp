#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <numeric>
#include <vector>

namespace ps2sdk::profiler {

struct PerfSnapshot {
    double average_fps = 0.0;
    double one_percent_low_fps = 0.0;
    double avg_frame_ms = 0.0;
    u64 ram_bytes = 0;
    u64 audio_underruns = 0;
    bool thermal_throttling = false;
};

class FrameMetricsTracker {
public:
    void RecordFrameMs(double ms) {
        if (ms > 0.0) frame_times_ms_.push_back(ms);
    }

    void Clear() { frame_times_ms_.clear(); }

    [[nodiscard]] PerfSnapshot Compute(u64 ram_bytes = 0, u64 underruns = 0, bool throttling = false) const {
        PerfSnapshot s;
        s.ram_bytes = ram_bytes;
        s.audio_underruns = underruns;
        s.thermal_throttling = throttling;
        if (frame_times_ms_.empty()) return s;

        const double sum = std::accumulate(frame_times_ms_.begin(), frame_times_ms_.end(), 0.0);
        s.avg_frame_ms = sum / static_cast<double>(frame_times_ms_.size());
        s.average_fps = 1000.0 / s.avg_frame_ms;

        std::vector<double> sorted = frame_times_ms_;
        std::sort(sorted.begin(), sorted.end(), std::greater<double>());
        const std::size_t count_1pct = std::max<std::size_t>(1, sorted.size() / 100);
        double worst_sum = 0.0;
        for (std::size_t i = 0; i < count_1pct; ++i) worst_sum += sorted[i];
        const double worst_avg = worst_sum / static_cast<double>(count_1pct);
        s.one_percent_low_fps = 1000.0 / worst_avg;
        return s;
    }

private:
    std::vector<double> frame_times_ms_;
};

}  // namespace ps2sdk::profiler
