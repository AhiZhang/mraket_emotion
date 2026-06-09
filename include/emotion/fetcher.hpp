#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "emotion/config.hpp"
#include "emotion/indicators.hpp"

namespace emotion {

/**
 * 数据获取层抽象.
 *
 * 设计要点:
 *   - 把所有 "需要从外界拿来的当日数据" 收敛到 fetch_for_date() 一个出口,
 *     让上层 pipeline 完全与数据源解耦, 切换 Tushare / EastMoney / 离线 CSV
 *     回放只需替换一个实现.
 *   - 返回 std::optional 风格: 若该日非交易日 / API 暂无数据, 返回 has_data=false.
 *   - 不抛网络异常给上层 (内部已重试与日志记录), 而是返回 has_data=false.
 */
struct DailyMarketSnapshot {
    std::string                       iso_date;
    std::vector<StockDaily>           stocks;
    std::vector<ClosedEndFundDaily>   funds;
    bool                              has_data = false;
};

class IFetcher {
public:
    virtual ~IFetcher() = default;
    virtual DailyMarketSnapshot fetch_for_date(const std::string& iso_date) = 0;

    // 可选: 描述当前 fetcher 的类型, 便于日志
    virtual std::string name() const = 0;
};

// 工厂: 按配置创建合适的 fetcher
std::unique_ptr<IFetcher> make_fetcher(const Config& cfg);

// 从 <data_dir>/stocks/<date>.csv  与  <data_dir>/funds/<date>.csv 加载历史快照
std::unique_ptr<IFetcher> make_csv_replay_fetcher(const CsvReplayCfg& cfg,
                                                  const std::vector<ClosedEndFundCfg>& fund_filter);

#if defined(EMOTION_WITH_CURL)
std::unique_ptr<IFetcher> make_tushare_fetcher(const TushareCfg& cfg,
                                               const std::vector<ClosedEndFundCfg>& funds);
#endif

} // namespace emotion
