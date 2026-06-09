#include "test_framework.hpp"

#include "emotion/rolling_stats.hpp"

#include <cmath>
#include <numeric>
#include <vector>

using emotion::RollingStats;

REGISTER_TEST(RollingStats_basic_window_full) {
    RollingStats rs(3);
    rs.push(1.0);
    rs.push(2.0);
    rs.push(3.0);
    EXPECT_EQ(rs.size(), static_cast<std::size_t>(3));
    EXPECT_TRUE(rs.full());
    EXPECT_NEAR(rs.mean(), 2.0, 1e-12);
    // 样本方差 (1-2)^2 + (2-2)^2 + (3-2)^2 = 2, /(3-1)=1
    EXPECT_NEAR(rs.variance(), 1.0, 1e-12);
    EXPECT_NEAR(rs.stddev(),   1.0, 1e-12);
}

REGISTER_TEST(RollingStats_slide_drops_oldest) {
    RollingStats rs(3);
    for (double v : {1.0, 2.0, 3.0, 4.0}) rs.push(v);
    // 窗口现在是 {2, 3, 4}
    EXPECT_NEAR(rs.mean(),   3.0, 1e-12);
    EXPECT_NEAR(rs.variance(), 1.0, 1e-12);
}

REGISTER_TEST(RollingStats_matches_naive_brute_force) {
    // 与暴力重算对比, 长度 200 的随机序列, 窗口 50
    std::vector<double> data;
    data.reserve(200);
    double x = 0.123;
    for (int i = 0; i < 200; ++i) {
        x = std::fmod(x * 1.9 + 0.5, 7.31);    // 简易 PRNG
        data.push_back(x - 3.65);
    }

    const std::size_t W = 50;
    RollingStats rs(W);
    for (std::size_t i = 0; i < data.size(); ++i) {
        rs.push(data[i]);
        if (i + 1 < W) continue;

        // 暴力计算最近 W 个的均值与方差
        double sum = 0.0;
        for (std::size_t j = i + 1 - W; j <= i; ++j) sum += data[j];
        double mu = sum / W;
        double m2 = 0.0;
        for (std::size_t j = i + 1 - W; j <= i; ++j) {
            double d = data[j] - mu;
            m2 += d * d;
        }
        double var = m2 / (W - 1);
        EXPECT_NEAR(rs.mean(),     mu,  1e-9);
        EXPECT_NEAR(rs.variance(), var, 1e-9);
    }
}

REGISTER_TEST(RollingStats_zscore_zero_when_constant) {
    RollingStats rs(5);
    for (int i = 0; i < 5; ++i) rs.push(7.0);
    EXPECT_NEAR(rs.zscore(7.0), 0.0, 1e-12);
    EXPECT_NEAR(rs.zscore(9.0), 0.0, 1e-12); // stddev=0 -> 0
}
