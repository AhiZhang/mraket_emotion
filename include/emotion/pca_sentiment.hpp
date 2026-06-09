#pragma once

#include <Eigen/Dense>
#include <string>
#include <vector>

#include "emotion/indicators.hpp"

namespace emotion {

/**
 * 标准化后的三大指标序列 (按时间升序排列, 最新一天在最后).
 * 每一行 = 一个时间点, 三列分别为: z_adl, z_turnover, z_discount.
 *
 * 这与论文/Eigen 习惯保持一致 (samples × features), 计算协方差时使用
 * "X^T * X / (N-1)" 形式更直观.
 */
struct StandardizedSeries {
    std::vector<std::string> dates;          // 长度 = N
    Eigen::MatrixXd          X;              // N × 3, Z-score 化后的指标
    int                      n_features = 3;
};

/**
 * 单日 sentiment 输出.
 */
struct SentimentRow {
    std::string date;
    double      is_total = 0.0;
    double      hfs      = 0.0;
    double      lfs      = 0.0;
};

/**
 * PCA 第一主成分权重 + 解释方差比例 (用于诊断).
 */
struct PCAResult {
    Eigen::Vector3d weights         = Eigen::Vector3d::Zero(); // PC1 载荷向量, 单位长度
    double          explained_ratio = 0.0;                     // 第一主成分解释方差比例
};

/**
 * 取出过去 N 天的 [ADL, 换手率, 折价率], 对每列做 Z-Score 标准化.
 *
 * @param history       历史指标序列 (升序). 仅会使用其中后 window 个有效记录.
 * @param window        用于构建 PCA 输入的窗口大小 (例如 250)
 * @param min_required  最少可用样本数; 不足则返回空矩阵 (上层应延后输出 sentiment)
 */
StandardizedSeries build_standardized_matrix(
    const std::vector<DailyIndicators>& history,
    std::size_t                         window,
    std::size_t                         min_required);

/**
 * 对 N × k 标准化矩阵做 PCA, 返回第一主成分的载荷向量 + 解释方差比例.
 * 实现: 对中心化后的 X 求 X^T X / (N-1) 的最大特征向量.
 * (X 已是 Z-score, 期望均值近似 0).
 */
PCAResult compute_first_pc(const Eigen::MatrixXd& X);

/**
 * 由标准化矩阵 + PC1 权重计算每日综合情绪 IS_total = X * weights.
 * 然后做 HFS/LFS 分解:
 *   LFS = MA(IS_total, lfs_ma_days)   (近 lfs_ma_days 天的简单算术平均)
 *   HFS = IS_total - LFS
 *
 * 当 IS_total 长度不足 lfs_ma_days 时, 仍按当前可用样本求均值 (保持序列连续).
 */
std::vector<SentimentRow> decompose_hfs_lfs(
    const StandardizedSeries& std_series,
    const PCAResult&          pca,
    int                       lfs_ma_days);

} // namespace emotion
