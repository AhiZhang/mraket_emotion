#include "emotion/fetcher.hpp"
#include "emotion/logger.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace emotion {

namespace {

std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',') { out.push_back(cur); cur.clear(); }
        else if (c == '\r') continue;
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

double parse_d(const std::string& s) {
    if (s.empty()) return 0.0;
    try { return std::stod(s); } catch (...) { return 0.0; }
}

// 在 header 中查找列下标; 找不到返回 -1
int idx(const std::vector<std::string>& hdr, const char* name) {
    for (std::size_t i = 0; i < hdr.size(); ++i)
        if (hdr[i] == name) return static_cast<int>(i);
    return -1;
}

class CsvReplayFetcher : public IFetcher {
public:
    CsvReplayFetcher(CsvReplayCfg cfg,
                     std::vector<ClosedEndFundCfg> funds_filter)
        : cfg_(std::move(cfg)),
          fund_filter_(std::move(funds_filter)) {}

    std::string name() const override { return "csv_replay"; }

    DailyMarketSnapshot fetch_for_date(const std::string& iso_date) override {
        DailyMarketSnapshot snap;
        snap.iso_date = iso_date;

        auto stock_path = std::filesystem::path(cfg_.data_dir) / "stocks" / (iso_date + ".csv");
        auto fund_path  = std::filesystem::path(cfg_.data_dir) / "funds"  / (iso_date + ".csv");

        if (!std::filesystem::exists(stock_path)) {
            LOG_DEBUG("csv_replay: 当日 stocks 文件不存在 -> " << stock_path.string());
            return snap;
        }

        snap.stocks = load_stocks(stock_path.string());
        snap.funds  = load_funds(fund_path.string());
        snap.has_data = !snap.stocks.empty();
        return snap;
    }

private:
    std::vector<StockDaily> load_stocks(const std::string& path) {
        std::vector<StockDaily> out;
        std::ifstream ifs(path);
        if (!ifs) return out;

        std::string line;
        if (!std::getline(ifs, line)) return out;
        auto hdr = split_csv(line);

        int i_code    = idx(hdr, "ts_code");      if (i_code < 0)    i_code    = idx(hdr, "code");
        int i_open    = idx(hdr, "open");
        int i_close   = idx(hdr, "close");
        int i_pre     = idx(hdr, "pre_close");
        int i_amount  = idx(hdr, "amount");
        int i_mv      = idx(hdr, "float_mv");     if (i_mv < 0)      i_mv      = idx(hdr, "circ_mv");

        while (std::getline(ifs, line)) {
            if (line.empty()) continue;
            auto v = split_csv(line);
            if (v.size() < hdr.size()) v.resize(hdr.size());

            StockDaily s{};
            if (i_code   >= 0) s.code             = v[i_code];
            if (i_open   >= 0) s.open             = parse_d(v[i_open]);
            if (i_close  >= 0) s.close            = parse_d(v[i_close]);
            if (i_pre    >= 0) s.pre_close        = parse_d(v[i_pre]);
            if (i_amount >= 0) s.amount           = parse_d(v[i_amount]);
            if (i_mv     >= 0) s.float_market_cap = parse_d(v[i_mv]);
            s.valid = !s.code.empty();
            out.push_back(std::move(s));
        }
        LOG_DEBUG("csv_replay: 加载 stocks " << out.size() << " 条 from " << path);
        return out;
    }

    std::vector<ClosedEndFundDaily> load_funds(const std::string& path) {
        std::vector<ClosedEndFundDaily> out;
        std::ifstream ifs(path);
        if (!ifs) return out;

        std::string line;
        if (!std::getline(ifs, line)) return out;
        auto hdr = split_csv(line);

        int i_code = idx(hdr, "code");     if (i_code < 0) i_code = idx(hdr, "ts_code");
        int i_nav  = idx(hdr, "nav");      if (i_nav < 0)  i_nav  = idx(hdr, "unit_nav");
        int i_pri  = idx(hdr, "price");    if (i_pri < 0)  i_pri  = idx(hdr, "close");

        std::unordered_set<std::string> filter;
        for (const auto& f : fund_filter_) filter.insert(f.code);

        while (std::getline(ifs, line)) {
            if (line.empty()) continue;
            auto v = split_csv(line);
            if (v.size() < hdr.size()) v.resize(hdr.size());

            ClosedEndFundDaily f{};
            if (i_code >= 0) f.code  = v[i_code];
            if (i_nav  >= 0) f.nav   = parse_d(v[i_nav]);
            if (i_pri  >= 0) f.price = parse_d(v[i_pri]);
            f.valid = (f.nav > 0.0 && f.price > 0.0);

            if (!filter.empty() && filter.find(f.code) == filter.end()) continue;
            out.push_back(std::move(f));
        }
        LOG_DEBUG("csv_replay: 加载 funds " << out.size() << " 条 from " << path);
        return out;
    }

    CsvReplayCfg                   cfg_;
    std::vector<ClosedEndFundCfg>  fund_filter_;
};

} // namespace

std::unique_ptr<IFetcher> make_csv_replay_fetcher(
    const CsvReplayCfg& cfg,
    const std::vector<ClosedEndFundCfg>& fund_filter) {
    return std::make_unique<CsvReplayFetcher>(cfg, fund_filter);
}

std::unique_ptr<IFetcher> make_fetcher(const Config& cfg) {
    if (cfg.data_provider.type == "csv_replay") {
        return make_csv_replay_fetcher(cfg.data_provider.csv_replay,
                                       cfg.data_provider.closed_end_funds);
    }
#if defined(EMOTION_WITH_CURL)
    if (cfg.data_provider.type == "tushare") {
        return make_tushare_fetcher(cfg.data_provider.tushare,
                                    cfg.data_provider.closed_end_funds);
    }
#endif
    throw std::runtime_error("不支持的 data_provider.type: " + cfg.data_provider.type +
        " (Tushare 需要在编译时启用 EMOTION_WITH_CURL)");
}

} // namespace emotion
