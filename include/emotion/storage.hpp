#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "emotion/indicators.hpp"
#include "emotion/pca_sentiment.hpp"

namespace emotion {

/**
 * 存储后端抽象. 同时维护两张表:
 *   - daily_indicators: 每日原始指标 (用于回放与滚动统计)
 *   - sentiment       : 每日 IS_total/HFS/LFS
 */
class IStorage {
public:
    virtual ~IStorage() = default;

    virtual void init() = 0;

    // 幂等: 同一日期重复写入会覆盖
    virtual void upsert_indicators(const DailyIndicators& row) = 0;
    virtual void upsert_sentiment(const SentimentRow&    row) = 0;

    // 按日期升序返回最近 limit 条; limit <= 0 表示全部.
    virtual std::vector<DailyIndicators>
    load_recent_indicators(int limit) = 0;

    virtual std::optional<SentimentRow>
    get_sentiment(const std::string& iso_date) = 0;
};

std::unique_ptr<IStorage>
make_csv_storage(const std::string& history_csv,
                 const std::string& sentiment_csv);

std::unique_ptr<IStorage>
make_sqlite_storage(const std::string& db_path);

} // namespace emotion
