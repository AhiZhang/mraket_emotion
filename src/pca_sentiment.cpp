#include "emotion/pca_sentiment.hpp"

#include <algorithm>
#include <cmath>

namespace emotion {

namespace {

// 对单列做 Z-Score (无偏样本方差).
void zscore_inplace(Eigen::VectorXd& col) {
    int n = static_cast<int>(col.size());
    if (n < 2) return;
    double mean = col.mean();
    Eigen::VectorXd diff = col.array() - mean;
    double var = diff.squaredNorm() / static_cast<double>(n - 1);
    double sd  = std::sqrt(std::max(var, 0.0));
    if (sd > 0.0) col = diff / sd;
    else          col.setZero();
}

} // namespace

StandardizedSeries build_standardized_matrix(
    const std::vector<DailyIndicators>& history,
    std::size_t                         window,
    std::size_t                         min_required) {

    StandardizedSeries result{};

    // 只取最近 window 条
    std::size_t start = (history.size() > window) ? (history.size() - window) : 0;
    std::size_t n     = history.size() - start;
    if (n < min_required) return result;

    result.dates.reserve(n);
    Eigen::MatrixXd X(static_cast<int>(n), 3);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& d = history[start + i];
        result.dates.push_back(d.date);
        X(static_cast<int>(i), 0) = static_cast<double>(d.adl);
        X(static_cast<int>(i), 1) = d.turnover_rate;
        X(static_cast<int>(i), 2) = d.mean_discount;
    }

    // 逐列 Z-Score
    for (int c = 0; c < X.cols(); ++c) {
        Eigen::VectorXd col = X.col(c);
        zscore_inplace(col);
        X.col(c) = col;
    }

    result.X = std::move(X);
    return result;
}

PCAResult compute_first_pc(const Eigen::MatrixXd& X) {
    PCAResult r{};
    if (X.rows() < 2 || X.cols() < 1) return r;

    // X 已是 Z-Score (列均值 ~ 0), 再做一次精确中心化以确保稳定
    Eigen::VectorXd mu = X.colwise().mean();
    Eigen::MatrixXd Xc = X.rowwise() - mu.transpose();

    // 协方差矩阵 (k × k), k = 列数
    Eigen::MatrixXd cov = (Xc.transpose() * Xc) /
                          static_cast<double>(std::max<int>(1, X.rows() - 1));

    Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> solver(cov);
    if (solver.info() != Eigen::Success) return r;

    // 特征值升序; 最大者在最后一列
    int last = static_cast<int>(solver.eigenvalues().size()) - 1;
    Eigen::VectorXd evals = solver.eigenvalues();
    Eigen::MatrixXd evecs = solver.eigenvectors();

    Eigen::VectorXd w = evecs.col(last);

    // 习惯上让权重的"正方向"指向多数指标的正面 (这里取所有载荷之和的符号),
    // 使得不同运行间符号一致, 便于跨日比较.
    if (w.sum() < 0.0) w = -w;

    // 单位化 (eigen 自带, 这里再保护一次)
    double n2 = w.norm();
    if (n2 > 0.0) w /= n2;

    r.weights.head<3>() = (w.size() == 3) ? Eigen::Vector3d(w(0), w(1), w(2))
                                          : Eigen::Vector3d::Zero();

    double total = evals.sum();
    r.explained_ratio = (total > 0.0) ? (evals(last) / total) : 0.0;
    return r;
}

std::vector<SentimentRow> decompose_hfs_lfs(
    const StandardizedSeries& std_series,
    const PCAResult&          pca,
    int                       lfs_ma_days) {

    std::vector<SentimentRow> rows;
    const int N = static_cast<int>(std_series.X.rows());
    if (N == 0) return rows;
    rows.reserve(static_cast<std::size_t>(N));

    Eigen::VectorXd is_total = std_series.X * pca.weights;

    int w = std::max(1, lfs_ma_days);
    for (int i = 0; i < N; ++i) {
        int start = std::max(0, i - w + 1);
        double sum = 0.0;
        for (int j = start; j <= i; ++j) sum += is_total(j);
        double lfs = sum / static_cast<double>(i - start + 1);

        SentimentRow r{};
        r.date     = std_series.dates[static_cast<std::size_t>(i)];
        r.is_total = is_total(i);
        r.lfs      = lfs;
        r.hfs      = r.is_total - lfs;
        rows.push_back(r);
    }
    return rows;
}

} // namespace emotion
