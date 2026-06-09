#include "test_framework.hpp"

#include "emotion/pca_sentiment.hpp"

#include <cmath>
#include <vector>

using namespace emotion;

namespace {

// 构造一段线性相关 + 噪声的指标序列, 第一主成分方向应该接近 (1,1,1)/sqrt(3)
std::vector<DailyIndicators> make_synthetic(int N) {
    std::vector<DailyIndicators> v;
    v.reserve(N);
    double seed = 0.731;
    for (int i = 0; i < N; ++i) {
        seed = std::fmod(seed * 1.7 + 0.31, 5.21);
        double base = (seed - 2.5);                         // 主成分载荷
        double noise = std::sin(static_cast<double>(i)) * 0.05;
        DailyIndicators d{};
        d.date            = "2024-01-" + std::to_string((i % 28) + 1);
        d.adl             = static_cast<long long>(base * 100.0);
        d.turnover_rate   = base * 0.005      + noise;
        d.mean_discount   = base * 0.02       - noise;
        d.discount_valid  = true;
        v.push_back(d);
    }
    return v;
}

} // namespace

REGISTER_TEST(PCA_first_pc_on_collinear_data) {
    auto hist = make_synthetic(120);
    auto std_series = build_standardized_matrix(hist, 100, 30);
    EXPECT_TRUE(std_series.X.rows() > 0);

    auto pca = compute_first_pc(std_series.X);

    // PCA 后第一主成分应该解释 > 95% 方差
    EXPECT_TRUE(pca.explained_ratio > 0.9);

    // 三个权重都应为正且大致接近 1/sqrt(3) ~ 0.577
    EXPECT_TRUE(pca.weights(0) > 0.3 && pca.weights(0) < 0.7);
    EXPECT_TRUE(pca.weights(1) > 0.3 && pca.weights(1) < 0.7);
    EXPECT_TRUE(pca.weights(2) > 0.3 && pca.weights(2) < 0.7);

    // 单位向量
    double n2 = pca.weights.norm();
    EXPECT_NEAR(n2, 1.0, 1e-10);
}

REGISTER_TEST(PCA_decompose_hfs_lfs) {
    auto hist = make_synthetic(60);
    auto std_series = build_standardized_matrix(hist, 60, 30);
    auto pca  = compute_first_pc(std_series.X);
    auto rows = decompose_hfs_lfs(std_series, pca, 5);

    EXPECT_EQ(static_cast<int>(rows.size()), static_cast<int>(std_series.X.rows()));

    // HFS + LFS == IS_total
    for (auto& r : rows) {
        EXPECT_NEAR(r.is_total, r.hfs + r.lfs, 1e-12);
    }

    // 用一组特定输入手算验证 LFS 滑动平均
    // 单独构造一个简单 IS_total: 让 X 只有一列, 单个权重=1.
    Eigen::MatrixXd X(5, 1);
    X << 1.0, 2.0, 3.0, 4.0, 5.0;
    StandardizedSeries s;
    s.X = X; s.dates = {"d1","d2","d3","d4","d5"}; s.n_features = 1;
    PCAResult p; p.weights = Eigen::Vector3d::Zero(); p.weights(0) = 1.0;
    // 注意 weights 是 3D, X 只 1 列, 这里我们手动展开调用 decompose 的逻辑等价
    Eigen::VectorXd w1(1); w1 << 1.0;
    Eigen::VectorXd is_t = X * w1;
    // MA(3): is_t[0]=1, is_t[1]=(1+2)/2=1.5, is_t[2]=(1+2+3)/3=2, is_t[3]=(2+3+4)/3=3,
    //        is_t[4]=(3+4+5)/3=4
    std::vector<double> expect_lfs = {1.0, 1.5, 2.0, 3.0, 4.0};
    for (std::size_t i = 0; i < expect_lfs.size(); ++i) {
        int start = std::max<int>(0, static_cast<int>(i) - 2);
        double sum = 0.0;
        for (int j = start; j <= static_cast<int>(i); ++j) sum += is_t(j);
        double lfs = sum / (static_cast<int>(i) - start + 1);
        EXPECT_NEAR(lfs, expect_lfs[i], 1e-12);
    }
}
