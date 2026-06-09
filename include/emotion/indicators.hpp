#pragma once

#include <string>
#include <vector>

namespace emotion {

/**
 * 单只股票当日的最小信息集合, 用于聚合市场级指标.
 * 字段命名贴近 Tushare daily 接口, 单位与该接口一致:
 *   - close, open, pre_close: 元
 *   - amount:                 千元      (Tushare daily 字段 'amount')
 *   - float_market_cap:       元        (Tushare daily_basic 字段 'circ_mv' 单位万元, 调用方需做转换)
 */
struct StockDaily {
    std::string code;             // e.g. "600000.SH"
    double      open               = 0.0;
    double      close              = 0.0;
    double      pre_close          = 0.0;
    double      amount             = 0.0;   // 成交额 (元)
    double      float_market_cap   = 0.0;   // 流通市值 (元)
    bool        valid              = true;  // 数据是否有效 (无效则跳过)
};

/**
 * 单只封闭式基金的当日数据.
 * 折价率 = (单位净值 - 市价) / 单位净值
 */
struct ClosedEndFundDaily {
    std::string code;
    double      nav   = 0.0;     // 单位净值
    double      price = 0.0;     // 市价
    bool        valid = true;
};

/**
 * 单日聚合后的三大原始情绪指标.
 */
struct DailyIndicators {
    std::string date;            // ISO "YYYY-MM-DD"
    long long   n_up      = 0;   // 上涨家数
    long long   n_down    = 0;   // 下跌家数
    long long   n_flat    = 0;   // 平盘家数 (信息记录)
    long long   adl       = 0;   // ADL = n_up - n_down

    double      total_turnover    = 0.0;  // 全市场成交额 (元)
    double      total_float_cap   = 0.0;  // 全市场流通市值 (元)
    double      turnover_rate     = 0.0;  // = total_turnover / total_float_cap

    double      mean_discount     = 0.0;  // 封闭基金折价率均值
    bool        discount_valid    = false;
};

namespace indicators {

/**
 * 由全市场个股快照计算 ADL / 换手率.
 * @param stocks       当日所有有效股票数据
 * @param iso_date     日期 (仅写入结果)
 * @param epsilon      涨跌幅判断阈值 (例如 1e-6, 用于处理浮点等于)
 */
DailyIndicators compute_breadth_and_turnover(
    const std::vector<StockDaily>& stocks,
    const std::string&             iso_date,
    double                         epsilon = 1e-6);

/**
 * 由若干封闭式基金当日 NAV/PRICE 计算平均折价率.
 * 若 funds 为空或全部无效, 返回值的 .valid = false (上层应剔除/填充).
 */
struct DiscountResult {
    double mean_discount = 0.0;
    bool   valid         = false;
    int    sample_count  = 0;
};
DiscountResult compute_mean_discount(const std::vector<ClosedEndFundDaily>& funds);

/**
 * 将折价率写入 DailyIndicators (即组合上面两个步骤的结果).
 */
void merge_discount(DailyIndicators& out, const DiscountResult& d);

} // namespace indicators
} // namespace emotion
