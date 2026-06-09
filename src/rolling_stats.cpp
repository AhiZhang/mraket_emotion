#include "emotion/rolling_stats.hpp"

#include <cmath>

namespace emotion {

namespace {

// Welford 在线"加入一个样本"更新
inline void welford_add(double x, std::size_t& n, double& mean, double& m2) {
    ++n;
    double delta  = x - mean;
    mean         += delta / static_cast<double>(n);
    double delta2 = x - mean;
    m2           += delta * delta2;
}

// Welford "移除一个旧样本" 的反向更新 (West 1979). 在固定窗口移动平均/方差
// 中这是一种数值上较稳的写法; 当窗口很大且数值范围适中时与重新计算几乎一致.
inline void welford_remove(double x, std::size_t& n, double& mean, double& m2) {
    if (n == 0) return;
    if (n == 1) {
        n = 0; mean = 0.0; m2 = 0.0;
        return;
    }
    double new_n  = static_cast<double>(n - 1);
    double delta  = x - mean;
    double new_mean = (mean * static_cast<double>(n) - x) / new_n;
    double delta2 = x - new_mean;
    m2 -= delta * delta2;
    if (m2 < 0.0) m2 = 0.0; // 防止浮点误差导致的轻微负值
    mean = new_mean;
    --n;
}

} // namespace

void RollingStats::push(double x) {
    if (buf_.size() == window_) {
        double old = buf_.front();
        buf_.pop_front();
        std::size_t n = buf_.size() + 1; // 移除前的数量
        welford_remove(old, n, mean_, m2_);
    }
    buf_.push_back(x);
    std::size_t n = buf_.size() - 1; // 加入前的数量
    welford_add(x, n, mean_, m2_);
}

double RollingStats::mean() const noexcept { return mean_; }

double RollingStats::variance() const noexcept {
    if (buf_.size() < 2) return 0.0;
    return m2_ / static_cast<double>(buf_.size() - 1);
}

double RollingStats::stddev() const noexcept {
    double v = variance();
    return v > 0.0 ? std::sqrt(v) : 0.0;
}

double RollingStats::zscore(double x) const noexcept {
    double s = stddev();
    if (buf_.size() < 2 || s == 0.0) return 0.0;
    return (x - mean_) / s;
}

void RollingStats::clear() {
    buf_.clear();
    mean_ = 0.0;
    m2_   = 0.0;
}

} // namespace emotion
