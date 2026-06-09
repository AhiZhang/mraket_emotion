#include "emotion/parser.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>

#include "emotion/logger.hpp"

namespace emotion::parser {

namespace {

// 从 Tushare 标准响应中拿到 (fields, items) 视图
struct TushareTable {
    std::vector<std::string>      fields;
    const nlohmann::json::array_t* items = nullptr;
    const nlohmann::json*          owner = nullptr;  // 持有原 json 引用, 避免悬空
};

TushareTable extract_table(const nlohmann::json& j) {
    if (!j.contains("data") || !j["data"].is_object())
        throw std::runtime_error("Tushare 响应缺少 data 字段");

    const auto& data = j["data"];
    if (!data.contains("fields") || !data["fields"].is_array())
        throw std::runtime_error("Tushare 响应缺少 data.fields");
    if (!data.contains("items") || !data["items"].is_array())
        throw std::runtime_error("Tushare 响应缺少 data.items");

    TushareTable t;
    for (const auto& f : data["fields"]) t.fields.push_back(f.get<std::string>());
    t.items = data["items"].get_ptr<const nlohmann::json::array_t*>();
    t.owner = &data;
    return t;
}

int field_index(const TushareTable& t, const std::string& name) {
    for (std::size_t i = 0; i < t.fields.size(); ++i)
        if (t.fields[i] == name) return static_cast<int>(i);
    return -1;
}

double as_double(const nlohmann::json& v) {
    if (v.is_number())  return v.get<double>();
    if (v.is_string()) {
        try { return std::stod(v.get<std::string>()); }
        catch (...) { return 0.0; }
    }
    return 0.0;
}

std::string as_string(const nlohmann::json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number()) return std::to_string(v.get<long long>());
    return {};
}

} // namespace

std::vector<StockDaily> parse_tushare_daily(
    const std::string& json_text,
    const std::string& amount_field,
    const std::string& open_field,
    const std::string& close_field,
    const std::string& pre_close_field,
    const std::string& code_field) {

    auto j = nlohmann::json::parse(json_text);
    if (j.value("code", 0) != 0)
        throw std::runtime_error("Tushare API 错误: " +
                                 j.value("msg", std::string{"unknown"}));

    TushareTable t = extract_table(j);
    int i_code   = field_index(t, code_field);
    int i_open   = field_index(t, open_field);
    int i_close  = field_index(t, close_field);
    int i_pre    = field_index(t, pre_close_field);
    int i_amount = field_index(t, amount_field);

    std::vector<StockDaily> out;
    out.reserve(t.items ? t.items->size() : 0);

    if (!t.items) return out;
    for (const auto& row : *t.items) {
        if (!row.is_array()) continue;
        StockDaily s{};
        if (i_code  >= 0) s.code      = as_string(row[i_code]);
        if (i_open  >= 0) s.open      = as_double(row[i_open]);
        if (i_close >= 0) s.close     = as_double(row[i_close]);
        if (i_pre   >= 0) s.pre_close = as_double(row[i_pre]);
        // Tushare daily.amount 单位是 千元 -> 转成元
        if (i_amount >= 0) s.amount   = as_double(row[i_amount]) * 1000.0;
        s.valid = !s.code.empty();
        out.push_back(std::move(s));
    }
    return out;
}

void merge_tushare_daily_basic(
    std::vector<StockDaily>& dailies,
    const std::string&       json_text,
    const std::string&       code_field,
    const std::string&       circ_mv_field) {

    auto j = nlohmann::json::parse(json_text);
    if (j.value("code", 0) != 0)
        throw std::runtime_error("Tushare daily_basic 错误: " +
                                 j.value("msg", std::string{"unknown"}));

    TushareTable t = extract_table(j);
    int i_code = field_index(t, code_field);
    int i_mv   = field_index(t, circ_mv_field);
    if (i_code < 0 || i_mv < 0)
        throw std::runtime_error("daily_basic 响应缺少必要字段");

    std::unordered_map<std::string, double> mv_by_code;
    if (t.items) {
        for (const auto& row : *t.items) {
            if (!row.is_array()) continue;
            std::string code = as_string(row[i_code]);
            // circ_mv 单位: 万元 -> 元
            double mv = as_double(row[i_mv]) * 10000.0;
            if (!code.empty()) mv_by_code[code] = mv;
        }
    }

    int merged = 0;
    for (auto& s : dailies) {
        auto it = mv_by_code.find(s.code);
        if (it != mv_by_code.end()) {
            s.float_market_cap = it->second;
            ++merged;
        }
    }
    LOG_DEBUG("daily_basic merged " << merged << "/" << dailies.size());
}

std::vector<ClosedEndFundDaily> parse_tushare_fund_pair(
    const std::string& json_price_text,
    const std::string& json_nav_text,
    const std::string& code_field,
    const std::string& price_field,
    const std::string& nav_field) {

    // 价格表
    auto jp = nlohmann::json::parse(json_price_text);
    auto jn = nlohmann::json::parse(json_nav_text);
    if (jp.value("code", 0) != 0 || jn.value("code", 0) != 0)
        throw std::runtime_error("fund 响应错误");

    TushareTable tp = extract_table(jp);
    TushareTable tn = extract_table(jn);

    int ip_code  = field_index(tp, code_field);
    int ip_price = field_index(tp, price_field);
    int in_code  = field_index(tn, code_field);
    int in_nav   = field_index(tn, nav_field);

    std::unordered_map<std::string, double> price_by_code;
    if (tp.items) {
        for (const auto& row : *tp.items) {
            if (!row.is_array()) continue;
            price_by_code[as_string(row[ip_code])] = as_double(row[ip_price]);
        }
    }

    std::vector<ClosedEndFundDaily> out;
    if (tn.items) {
        for (const auto& row : *tn.items) {
            if (!row.is_array()) continue;
            ClosedEndFundDaily f{};
            f.code  = as_string(row[in_code]);
            f.nav   = as_double(row[in_nav]);
            auto it = price_by_code.find(f.code);
            f.price = (it != price_by_code.end()) ? it->second : 0.0;
            f.valid = (f.nav > 0.0 && f.price > 0.0);
            out.push_back(std::move(f));
        }
    }
    return out;
}

} // namespace emotion::parser
