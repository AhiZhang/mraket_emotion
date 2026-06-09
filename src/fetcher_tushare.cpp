// Tushare Pro 数据获取实现.
//
// 接入说明: Tushare Pro 的接口形式为 POST 一个 JSON, body 形如:
//   {"api_name": "daily", "token": "...", "params": {...}, "fields": "..."}
// 返回 {"code":0, "msg":null, "data": {"fields":[...], "items":[[...],...]}}.
//
// 本文件实现 IFetcher: 拉取某交易日的全市场 daily + daily_basic + 基金价/净值.
// 若 token 未配置, 直接返回 has_data=false (上层会跳过当日).

#include "emotion/fetcher.hpp"
#include "emotion/logger.hpp"
#include "emotion/parser.hpp"
#include "emotion/date_utils.hpp"

#include <chrono>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <thread>

namespace emotion {

namespace {

size_t curl_write_cb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* buf = reinterpret_cast<std::string*>(userdata);
    buf->append(reinterpret_cast<char*>(ptr), size * nmemb);
    return size * nmemb;
}

class CurlGlobal {
public:
    CurlGlobal()  { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobal() { curl_global_cleanup(); }
};

class TushareFetcher : public IFetcher {
public:
    TushareFetcher(TushareCfg cfg, std::vector<ClosedEndFundCfg> funds)
        : cfg_(std::move(cfg)), funds_(std::move(funds)) {
        static CurlGlobal g; (void)g;
    }

    std::string name() const override { return "tushare"; }

    DailyMarketSnapshot fetch_for_date(const std::string& iso_date) override {
        DailyMarketSnapshot snap;
        snap.iso_date = iso_date;

        if (cfg_.token.empty()) {
            LOG_ERROR("Tushare token 未配置, 跳过 " << iso_date);
            return snap;
        }

        std::string compact = date::to_compact(iso_date);

        try {
            // 1) daily 全市场
            std::string body_daily = build_request_body("daily",
                {{"trade_date", compact}},
                "ts_code,open,close,pre_close,amount");
            std::string resp_daily = post_with_retry(body_daily);

            auto stocks = parser::parse_tushare_daily(resp_daily);
            if (stocks.empty()) {
                LOG_INFO("Tushare daily 返回空 (可能非交易日): " << iso_date);
                return snap;
            }

            // 2) daily_basic 流通市值
            std::string body_basic = build_request_body("daily_basic",
                {{"trade_date", compact}},
                "ts_code,circ_mv");
            std::string resp_basic = post_with_retry(body_basic);
            parser::merge_tushare_daily_basic(stocks, resp_basic);

            snap.stocks = std::move(stocks);

            // 3) 封闭基金 (按配置中列出的 code 列表)
            if (!funds_.empty()) {
                snap.funds = fetch_funds(compact);
            }

            snap.has_data = !snap.stocks.empty();
            LOG_INFO("Tushare " << iso_date
                     << ": stocks=" << snap.stocks.size()
                     << " funds="   << snap.funds.size());
        } catch (const std::exception& e) {
            LOG_ERROR("Tushare 获取失败 " << iso_date << ": " << e.what());
        }
        return snap;
    }

private:
    std::vector<ClosedEndFundDaily> fetch_funds(const std::string& compact) {
        std::vector<ClosedEndFundDaily> out;
        for (const auto& f : funds_) {
            try {
                // fund_daily: 市价
                std::string b1 = build_request_body("fund_daily",
                    {{"ts_code", f.code}, {"trade_date", compact}},
                    "ts_code,close");
                std::string r1 = post_with_retry(b1);

                // fund_nav: 单位净值
                std::string b2 = build_request_body("fund_nav",
                    {{"ts_code", f.code}, {"end_date", compact}},
                    "ts_code,unit_nav");
                std::string r2 = post_with_retry(b2);

                auto v = parser::parse_tushare_fund_pair(r1, r2);
                for (auto& x : v) out.push_back(std::move(x));
            } catch (const std::exception& e) {
                LOG_WARN("拉取基金 " << f.code << " 失败: " << e.what());
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        return out;
    }

    std::string build_request_body(
        const std::string& api,
        const std::vector<std::pair<std::string, std::string>>& params,
        const std::string& fields) const {
        nlohmann::json j;
        j["api_name"] = api;
        j["token"]    = cfg_.token;
        j["fields"]   = fields;
        nlohmann::json p = nlohmann::json::object();
        for (auto& kv : params) p[kv.first] = kv.second;
        j["params"] = p;
        return j.dump();
    }

    std::string post_with_retry(const std::string& body) {
        std::string err_last;
        for (int attempt = 0; attempt < cfg_.max_retries; ++attempt) {
            try {
                return post(body);
            } catch (const std::exception& e) {
                err_last = e.what();
                LOG_WARN("Tushare POST 第 " << (attempt + 1) << " 次失败: " << err_last);
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(cfg_.retry_interval_ms));
            }
        }
        throw std::runtime_error("Tushare 多次重试仍失败: " + err_last);
    }

    std::string post(const std::string& body) {
        CURL* curl = curl_easy_init();
        if (!curl) throw std::runtime_error("curl_easy_init 失败");

        std::string buf;
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");

        curl_easy_setopt(curl, CURLOPT_URL,            cfg_.api_url.c_str());
        curl_easy_setopt(curl, CURLOPT_POST,           1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS,     body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,  static_cast<long>(body.size()));
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER,     headers);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,  curl_write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA,      &buf);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT,        static_cast<long>(cfg_.timeout_seconds));
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

        CURLcode rc = curl_easy_perform(curl);
        long http_code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);

        if (rc != CURLE_OK)
            throw std::runtime_error(std::string("curl_easy_perform: ") + curl_easy_strerror(rc));
        if (http_code != 200)
            throw std::runtime_error("HTTP " + std::to_string(http_code));
        return buf;
    }

    TushareCfg                     cfg_;
    std::vector<ClosedEndFundCfg>  funds_;
};

} // namespace

std::unique_ptr<IFetcher> make_tushare_fetcher(
    const TushareCfg& cfg,
    const std::vector<ClosedEndFundCfg>& funds) {
    return std::make_unique<TushareFetcher>(cfg, funds);
}

} // namespace emotion
