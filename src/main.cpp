// main.cpp -- A股市场情绪计算器 主入口
//
// 用法:
//   emotion_calc                       使用默认 ./config.json, 计算 "今天"
//   emotion_calc -c path/to/cfg.json   指定配置文件
//   emotion_calc -d 2024-06-07         单日运行 (覆盖 config 中的 run_for_date)
//   emotion_calc --backfill 2024-01-02 2024-06-30
//                                      指定区间回测 (覆盖 config 中的 schedule)
//
// 退出码:
//   0 = 全部成功
//   1 = 配置错误 / 不可恢复异常
//   2 = 部分日期失败 (其余日期已尽可能完成)

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

#include "emotion/config.hpp"
#include "emotion/date_utils.hpp"
#include "emotion/fetcher.hpp"
#include "emotion/indicators.hpp"
#include "emotion/logger.hpp"
#include "emotion/pca_sentiment.hpp"
#include "emotion/storage.hpp"

namespace {

struct CliArgs {
    std::string config_path  = "./config.json";
    std::string run_for_date;
    std::string backfill_from;
    std::string backfill_to;
    bool        help = false;
};

void print_usage() {
    std::cout <<
        "emotion_calc - A 股市场情绪计算器\n"
        "用法:\n"
        "  emotion_calc [-c config.json] [-d YYYY-MM-DD]\n"
        "  emotion_calc [-c config.json] --backfill YYYY-MM-DD YYYY-MM-DD\n";
}

CliArgs parse_args(int argc, char** argv) {
    CliArgs a;
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("缺少 " + k + " 的参数");
            return argv[++i];
        };
        if (k == "-h" || k == "--help") a.help = true;
        else if (k == "-c" || k == "--config")    a.config_path  = next();
        else if (k == "-d" || k == "--date")      a.run_for_date = next();
        else if (k == "--backfill") {
            a.backfill_from = next();
            a.backfill_to   = next();
        }
        else throw std::runtime_error("未知参数: " + k);
    }
    return a;
}

bool process_single_date(emotion::IFetcher&        fetcher,
                         emotion::IStorage&        storage,
                         const emotion::Config&    cfg,
                         const std::string&        iso_date) {
    using namespace emotion;

    if (!date::is_weekday(iso_date)) {
        LOG_DEBUG("跳过周末: " << iso_date);
        return true;
    }

    LOG_INFO("=== 处理 " << iso_date << " (provider=" << fetcher.name() << ") ===");

    auto snap = fetcher.fetch_for_date(iso_date);
    if (!snap.has_data) {
        LOG_INFO("当日无数据 (非交易日或 API 暂未发布): " << iso_date);
        return true;
    }

    // (1) 基础指标
    auto today_ind = indicators::compute_breadth_and_turnover(
        snap.stocks, iso_date);
    auto discount  = indicators::compute_mean_discount(snap.funds);
    indicators::merge_discount(today_ind, discount);

    LOG_INFO("ADL=" << today_ind.adl
             << "  turnover_rate=" << today_ind.turnover_rate
             << "  mean_discount=" << today_ind.mean_discount
             << " (valid=" << today_ind.discount_valid << ")");

    storage.upsert_indicators(today_ind);

    // (2) 取出包含今天在内的最近 N 天历史, 构建 PCA 输入
    auto history = storage.load_recent_indicators(cfg.computation.rolling_window_days);

    auto std_series = build_standardized_matrix(
        history,
        static_cast<std::size_t>(cfg.computation.rolling_window_days),
        static_cast<std::size_t>(cfg.computation.min_history_days));

    if (std_series.X.rows() == 0) {
        LOG_WARN("历史样本不足 (" << history.size()
                 << " < " << cfg.computation.min_history_days
                 << "), 暂不计算情绪指数");
        return true;
    }

    // (3) PCA -> IS_total -> HFS/LFS
    auto pca  = compute_first_pc(std_series.X);
    auto rows = decompose_hfs_lfs(std_series, pca, cfg.computation.lfs_ma_days);

    LOG_INFO("PCA weights=[" << pca.weights(0) << ", "
                              << pca.weights(1) << ", "
                              << pca.weights(2)
                              << "] explained=" << pca.explained_ratio);

    // 把窗口内每一天的 sentiment 都重新写入存储 (历史会随新数据出现而轻微漂移,
    //   这是滚动 PCA 的正常行为; 真实生产可以只 upsert 最新一天)
    for (const auto& r : rows) storage.upsert_sentiment(r);

    if (!rows.empty()) {
        const auto& last = rows.back();
        LOG_INFO("OUT " << last.date
                 << "  IS_total=" << last.is_total
                 << "  HFS="      << last.hfs
                 << "  LFS="      << last.lfs);
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    using namespace emotion;

    try {
        CliArgs args = parse_args(argc, argv);
        if (args.help) { print_usage(); return 0; }

        Config cfg = load_config(args.config_path);

        // CLI 参数覆盖 config 中的调度区段
        if (!args.run_for_date.empty())  cfg.schedule.run_for_date  = args.run_for_date;
        if (!args.backfill_from.empty()) cfg.schedule.backfill_from = args.backfill_from;
        if (!args.backfill_to.empty())   cfg.schedule.backfill_to   = args.backfill_to;

        Logger::instance().init(
            cfg.logging.log_file,
            Logger::level_from_string(cfg.logging.level),
            cfg.logging.console);

        LOG_INFO("emotion_calc 启动. 配置文件: " << args.config_path);
        LOG_INFO("data_provider=" << cfg.data_provider.type
                 << "  storage="  << cfg.storage.type
                 << "  rolling="  << cfg.computation.rolling_window_days
                 << "  lfs_ma="   << cfg.computation.lfs_ma_days);

        auto fetcher = make_fetcher(cfg);
        auto storage =
            (cfg.storage.type == "sqlite")
                ? make_sqlite_storage(cfg.storage.sqlite_path)
                : make_csv_storage(cfg.storage.history_csv_path, cfg.storage.csv_path);
        storage->init();

        bool partial_failure = false;

        // 模式 1: 回测区间
        if (!cfg.schedule.backfill_from.empty() && !cfg.schedule.backfill_to.empty()) {
            std::string d = cfg.schedule.backfill_from;
            while (d <= cfg.schedule.backfill_to) {
                try {
                    if (!process_single_date(*fetcher, *storage, cfg, d))
                        partial_failure = true;
                } catch (const std::exception& e) {
                    LOG_ERROR("处理 " << d << " 时异常: " << e.what());
                    partial_failure = true;
                }
                d = date::add_days(d, 1);
            }
        }
        // 模式 2: 单日
        else {
            std::string d = cfg.schedule.run_for_date.empty()
                                ? date::today_iso()
                                : cfg.schedule.run_for_date;
            if (!process_single_date(*fetcher, *storage, cfg, d))
                partial_failure = true;
        }

        LOG_INFO("emotion_calc 结束.");
        return partial_failure ? 2 : 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "致命错误: %s\n", e.what());
        return 1;
    }
}
