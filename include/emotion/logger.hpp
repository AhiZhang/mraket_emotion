#pragma once

#include <fstream>
#include <mutex>
#include <sstream>
#include <string>

namespace emotion {

enum class LogLevel { Debug = 0, Info = 1, Warn = 2, Error = 3 };

class Logger {
public:
    static Logger& instance();

    void init(const std::string& log_file,
              LogLevel level   = LogLevel::Info,
              bool console_out = true);

    void log(LogLevel level, const std::string& msg);

    void set_level(LogLevel level) { level_ = level; }

    static LogLevel level_from_string(const std::string& s);

private:
    Logger() = default;
    ~Logger();

    Logger(const Logger&)            = delete;
    Logger& operator=(const Logger&) = delete;

    std::ofstream file_;
    LogLevel      level_   = LogLevel::Info;
    bool          console_ = true;
    std::mutex    mtx_;
};

// 便捷宏 (流式语法), 例如:   LOG_INFO("got " << n << " stocks");
#define EMOTION_LOG(lvl, expr)                                                          \
    do {                                                                                \
        std::ostringstream _oss_;                                                       \
        _oss_ << expr;                                                                  \
        ::emotion::Logger::instance().log(lvl, _oss_.str());                            \
    } while (0)

#define LOG_DEBUG(expr) EMOTION_LOG(::emotion::LogLevel::Debug, expr)
#define LOG_INFO(expr)  EMOTION_LOG(::emotion::LogLevel::Info,  expr)
#define LOG_WARN(expr)  EMOTION_LOG(::emotion::LogLevel::Warn,  expr)
#define LOG_ERROR(expr) EMOTION_LOG(::emotion::LogLevel::Error, expr)

} // namespace emotion
