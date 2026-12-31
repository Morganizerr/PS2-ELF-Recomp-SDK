#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <string_view>

namespace ps2sdk {

enum class LogLevel {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Fatal = 5,
    Off = 6,
};

enum class LogFormat {
    Text,
    Json,
};

struct LogRecord {
    LogLevel level = LogLevel::Info;
    std::string timestamp;
    std::string module;
    std::string message;
};

using LogSink = std::function<void(const LogRecord&, const std::string& formatted)>;

class Logger {
public:
    static Logger& Instance();

    void SetLevel(LogLevel level);
    [[nodiscard]] LogLevel GetLevel() const;

    void SetFormat(LogFormat format);
    [[nodiscard]] LogFormat GetFormat() const;

    void SetSink(LogSink sink);
    void ResetDefaultSink();

    void Log(LogLevel level, std::string_view module, std::string_view message);

    void Trace(std::string_view module, std::string_view message) { Log(LogLevel::Trace, module, message); }
    void Debug(std::string_view module, std::string_view message) { Log(LogLevel::Debug, module, message); }
    void Info(std::string_view module, std::string_view message) { Log(LogLevel::Info, module, message); }
    void Warn(std::string_view module, std::string_view message) { Log(LogLevel::Warn, module, message); }
    void Error(std::string_view module, std::string_view message) { Log(LogLevel::Error, module, message); }
    void Fatal(std::string_view module, std::string_view message) { Log(LogLevel::Fatal, module, message); }

    static std::string_view LevelToString(LogLevel level) noexcept;
    static std::string EscapeJson(std::string_view input);

private:
    Logger();

    mutable std::mutex mutex_;
    LogLevel level_ = LogLevel::Info;
    LogFormat format_ = LogFormat::Text;
    LogSink sink_;
};

}  // namespace ps2sdk
