#include "emotion/config.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace emotion {

namespace {

template <typename T>
T get_or(const nlohmann::json& j, const char* key, const T& fallback) {
    if (j.contains(key) && !j.at(key).is_null()) return j.at(key).get<T>();
    return fallback;
}

} // namespace

Config load_config(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) throw std::runtime_error("无法打开配置文件: " + path);

    nlohmann::json j;
    try {
        ifs >> j;
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("配置文件 JSON 解析失败: ") + e.what());
    }

    Config c{};

    if (j.contains("data_provider")) {
        const auto& dp = j["data_provider"];
        c.data_provider.type = get_or<std::string>(dp, "type", "csv_replay");

        if (dp.contains("tushare")) {
            const auto& t = dp["tushare"];
            c.data_provider.tushare.token            = get_or<std::string>(t, "token", "");
            c.data_provider.tushare.api_url          = get_or<std::string>(t, "api_url", "http://api.tushare.pro");
            c.data_provider.tushare.timeout_seconds  = get_or<int>(t, "timeout_seconds", 15);
            c.data_provider.tushare.max_retries      = get_or<int>(t, "max_retries", 3);
            c.data_provider.tushare.retry_interval_ms = get_or<int>(t, "retry_interval_ms", 1000);
        }
        if (dp.contains("csv_replay")) {
            const auto& r = dp["csv_replay"];
            c.data_provider.csv_replay.data_dir = get_or<std::string>(r, "data_dir", "./data/sample");
        }
        if (dp.contains("closed_end_funds") && dp["closed_end_funds"].is_array()) {
            for (const auto& f : dp["closed_end_funds"]) {
                ClosedEndFundCfg cf;
                cf.code = get_or<std::string>(f, "code", "");
                cf.name = get_or<std::string>(f, "name", "");
                if (!cf.code.empty()) c.data_provider.closed_end_funds.push_back(cf);
            }
        }
    }

    if (j.contains("computation")) {
        const auto& cp = j["computation"];
        c.computation.rolling_window_days = get_or<int>(cp, "rolling_window_days", 250);
        c.computation.lfs_ma_days         = get_or<int>(cp, "lfs_ma_days", 22);
        c.computation.min_history_days    = get_or<int>(cp, "min_history_days", 30);
        c.computation.pca_components      = get_or<int>(cp, "pca_components", 1);
    }

    if (j.contains("storage")) {
        const auto& s = j["storage"];
        c.storage.type             = get_or<std::string>(s, "type", "csv");
        c.storage.sqlite_path      = get_or<std::string>(s, "sqlite_path", "./data/sentiment.db");
        c.storage.csv_path         = get_or<std::string>(s, "csv_path", "./data/sentiment.csv");
        c.storage.history_csv_path = get_or<std::string>(s, "history_csv_path", "./data/daily_indicators.csv");
    }

    if (j.contains("logging")) {
        const auto& l = j["logging"];
        c.logging.log_file = get_or<std::string>(l, "log_file", "./logs/emotion_calculator.log");
        c.logging.level    = get_or<std::string>(l, "level", "info");
        c.logging.console  = get_or<bool>(l, "console", true);
    }

    if (j.contains("schedule")) {
        const auto& s = j["schedule"];
        c.schedule.run_for_date  = get_or<std::string>(s, "run_for_date", "");
        c.schedule.backfill_from = get_or<std::string>(s, "backfill_from", "");
        c.schedule.backfill_to   = get_or<std::string>(s, "backfill_to", "");
    }

    return c;
}

} // namespace emotion
