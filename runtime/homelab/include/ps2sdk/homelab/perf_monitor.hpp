#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#if defined(__linux__) || defined(__ANDROID__)
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace ps2sdk::homelab {

struct PerfSnapshot {
    double fps = 0.0;
    double frame_time_ms = 0.0;
    double avg_frame_time_ms = 0.0;
    double runtime_elapsed_ms = 0.0;
    double cpu_user_ms = 0.0;
    double cpu_sys_ms = 0.0;
    u64 rss_bytes = 0;
    u64 frames_measured = 0;
    u64 instructions_executed = 0;
    double insns_per_sec = 0.0;
    std::string backend = "Software GS / Vulkan 1.1";
};

class RealPerfMonitor {
public:
    using Clock = std::chrono::steady_clock;

    void Reset() noexcept {
        running_ = false;
        samples_.fill(0.0);
        sample_count_ = 0;
        sample_idx_ = 0;
        last_frame_ms_ = 0.0;
        frames_measured_ = 0;
        total_runtime_ms_ = 0.0;
    }

    void BeginSession() noexcept {
        session_start_ = Clock::now();
        running_ = true;
    }

    void EndSession() noexcept {
        if (running_) {
            total_runtime_ms_ += ElapsedMs(session_start_, Clock::now());
            running_ = false;
        }
    }

    void BeginFrame() noexcept { frame_start_ = Clock::now(); }

    void EndFrame() noexcept {
        const double ms = std::max(0.001, ElapsedMs(frame_start_, Clock::now()));
        last_frame_ms_ = ms;
        samples_[sample_idx_] = ms;
        sample_idx_ = (sample_idx_ + 1u) % samples_.size();
        if (sample_count_ < samples_.size()) ++sample_count_;
        ++frames_measured_;
    }

    [[nodiscard]] PerfSnapshot Capture(u64 instructions_executed, const std::string& backend) const {
        PerfSnapshot s;
        s.frames_measured = frames_measured_;
        s.instructions_executed = instructions_executed;
        s.frame_time_ms = last_frame_ms_;
        s.backend = backend;

        if (sample_count_ > 0) {
            double sum = 0.0;
            for (std::size_t i = 0; i < sample_count_; ++i) sum += samples_[i];
            s.avg_frame_time_ms = sum / static_cast<double>(sample_count_);
            s.fps = (s.avg_frame_time_ms > 0.0) ? (1000.0 / s.avg_frame_time_ms) : 0.0;
        }

        s.runtime_elapsed_ms = total_runtime_ms_ + (running_ ? ElapsedMs(session_start_, Clock::now()) : 0.0);
        if (s.runtime_elapsed_ms > 0.0) {
            s.insns_per_sec = static_cast<double>(instructions_executed) / (s.runtime_elapsed_ms / 1000.0);
        }

        s.rss_bytes = ReadProcessRssBytes();
        ReadProcessCpuTimes(s.cpu_user_ms, s.cpu_sys_ms);
        return s;
    }

    [[nodiscard]] static u64 ReadProcessRssBytes() noexcept {
#if defined(__linux__) || defined(__ANDROID__)
        std::ifstream f("/proc/self/statm");
        u64 size_pages = 0;
        u64 resident_pages = 0;
        if (f >> size_pages >> resident_pages) {
            const long page_size = sysconf(_SC_PAGESIZE);
            if (page_size > 0) {
                return resident_pages * static_cast<u64>(page_size);
            }
        }
#endif
        return 0;
    }

    static void ReadProcessCpuTimes(double& user_ms, double& sys_ms) noexcept {
        user_ms = 0.0;
        sys_ms = 0.0;
#if defined(__linux__) || defined(__ANDROID__)
        struct rusage ru{};
        if (getrusage(RUSAGE_SELF, &ru) == 0) {
            user_ms = static_cast<double>(ru.ru_utime.tv_sec) * 1000.0 +
                      static_cast<double>(ru.ru_utime.tv_usec) / 1000.0;
            sys_ms = static_cast<double>(ru.ru_stime.tv_sec) * 1000.0 +
                     static_cast<double>(ru.ru_stime.tv_usec) / 1000.0;
        }
#endif
    }

    [[nodiscard]] std::string FormatReport(u64 instructions_executed, const std::string& backend) const {
        const auto s = Capture(instructions_executed, backend);
        std::ostringstream oss;
        oss << "=== Real Performance Monitor (v0.9.17) ===\n"
            << "Backend:              " << s.backend << "\n"
            << "Measured Frames:      " << s.frames_measured << "\n"
            << "Measured FPS:         " << s.fps << "\n"
            << "Last Frame Time:      " << s.frame_time_ms << " ms\n"
            << "Avg Frame Time:       " << s.avg_frame_time_ms << " ms\n"
            << "Runtime Elapsed:      " << s.runtime_elapsed_ms << " ms\n"
            << "Instructions Exec:    " << s.instructions_executed << "\n"
            << "Throughput:           " << static_cast<u64>(s.insns_per_sec) << " insns/s\n"
            << "Process RSS RAM:      " << (s.rss_bytes / (1024u * 1024u)) << " MB ("
            << s.rss_bytes << " B)\n"
            << "CPU User / Sys:       " << s.cpu_user_ms << " ms / " << s.cpu_sys_ms << " ms\n";
        if (s.frames_measured == 0) {
            oss << "Note: No frames executed yet (0.0 FPS is real, not simulated).\n";
        }
        return oss.str();
    }

private:
    static double ElapsedMs(Clock::time_point a, Clock::time_point b) noexcept {
        return std::chrono::duration<double, std::milli>(b - a).count();
    }

    bool running_ = false;
    Clock::time_point session_start_{};
    Clock::time_point frame_start_{};
    std::array<double, 120> samples_{};
    std::size_t sample_count_ = 0;
    std::size_t sample_idx_ = 0;
    double last_frame_ms_ = 0.0;
    double total_runtime_ms_ = 0.0;
    u64 frames_measured_ = 0;
};

}  // namespace ps2sdk::homelab
