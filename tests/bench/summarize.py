"""Run with Python 3 and the directory containing counts.csv and frames.csv."""
import csv
import sys
from pathlib import Path
from statistics import mean, pstdev

root = Path(sys.argv[1])


def read(name):
    with (root / name).open(encoding="utf-8-sig", newline="") as stream:
        return [{k: int(v) for k, v in row.items()} for row in csv.DictReader(stream)]


def percentiles(values):
    values = sorted(values)
    return " / ".join(f"{values[(p * len(values) - 1) // 100] / 1e6:.2f}" for p in (50, 95, 99))


counts = read("counts.csv")
frames = read("frames.csv")
start, end = counts[0], counts[-1]
seconds = (end["ns"] - start["ns"]) / 1e9
if seconds < 20 or {f["ch"] for f in frames} != {1, 2, 3, 4}:
    raise ValueError("Incomplete baseline")
cpu = (end["cpu100ns"] - start["cpu100ns"]) / 1e7 / seconds / start["cores"]
rss = [r["rss"] / 2**20 for r in counts]
lines = [
    "# VisionTrace CPU 预览基线", "",
    "四路 NV12，每路 1920×1080，目标 60 FPS。窗口 1280×800，预热 5 秒。",
    f"采样 {seconds:.3f} 秒，共 {len(frames)} 次新帧绘制。进程平均 CPU {cpu:.2%}"
    f"（按 {start['cores']} 个逻辑处理器归一化），工作集采样范围 {min(rss):.1f}–{max(rss):.1f} MiB。",
    "", "各路时长单位为 ms，计数均为采样期增量。", "",
    "|通道|采集 FPS|提交 FPS|新帧绘制 FPS|池丢|队丢|漏拍|未读覆盖|平均转换|平均绘制|绘制间隔标准差|延迟 P50 / P95 / P99|",
    "|---|" + "---:|" * 11,
]
for ch in range(1, 5):
    rows = [r for r in counts if r["ch"] == ch]
    samples = [f for f in frames if f["ch"] == ch]
    delta = {k: rows[-1][k] - rows[0][k] for k in start}
    if (delta["paint"] != len(samples) or delta["ns"] != end["ns"] - start["ns"]
            or any(f["latencyNs"] < 0 for f in samples)):
        raise ValueError(f"CH{ch} inconsistent paint samples")
    gaps = [b["ns"] - a["ns"] for a, b in zip(samples, samples[1:])]
    rates = [f"{delta[k]/seconds:.2f}" for k in ("captured", "submit", "paint")]
    drops = [str(delta[k]) for k in ("poolDrop", "queueDrop", "skip", "overwrite")]
    times = [f"{delta['conversionNs']/delta['submit']/1e6:.3f}",
             f"{mean(f['drawNs'] for f in samples)/1e6:.3f}", f"{pstdev(gaps)/1e6:.3f}",
             percentiles(f["latencyNs"] for f in samples)]
    lines.append("|" + "|".join([f"CH{ch}"] + rates + drops + times) + "|")
lines.extend(["", "延迟从填充后记录的帧时间戳算到 QPainter 绘制结束，按全测量期各路样本取最近秩分位数。"
              "不含屏幕合成与扫描输出。重复绘制同一提交不计数。未读覆盖只统计 DisplaySlot 中尚未被读取就被替换的包。",
              "", "Tracy 分析范围为 Measurement begin 至 Measurement end。预览截图在采样结束后生成。"])
(root / "report.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
