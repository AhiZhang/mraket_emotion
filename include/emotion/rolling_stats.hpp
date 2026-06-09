#pragma once

#include <cstddef>
#include <deque>

namespace emotion {

/**
 * 滚动统计 (固定窗口大小, 在线增量更新).
 *
 * 使用一种数值稳定的"窗口移动"实现:
 *   - 当窗口未满时, 通过 Welford 在线算法累积均值与平方差和(M2);
 *   - 当窗口满后, 移除最老样本同时加入新样本.
 *
 * 标准差使用样本无偏估计 (除以 N-1), 与 pandas .rolling().std() 一致.
 *
 * 设计上保持轻量, 不依赖任何外部库 (Eigen 也不需要), 这样将来移植到 ZYNQ
 * 时这个工具可以独立编译.
 */
class RollingStats {
public:
    explicit RollingStats(std::size_t window) : window_(window) {}

    void push(double x);

    std::size_t size()        const noexcept { return buf_.size(); }
    std::size_t window()      const noexcept { return window_; }
    bool        full()        const noexcept { return buf_.size() == window_; }

    double      mean()        const noexcept;
    double      variance()    const noexcept; // 样本方差 (N-1)
    double      stddev()      const noexcept; // 样本标准差

    // 当前 x 相对于当前窗口的 Z-Score; 若样本不足或标准差为 0 返回 0.
    double      zscore(double x) const noexcept;

    void        clear();

private:
    std::size_t          window_;
    std::deque<double>   buf_;
    // 增量累积量 (Welford). 注意我们每次 push 时同步维护, 数值稳定性优于
    // "平方和减均方"的写法.
    double               mean_ = 0.0;
    double               m2_   = 0.0;
};

} // namespace emotion
