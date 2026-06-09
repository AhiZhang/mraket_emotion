"""
生成离线 CSV-Replay 测试数据.

在 ./data/sample/{stocks,funds}/<YYYY-MM-DD>.csv 中生成若干交易日的合成数据.
合成时令"市场情绪"按正弦+随机扰动变化, 使 ADL / 换手率 / 折价率三者相关,
便于验证 PCA 能正确提取第一主成分.

运行:
    python scripts/gen_sample_data.py
"""

import csv
import math
import os
import random
from datetime import date, timedelta

OUT_ROOT = os.path.join(os.path.dirname(__file__), "..", "data", "sample")
STOCK_DIR = os.path.join(OUT_ROOT, "stocks")
FUND_DIR  = os.path.join(OUT_ROOT, "funds")
os.makedirs(STOCK_DIR, exist_ok=True)
os.makedirs(FUND_DIR,  exist_ok=True)

START_DATE = date(2024, 1, 2)
N_DAYS     = 120        # 约 6 个月
N_STOCKS   = 200        # 简化, 真实接入约 5000 只
FUNDS      = ["500056", "184801"]

random.seed(42)

def is_weekday(d): return d.weekday() < 5

def gen_one_day(d, mood):
    """mood ∈ [-1, 1] 控制当日市场气氛."""
    stocks = []
    for i in range(N_STOCKS):
        pre   = round(random.uniform(5, 80), 2)
        # 当日收益: 随 mood 偏正, 加个体噪声
        ret   = mood * 0.01 + random.gauss(0, 0.018)
        close = round(pre * (1 + ret), 2)
        amt   = round(random.uniform(0.5e7, 5e8) * (1 + 0.5 * mood), 2)   # 成交额 (元)
        mv    = round(random.uniform(1e9, 5e10), 2)                      # 流通市值 (元)
        stocks.append({
            "ts_code"  : f"{600000 + i}.SH",
            "open"     : round(pre * (1 + random.gauss(0, 0.003)), 2),
            "close"    : close,
            "pre_close": pre,
            "amount"   : amt,
            "float_mv" : mv,
        })
    funds = []
    for code in FUNDS:
        nav   = round(random.uniform(0.8, 1.5), 4)
        # mood 越高, 折价越小 (即 price 接近 nav)
        discount = max(-0.1, 0.2 - 0.15 * mood + random.gauss(0, 0.01))
        price = round(nav * (1 - discount), 4)
        funds.append({"code": code, "nav": nav, "price": price})
    return stocks, funds

def write_csv(path, header, rows):
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=header)
        w.writeheader()
        for r in rows: w.writerow(r)

def main():
    d = START_DATE
    written = 0
    for _ in range(N_DAYS * 2):    # 留余量以跳过周末
        if written >= N_DAYS: break
        if is_weekday(d):
            mood = math.sin(written / 22.0) * 0.7 + random.gauss(0, 0.15)
            stocks, funds = gen_one_day(d, mood)
            write_csv(os.path.join(STOCK_DIR, f"{d.isoformat()}.csv"),
                      ["ts_code", "open", "close", "pre_close", "amount", "float_mv"],
                      stocks)
            write_csv(os.path.join(FUND_DIR, f"{d.isoformat()}.csv"),
                      ["code", "nav", "price"], funds)
            written += 1
        d += timedelta(days=1)
    print(f"已生成 {written} 个交易日的样例数据到 {OUT_ROOT}")

if __name__ == "__main__":
    main()
