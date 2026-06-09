#pragma once

#include <string>
#include <vector>

#include "emotion/indicators.hpp"

namespace emotion::parser {

/**
 * 解析 Tushare /api/v1 (POST) 风格的 JSON 响应:
 *   {"code":0, "msg":null, "data":{"fields":[...], "items":[[...], ...]}}
 *
 * 给定字段名 -> 字段下标的映射, 解析每一行成 StockDaily.
 *
 * 此实现保持"无副作用 + 异常友好": 解析失败抛 std::runtime_error.
 */
std::vector<StockDaily> parse_tushare_daily(
    const std::string& json_text,
    const std::string& amount_field        = "amount",   // 千元
    const std::string& open_field          = "open",
    const std::string& close_field         = "close",
    const std::string& pre_close_field     = "pre_close",
    const std::string& code_field          = "ts_code");

/**
 * Tushare daily_basic 接口返回 circ_mv (万元单位的流通市值).
 * 我们用 ts_code -> circ_mv(元) 的映射方式合并到 StockDaily.float_market_cap.
 */
void merge_tushare_daily_basic(
    std::vector<StockDaily>& dailies,
    const std::string&       json_text,
    const std::string&       code_field   = "ts_code",
    const std::string&       circ_mv_field = "circ_mv");

/**
 * 解析 Tushare fund_daily / fund_nav 风格的响应, 拿到 (code, price, nav).
 * 这里我们只关心市价: 真实接入时应再请求 fund_nav 拿单位净值.
 */
std::vector<ClosedEndFundDaily> parse_tushare_fund_pair(
    const std::string& json_price_text,
    const std::string& json_nav_text,
    const std::string& code_field   = "ts_code",
    const std::string& price_field  = "close",
    const std::string& nav_field    = "unit_nav");

} // namespace emotion::parser
