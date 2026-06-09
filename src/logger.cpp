#include "emotion/logger.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>

namespace emotion {

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

Logger::~Logger() {
    if (file_.is_open()) file_.close();
}

void Logger::init(const std::string& log_file, LogLevel level, bool console_out) {
    std::lock_guard<std::mutex> g(mtx_);
    level_   = level;
    console_ = console_out;

    if (!log_file.empty()) {
        std::filesystem::path p(log_file);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }
        if (file_.is_open()) file_.close();
        file_.open(log_file, std::ios::app);
    }
}

LogLevel Logger::level_from_string(const std::string& s) {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (l == "debug") return LogLevel::Debug;
    if (l == "warn" || l == "warning") return LogLevel::Warn;
    if (l == "error") return LogLevel::Error;
    return LogLevel::Info;
}

static const char* level_tag(LogLevel lv) {
    switch (lv) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO ";
        case LogLevel::Warn:  return "WARN ";
        case LogLevel::Error: return "ERROR";
    }
    return "?????";
}

void Logger::log(LogLevel level, const std::string& msg) {
    if (level < level_) return;

    auto now      = std::chrono::system_clock::now();
    auto t_c      = std::chrono::system_clock::to_time_t(now);
    auto ms_part  = std::chrono::duration_cast<std::chrono::milliseconds>(
                       now.time_since_epoch()).count() % 1000;

    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &t_c);
#else
    localtime_r(&t_c, &tm_buf);
#endif

    std::ostringstream prefix;
    prefix << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S")
           << '.' << std::setw(3) << std::setfill('0') << ms_part
           << " [" << level_tag(level) << "] ";

    std::lock_guard<std::mutex> g(mtx_);
    if (console_) {
        auto& os = (level >= LogLevel::Warn) ? std::cerr : std::cout;
        os << prefix.str() << msg << '\n';
    }
    if (file_.is_open()) {
        file_ << prefix.str() << msg << '\n';
        file_.flush();
    }
}

} // namespace emotion
