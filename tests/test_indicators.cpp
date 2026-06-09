#include "test_framework.hpp"

#include "emotion/indicators.hpp"

using namespace emotion;

REGISTER_TEST(Indicators_adl_and_turnover) {
    std::vector<StockDaily> v;
    auto mk = [](const char* code, double pre, double close, double amt, double mv) {
        StockDaily s; s.code = code;
        s.pre_close = pre; s.close = close;
        s.amount = amt; s.float_market_cap = mv; s.valid = true;
        return s;
    };
    v.push_back(mk("A.SH", 10.0, 11.0, 1.0e8, 1.0e10)); // up
    v.push_back(mk("B.SH", 20.0, 19.0, 2.0e8, 5.0e10)); // down
    v.push_back(mk("C.SZ", 30.0, 30.0, 3.0e8, 4.0e10)); // flat
    v.push_back(mk("D.SZ",  5.0,  6.5, 5.0e7, 5.0e9 )); // up

    auto r = indicators::compute_breadth_and_turnover(v, "2024-06-07");
    EXPECT_EQ(r.n_up,    static_cast<long long>(2));
    EXPECT_EQ(r.n_down,  static_cast<long long>(1));
    EXPECT_EQ(r.n_flat,  static_cast<long long>(1));
    EXPECT_EQ(r.adl,     static_cast<long long>(1));

    double total_amt = 1.0e8 + 2.0e8 + 3.0e8 + 5.0e7;
    double total_mv  = 1.0e10 + 5.0e10 + 4.0e10 + 5.0e9;
    EXPECT_NEAR(r.total_turnover,  total_amt, 1e-3);
    EXPECT_NEAR(r.total_float_cap, total_mv,  1e-3);
    EXPECT_NEAR(r.turnover_rate,   total_amt / total_mv, 1e-12);
}

REGISTER_TEST(Indicators_discount_mean) {
    std::vector<ClosedEndFundDaily> funds;
    auto mk = [](const char* code, double nav, double pri) {
        ClosedEndFundDaily f; f.code = code; f.nav = nav; f.price = pri;
        f.valid = (nav > 0 && pri > 0); return f;
    };
    funds.push_back(mk("F1", 1.20, 1.00));        // (1.2-1.0)/1.2 = 0.1666..
    funds.push_back(mk("F2", 0.90, 1.00));        // (0.9-1.0)/0.9 = -0.1111..
    funds.push_back(mk("F3", 1.50, 0.00));        // invalid
    auto r = indicators::compute_mean_discount(funds);
    EXPECT_TRUE(r.valid);
    EXPECT_EQ(r.sample_count, 2);
    double expected = ((1.20 - 1.00) / 1.20 + (0.90 - 1.00) / 0.90) / 2.0;
    EXPECT_NEAR(r.mean_discount, expected, 1e-12);
}

REGISTER_TEST(Indicators_discount_empty) {
    std::vector<ClosedEndFundDaily> none;
    auto r = indicators::compute_mean_discount(none);
    EXPECT_TRUE(!r.valid);
    EXPECT_EQ(r.sample_count, 0);
}
