# emotion_calculator — A 股市场情绪计算器 (C++17)

按照你提供的设计文档实现, 每个交易日批量获取 A 股市场数据, 计算
**综合情绪指数 IS_total** 及其 **高频 HFS / 低频 LFS** 分量,
为后续金融分析 (例如 VAR 预测隐含波动率曲面) 提供输入.

特点:
- 模块化 8 个组件, 与设计文档逐一对应
- I/O 与算法解耦, 数据源用 `IFetcher` 抽象, 提供 **离线 CSV-Replay** 与 **Tushare Pro** 两种实现
- 滚动统计用 Welford 增量算法, 数值稳定
- 头文件依赖 (Eigen / nlohmann_json) 全部 header-only, 利于 **ZYNQ ARM Linux** 移植
- 自带极简单元测试 (无外部依赖) + Python 参考脚本用于交叉验证

## 目录结构

```
emotion_calculator/
├── CMakeLists.txt
├── vcpkg.json
├── config.json
├── include/emotion/        头文件 (公共接口)
│   ├── config.hpp
│   ├── date_utils.hpp
│   ├── fetcher.hpp
│   ├── indicators.hpp
│   ├── logger.hpp
│   ├── parser.hpp
│   ├── pca_sentiment.hpp
│   ├── rolling_stats.hpp
│   └── storage.hpp
├── src/                    实现
│   ├── main.cpp
│   ├── config.cpp
│   ├── date_utils.cpp
│   ├── fetcher_csv_replay.cpp
│   ├── fetcher_tushare.cpp
│   ├── indicators.cpp
│   ├── logger.cpp
│   ├── parser.cpp
│   ├── pca_sentiment.cpp
│   ├── rolling_stats.cpp
│   └── storage.cpp
├── tests/                  单元测试
│   ├── test_framework.hpp
│   ├── test_main.cpp
│   ├── test_indicators.cpp
│   ├── test_pca_sentiment.cpp
│   └── test_rolling_stats.cpp
├── scripts/
│   ├── gen_sample_data.py          生成离线测试数据
│   └── validate_with_python.py     与 Python 参考实现对比
└── data/                   运行时生成
    ├── sample/             生成的样例数据 (csv_replay 数据源)
    ├── sentiment.csv       最终输出: date,IS_total,HFS,LFS
    └── daily_indicators.csv 每日原始指标 (用于增量回放)
```

## 模块映射 (与你的设计文档一一对应)

| 文档模块 | 对应文件 | 关键类型/函数 |
|---|---|---|
| 1. 配置 | `config.{hpp,cpp}` | `emotion::Config`, `load_config()` |
| 2. 数据获取 | `fetcher.hpp` + `fetcher_csv_replay.cpp` + `fetcher_tushare.cpp` | `IFetcher::fetch_for_date()` |
| 3. 数据解析 | `parser.{hpp,cpp}` | `parse_tushare_daily`, `merge_tushare_daily_basic`, `parse_tushare_fund_pair` |
| 4. 指标计算 | `indicators.{hpp,cpp}` | `compute_breadth_and_turnover`, `compute_mean_discount` |
| 5. 情绪合成 | `pca_sentiment.{hpp,cpp}` | `build_standardized_matrix`, `compute_first_pc`, `decompose_hfs_lfs` |
| 6. 存储 | `storage.{hpp,cpp}` | `IStorage`, `make_csv_storage`, `make_sqlite_storage` |
| 7. 调度 | `main.cpp` | `process_single_date()` + backfill 循环 |
| 8. 日志/工具 | `logger.{hpp,cpp}`, `date_utils.{hpp,cpp}`, `rolling_stats.{hpp,cpp}` | `Logger`, `RollingStats` (Welford 增量) |

## 数据流 (每日)

```
fetcher.fetch_for_date(d)
  -> snap = (stocks[], funds[])
indicators::compute_breadth_and_turnover(stocks)
indicators::compute_mean_discount(funds)
  -> DailyIndicators { ADL, turnover_rate, mean_discount }
storage.upsert_indicators(today)

history = storage.load_recent_indicators(window=250)
pca_sentiment::build_standardized_matrix(history)   # Z-score 化
pca_sentiment::compute_first_pc(X)                  # 取 PC1 载荷
pca_sentiment::decompose_hfs_lfs(X, pca, 22)
  -> rows[ {date, IS_total, HFS, LFS} ]
storage.upsert_sentiment(...)
```

## 构建

### 选项 A: vcpkg + CMake (推荐)

```powershell
# 一次性安装 vcpkg (略). 设置好 VCPKG_ROOT.
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
```

`vcpkg.json` 声明了 4 个依赖 (`eigen3`, `nlohmann-json`, `curl`, `sqlite3`),
CMake 会在首次配置时自动安装到 `vcpkg_installed/`.

### 选项 B: 离线开发 (没装 libcurl/sqlite 也想先编核心)

```powershell
cmake -B build -S . -DEMOTION_WITH_CURL=OFF -DEMOTION_WITH_SQLITE=OFF `
      -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
```

关闭这两项后, 只需要 `eigen3` 和 `nlohmann-json`. Tushare 数据源不可用,
但 CSV-Replay + CSV 存储 完全工作.

### 选项 C: ZYNQ 交叉编译

1. 用 Yocto / Buildroot 生成 ARM Linux SDK
2. `cmake -DCMAKE_TOOLCHAIN_FILE=<your-arm-toolchain.cmake>`
3. 依赖: 交叉编译 `libcurl` + `openssl`, 或直接 `-DEMOTION_WITH_CURL=OFF` 走 CSV-Replay

## 运行

### 1. 生成离线样例数据 (用于离线开发与测试)

```bash
python scripts/gen_sample_data.py
```

会在 `data/sample/stocks/` 与 `data/sample/funds/` 下生成约 120 个交易日的 CSV.

### 2. 单日运行

```bash
./build/bin/emotion_calc -d 2024-06-07
```

### 3. 回测一段历史

```bash
./build/bin/emotion_calc --backfill 2024-01-02 2024-06-30
```

### 4. 检查输出

```text
data/sentiment.csv          # 列: date, IS_total, HFS, LFS
data/daily_indicators.csv   # 列: date, n_up, n_down, ..., turnover_rate, mean_discount
logs/emotion_calculator.log
```

### 5. 切换到 Tushare 在线数据

修改 `config.json`:

```json
{
  "data_provider": {
    "type": "tushare",
    "tushare": { "token": "你的 TUSHARE TOKEN" }
  }
}
```

需要构建时启用 `EMOTION_WITH_CURL=ON`.

## 跨语言验证

```bash
# 1) 先用 C++ 跑全段历史
./build/bin/emotion_calc --backfill 2024-01-02 2024-06-30

# 2) 再用 Python (numpy/pandas/sklearn) 在同一份原始 CSV 上独立计算并对比
python scripts/validate_with_python.py
```

输出会显示每个日期的 `IS_total / HFS / LFS` 在两种实现下的绝对差.

## 单元测试

```bash
ctest --test-dir build --output-on-failure
# 或者直接:
./build/bin/emotion_tests
```

测试覆盖:
- `RollingStats` 增量更新 vs 暴力重算
- ADL / 换手率 / 折价率 边界情况
- PCA 第一主成分方向 (共线数据集应解释 > 90% 方差)
- `HFS + LFS == IS_total`, LFS 与简单滑动平均一致

## 关于折价率获取的注意事项

> 论文中明确使用封闭基金折价率, 但其单位净值通常在 **T+1** 才公布.

实现层面:
- `IFetcher::fetch_for_date(t)` 拉取的是 t 日**已发布**的 NAV.
- 调度上, 上层建议在 t+1 日凌晨运行, 此时 t 日 NAV 已就绪.
- 如果某天 funds 为空, `compute_mean_discount` 会返回 `valid=false`,
  此时 `mean_discount` 维持 0; 你也可以在配置里启用"用上一日折价率填充"
  (留作未来扩展).

## ZYNQ 移植要点

1. **依赖精简**: 若不需要 HTTP, 关闭 `EMOTION_WITH_CURL`; 用调度系统 (定时 cron) 通过
   SFTP/SD 卡灌入 CSV, 走 csv_replay.
2. **存储**: `EMOTION_WITH_SQLITE=OFF` 时仅写 CSV, 减小镜像体积.
3. **核心算法 (`rolling_stats` / `pca_sentiment` / `indicators`)** 完全不依赖
   操作系统服务, 可在裸跑 RTOS 或 PetaLinux 上原样运行.
4. **将来上升到 分钟级**: 将 `compute_first_pc` 的协方差矩阵乘加 + 特征分解
   下沉到 PL (例如用 systolic array 实现 3×3 SVD), 通过 AXI-Stream 与 ARM 交互.

## 后续可扩展点

- 增加 `EastMoney`/`Sina` HTTP 数据源 (实现 `IFetcher` 即可)
- 加入"两融余额 / IPO 数量"等更多代理指标, PCA 自动适配多于 3 列
- 把 `process_single_date` 中重写整段窗口 sentiment 的逻辑改为
  "仅 upsert 最新一日" (生产环境可显著降低 IO)
- 支持节假日日历: 从 Tushare `trade_cal` 接口拉取后缓存到 `data/trade_calendar.csv`
