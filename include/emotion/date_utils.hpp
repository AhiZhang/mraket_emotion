#pragma once

#include <optional>
#include <string>

namespace emotion::date {

// 内部使用的日期表示: ymd = (年, 月, 日). 用 int 而非 std::chrono 以兼容 C++17.
struct Ymd {
    int y = 1970;
    int m = 1;
    int d = 1;
};

// "YYYY-MM-DD" 与 "YYYYMMDD" 互转 (Tushare 习惯使用 YYYYMMDD)
std::string to_compact(const std::string& iso_date);   // "2024-06-07" -> "20240607"
std::string to_iso(const std::string& compact_date);   // "20240607"   -> "2024-06-07"

// 简单格式校验, 允许 "YYYY-MM-DD" 或 "YYYYMMDD"
bool is_valid(const std::string& date);

// 获取系统当前日期 (本地时区), 返回 "YYYY-MM-DD"
std::string today_iso();

// 自然日加减 (不判断周末). 调度模块按交易日历驱动, 这里只做日历加减.
std::string add_days(const std::string& iso_date, int delta_days);

// 粗略判断 A 股交易日: 周一至周五. 法定节假日由上层调度根据 API 是否返回数据来跳过.
bool is_weekday(const std::string& iso_date);

// 解析 / 格式化
std::optional<Ymd> parse(const std::string& iso_date);
std::string        format(const Ymd& ymd);

} // namespace emotion::date
