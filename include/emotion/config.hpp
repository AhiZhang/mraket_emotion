#pragma once

#include <string>
#include <vector>

namespace emotion {

struct ClosedEndFundCfg {
    std::string code;
    std::string name;
};

struct TushareCfg {
    std::string token;
    std::string api_url            = "http://api.tushare.pro";
    int         timeout_seconds    = 15;
    int         max_retries        = 3;
    int         retry_interval_ms  = 1000;
};

struct CsvReplayCfg {
    // 期望目录布局:
    //   <data_dir>/stocks/YYYY-MM-DD.csv     (列: ts_code,open,close,pre_close,amount,float_mv)
    //   <data_dir>/funds/YYYY-MM-DD.csv      (列: code,nav,price)
    std::string data_dir;
};

struct DataProviderCfg {
    std::string                    type = "csv_replay"; // 或 "tushare"
    TushareCfg                     tushare;
    CsvReplayCfg                   csv_replay;
    std::vector<ClosedEndFundCfg>  closed_end_funds;
};

struct ComputationCfg {
    int rolling_window_days = 250;
    int lfs_ma_days         = 22;
    int min_history_days    = 30;
    int pca_components      = 1;
};

struct StorageCfg {
    std::string type             = "csv";   // "csv" 或 "sqlite"
    std::string sqlite_path      = "./data/sentiment.db";
    std::string csv_path         = "./data/sentiment.csv";
    std::string history_csv_path = "./data/daily_indicators.csv";
};

struct LoggingCfg {
    std::string log_file = "./logs/emotion_calculator.log";
    std::string level    = "info";
    bool        console  = true;
};

struct ScheduleCfg {
    std::string run_for_date;   // 空 = 今天
    std::string backfill_from;  // 空 = 不回测
    std::string backfill_to;
};

struct Config {
    DataProviderCfg data_provider;
    ComputationCfg  computation;
    StorageCfg      storage;
    LoggingCfg      logging;
    ScheduleCfg     schedule;
};

// 从 JSON 文件加载. 解析失败抛 std::runtime_error.
Config load_config(const std::string& path);

} // namespace emotion
