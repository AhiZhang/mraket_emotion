#include "emotion/indicators.hpp"

#include <cmath>

namespace emotion::indicators {

DailyIndicators compute_breadth_and_turnover(
    const std::vector<StockDaily>& stocks,
    const std::string&             iso_date,
    double                         epsilon) {

    DailyIndicators out{};
    out.date = iso_date;

    for (const auto& s : stocks) {
        if (!s.valid) continue;

        if (s.pre_close > 0.0) {
            double chg = s.close - s.pre_close;
            if      (chg >  epsilon) ++out.n_up;
            else if (chg < -epsilon) ++out.n_down;
            else                     ++out.n_flat;
        }

        if (std::isfinite(s.amount) && s.amount > 0.0)
            out.total_turnover += s.amount;
        if (std::isfinite(s.float_market_cap) && s.float_market_cap > 0.0)
            out.total_float_cap += s.float_market_cap;
    }

    out.adl = out.n_up - out.n_down;
    out.turnover_rate = (out.total_float_cap > 0.0)
                            ? (out.total_turnover / out.total_float_cap)
                            : 0.0;
    return out;
}

DiscountResult compute_mean_discount(const std::vector<ClosedEndFundDaily>& funds) {
    DiscountResult r{};
    double sum = 0.0;
    int    cnt = 0;
    for (const auto& f : funds) {
        if (!f.valid || f.nav <= 0.0 || f.price <= 0.0) continue;
        // discount = (NAV - PRICE) / NAV; 折价时为正, 溢价时为负
        sum += (f.nav - f.price) / f.nav;
        ++cnt;
    }
    if (cnt > 0) {
        r.mean_discount = sum / static_cast<double>(cnt);
        r.valid         = true;
        r.sample_count  = cnt;
    }
    return r;
}

void merge_discount(DailyIndicators& out, const DiscountResult& d) {
    out.mean_discount  = d.mean_discount;
    out.discount_valid = d.valid;
}

} // namespace emotion::indicators
