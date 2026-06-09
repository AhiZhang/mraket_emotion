#include "emotion/date_utils.hpp"

#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace emotion::date {

namespace {

bool all_digits(const std::string& s) {
    for (char c : s) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return !s.empty();
}

// 用 mktime 把 Ymd 规范化到 time_t (本地时区), 然后用 localtime 反解.
// 这样可以借助 mktime 自动处理"3 月 32 日 = 4 月 1 日"等溢出.
std::tm to_tm(const Ymd& ymd) {
    std::tm tm{};
    tm.tm_year = ymd.y - 1900;
    tm.tm_mon  = ymd.m - 1;
    tm.tm_mday = ymd.d;
    tm.tm_hour = 12;        // 取中午, 避免本地夏令时切换时跨日
    tm.tm_isdst = -1;
    return tm;
}

Ymd from_tm(const std::tm& tm) {
    return Ymd{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday};
}

} // namespace

bool is_valid(const std::string& s) {
    if (s.size() == 8 && all_digits(s)) return true;
    if (s.size() == 10 && s[4] == '-' && s[7] == '-') {
        return all_digits(s.substr(0, 4)) && all_digits(s.substr(5, 2)) &&
               all_digits(s.substr(8, 2));
    }
    return false;
}

std::string to_compact(const std::string& s) {
    if (s.size() == 10 && s[4] == '-' && s[7] == '-')
        return s.substr(0, 4) + s.substr(5, 2) + s.substr(8, 2);
    return s;
}

std::string to_iso(const std::string& s) {
    if (s.size() == 8 && all_digits(s))
        return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2);
    return s;
}

std::optional<Ymd> parse(const std::string& s) {
    if (!is_valid(s)) return std::nullopt;
    std::string iso = to_iso(s);
    Ymd y;
    y.y = std::stoi(iso.substr(0, 4));
    y.m = std::stoi(iso.substr(5, 2));
    y.d = std::stoi(iso.substr(8, 2));
    return y;
}

std::string format(const Ymd& ymd) {
    std::ostringstream oss;
    oss << ymd.y << '-'
        << std::setw(2) << std::setfill('0') << ymd.m << '-'
        << std::setw(2) << std::setfill('0') << ymd.d;
    return oss.str();
}

std::string today_iso() {
    auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &now);
#else
    localtime_r(&now, &tm_buf);
#endif
    return format(from_tm(tm_buf));
}

std::string add_days(const std::string& iso_date, int delta_days) {
    auto opt = parse(iso_date);
    if (!opt) return iso_date;
    std::tm tm = to_tm(*opt);
    tm.tm_mday += delta_days;
    std::mktime(&tm);              // 规范化
    return format(from_tm(tm));
}

bool is_weekday(const std::string& iso_date) {
    auto opt = parse(iso_date);
    if (!opt) return false;
    std::tm tm = to_tm(*opt);
    std::mktime(&tm);              // 这会填好 tm_wday (0=Sun..6=Sat)
    return tm.tm_wday >= 1 && tm.tm_wday <= 5;
}

} // namespace emotion::date
