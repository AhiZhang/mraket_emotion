"""
Python 参考实现: 用 pandas / scikit-learn 对同一份 csv_replay 样例数据计算
IS_total / HFS / LFS, 与 C++ 输出 ./data/sentiment.csv 对比.

依赖: numpy pandas scikit-learn

运行:
    1) 先生成数据并执行 C++:
        python scripts/gen_sample_data.py
        ./build/bin/emotion_calc --backfill 2024-01-02 2024-06-30
    2) 然后:
        python scripts/validate_with_python.py
"""

import glob
import os
import sys

import numpy as np
import pandas as pd
from sklearn.decomposition import PCA

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data", "sample")
CPP_SENT = os.path.join(ROOT, "data", "sentiment.csv")

WINDOW   = 250
LFS_MA   = 22
MIN_HIST = 30


def daily_indicators(date_str):
    sp = os.path.join(DATA, "stocks", f"{date_str}.csv")
    fp = os.path.join(DATA, "funds",  f"{date_str}.csv")
    if not os.path.exists(sp):
        return None
    s = pd.read_csv(sp)
    chg = s["close"] - s["pre_close"]
    n_up   = int((chg >  1e-6).sum())
    n_down = int((chg < -1e-6).sum())
    adl    = n_up - n_down
    turnover = s["amount"].sum() / s["float_mv"].sum()

    discount = np.nan
    if os.path.exists(fp):
        f = pd.read_csv(fp)
        f = f[(f["nav"] > 0) & (f["price"] > 0)]
        if len(f) > 0:
            discount = float(((f["nav"] - f["price"]) / f["nav"]).mean())
    return dict(date=date_str, adl=adl, turnover=turnover, discount=discount)


def build_history():
    dates = sorted([os.path.basename(p).replace(".csv", "")
                    for p in glob.glob(os.path.join(DATA, "stocks", "*.csv"))])
    rows = [daily_indicators(d) for d in dates]
    df = pd.DataFrame([r for r in rows if r is not None]).set_index("date")
    return df


def compute_sentiment(df):
    out = []
    arr = df[["adl", "turnover", "discount"]].astype(float)
    for i in range(len(arr)):
        start = max(0, i + 1 - WINDOW)
        win = arr.iloc[start:i + 1].copy()
        if len(win) < MIN_HIST:
            out.append(dict(date=df.index[i], IS_total=np.nan, HFS=np.nan, LFS=np.nan))
            continue
        z = (win - win.mean()) / win.std(ddof=1)
        z = z.fillna(0.0)
        pca = PCA(n_components=1)
        comp = pca.fit_transform(z.values).flatten()
        # 让权重符号与 C++ 一致 (载荷之和为正)
        if pca.components_[0].sum() < 0:
            comp = -comp
        is_total = comp[-1]

        # LFS = 最近 LFS_MA 天的均值, HFS = IS_total - LFS
        # 注意: C++ 实现是用窗口内每日 IS_total 序列做 MA. 为了一致, 这里只复算最新一天
        # 的 LFS, 故近似: 用窗口内最后 LFS_MA 天的 comp 平均.
        tail = comp[-LFS_MA:] if len(comp) >= LFS_MA else comp
        lfs  = float(np.mean(tail))
        hfs  = float(is_total - lfs)
        out.append(dict(date=df.index[i], IS_total=float(is_total),
                        HFS=hfs, LFS=lfs))
    return pd.DataFrame(out).set_index("date")


def main():
    print("[python] 重建每日指标 ...")
    hist = build_history()
    print(f"[python] {len(hist)} 个交易日")
    py = compute_sentiment(hist)
    print(py.tail())

    if not os.path.exists(CPP_SENT):
        print(f"[python] 未找到 C++ 输出 {CPP_SENT}, 仅打印 Python 结果.")
        return 0

    cpp = pd.read_csv(CPP_SENT).set_index("date")
    j   = py.join(cpp, lsuffix="_py", rsuffix="_cpp", how="inner").dropna()
    if j.empty:
        print("[python] 两侧无可比数据.")
        return 0

    diff_is = (j["IS_total_py"] - j["IS_total_cpp"]).abs()
    diff_hf = (j["HFS_py"]      - j["HFS_cpp"]).abs()
    diff_lf = (j["LFS_py"]      - j["LFS_cpp"]).abs()

    print("\n[python] 对比 (绝对差):")
    print(f"  IS_total : max={diff_is.max():.4e}  mean={diff_is.mean():.4e}")
    print(f"  HFS      : max={diff_hf.max():.4e}  mean={diff_hf.mean():.4e}")
    print(f"  LFS      : max={diff_lf.max():.4e}  mean={diff_lf.mean():.4e}")

    tol = 1e-4
    ok = diff_is.max() < tol and diff_hf.max() < tol and diff_lf.max() < tol
    print("\n✅ 验证通过" if ok else "⚠️ 存在数值差异, 请检查滚动窗口与 LFS 定义")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
