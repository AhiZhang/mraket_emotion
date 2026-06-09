#pragma once

// 极简测试框架: 无依赖, 便于在 ZYNQ 上裁剪/原样保留.
//   - REGISTER_TEST(name) 自动注册
//   - EXPECT_*  失败时累计计数, 继续后续断言
//   - test_main.cpp 调用 emotion::tests::run_all() 返回失败数

#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace emotion::tests {

struct TestCase {
    std::string           name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int& current_failures() {
    static int v = 0;
    return v;
}

inline int register_(const std::string& name, std::function<void()> fn) {
    registry().push_back({name, std::move(fn)});
    return 0;
}

inline int run_all() {
    int total_failures = 0;
    int passed         = 0;
    for (auto& tc : registry()) {
        current_failures() = 0;
        std::cout << "[ RUN  ] " << tc.name << '\n';
        try {
            tc.fn();
        } catch (const std::exception& e) {
            std::cerr << "  [EXCEPTION] " << e.what() << '\n';
            ++current_failures();
        }
        if (current_failures() == 0) {
            std::cout << "[  OK  ] " << tc.name << '\n';
            ++passed;
        } else {
            std::cout << "[ FAIL ] " << tc.name
                      << " (" << current_failures() << " failure)\n";
            total_failures += current_failures();
        }
    }
    std::cout << "------------------------------------\n"
              << passed << "/" << registry().size() << " 通过, "
              << total_failures << " 个断言失败\n";
    return total_failures;
}

} // namespace emotion::tests

#define REGISTER_TEST(name)                                                          \
    static void name##_impl();                                                       \
    static const int  name##_reg = ::emotion::tests::register_(#name, name##_impl);  \
    static void name##_impl()

#define EXPECT_TRUE(cond)                                                            \
    do {                                                                             \
        if (!(cond)) {                                                               \
            ++::emotion::tests::current_failures();                                  \
            std::cerr << "  EXPECT_TRUE failed: " #cond                              \
                      << " @ " << __FILE__ << ":" << __LINE__ << '\n';               \
        }                                                                            \
    } while (0)

#define EXPECT_EQ(a, b)                                                              \
    do {                                                                             \
        auto _va = (a); auto _vb = (b);                                              \
        if (!(_va == _vb)) {                                                         \
            ++::emotion::tests::current_failures();                                  \
            std::cerr << "  EXPECT_EQ failed: " #a "(" << _va << ") != "             \
                      << #b "(" << _vb << ") @ "                                     \
                      << __FILE__ << ":" << __LINE__ << '\n';                        \
        }                                                                            \
    } while (0)

#define EXPECT_NEAR(a, b, eps)                                                       \
    do {                                                                             \
        double _va = (a); double _vb = (b);                                          \
        if (std::fabs(_va - _vb) > (eps)) {                                          \
            ++::emotion::tests::current_failures();                                  \
            std::cerr << "  EXPECT_NEAR failed: " #a "(" << _va << ") vs "           \
                      << #b "(" << _vb << ") |diff|=" << std::fabs(_va - _vb)        \
                      << " eps=" << (eps) << " @ "                                   \
                      << __FILE__ << ":" << __LINE__ << '\n';                        \
        }                                                                            \
    } while (0)
