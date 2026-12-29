#include "ps2sdk/logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace ps2sdk {

namespace {

std::string MakeUtcTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto t = std::chrono::system_clock::to_time_t(now);
    std::tm utc_tm{};
#if defined(_WIN32)
    gmtime_s(&utc_tm, &t);
#else
    gmtime_r(&t, &utc_tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

std::string FormatRecord(const LogRecord& rec, LogFormat format) {
    if (format == LogFormat::Json) {
        std::ostringstream oss;
        oss << "{\"ts\":\"" << Logger::EscapeJson(rec.timestamp)
            << "\",\"level\":\"" << Logger::LevelToString(rec.level)
            << "\",\"module\":\"" << Logger::EscapeJson(rec.module)
            << "\",\"msg\":\"" << Logger::EscapeJson(rec.message) << "\"}";
        return oss.str();
    }

    std::ostringstream oss;
    oss << "[" << rec.timestamp << "] [" << Logger::LevelToString(rec.level)
        << "] [" << rec.module << "] " << rec.message;
    return oss.str();
}

}  // namespace

Logger::Logger() {
    sink_ = [](const LogRecord&, const std::string& formatted) {
        std::cerr << formatted << '\n';
    };
}

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::SetLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

LogLevel Logger::GetLevel() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

void Logger::SetFormat(LogFormat format) {
    std::lock_guard<std::mutex> lock(mutex_);
    format_ = format;
}

LogFormat Logger::GetFormat() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return format_;
}

void Logger::SetSink(LogSink sink) {
    std::lock_guard<std::mutex> lock(mutex_);
    sink_ = std::move(sink);
}

void Logger::ResetDefaultSink() {
    std::lock_guard<std::mutex> lock(mutex_);
    sink_ = [](const LogRecord&, const std::string& formatted) {
        std::cerr << formatted << '\n';
    };
}

void Logger::Log(LogLevel level, std::string_view module, std::string_view message) {
    LogSink sink_copy;
    LogRecord rec;
    std::string formatted;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (static_cast<int>(level) < static_cast<int>(level_) || level_ == LogLevel::Off) {
            return;
        }
        rec = LogRecord{level, MakeUtcTimestamp(), std::string(module), std::string(message)};
        formatted = FormatRecord(rec, format_);
        sink_copy = sink_;
    }
    if (sink_copy) {
        sink_copy(rec, formatted);
    }
}

std::string_view Logger::LevelToString(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
        case LogLevel::Off:   return "OFF";
    }
    return "UNKNOWN";
}

std::string Logger::EscapeJson(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (const char c : input) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    std::ostringstream hex;
                    hex << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(static_cast<unsigned char>(c));
                    out += hex.str();
                } else {
                    out += c;
                }
                break;
        }
    }
    return out;
}

}  // namespace ps2sdk
