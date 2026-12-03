#!/usr/bin/env python3
"""Tìm các sự kiện "nghi ngã" trong file CSV thu từ Node 1 (ms,ax,ay,az,svm) và in bảng Markdown.

Dùng:  python tools/analyze_events.py evidence.csv

Quy tắc (GIỐNG phần đầu của thuật toán ngã trong firmware):
  pha 1: SVM < FREEFALL_G;  pha 2: SVM > IMPACT_G trong vòng PHASE_S sau pha 1.
Chỉ là phân tích offline trên máy tính. Firmware còn kiểm tra thêm gyro (đổi tư thế)
và 1 s bất động, mà file CSV này không có gyro, nên kết quả KHÔNG thay cho log của thiết bị.
"""
import csv
import sys

FREEFALL_G = 0.5
IMPACT_G = 1.8
PHASE_S = 0.6
MERGE_S = 2.0   # hai sự kiện cách nhau dưới mức này coi là một


def load(path):
    rows = [r for r in csv.reader(open(path))][1:]
    t0 = float(rows[0][0])
    return [(float(r[0]) - t0) / 1000.0 for r in rows], [float(r[4]) for r in rows]


def find_events(t, s):
    events = []
    last_low = None
    for i, (tt, v) in enumerate(zip(t, s)):
        if v < FREEFALL_G:
            last_low = tt
        if v > IMPACT_G and last_low is not None and tt - last_low <= PHASE_S:
            if not events or tt - events[-1]["t_impact"] > MERGE_S:
                events.append({"t_impact": tt, "i": i})
    for e in events:
        lo = [v for tt, v in zip(t, s) if e["t_impact"] - 1.5 <= tt <= e["t_impact"] + 0.5]
        hi = [v for tt, v in zip(t, s) if e["t_impact"] - 0.6 <= tt <= e["t_impact"] + 1.5]
        e["min"] = min(lo)
        e["peak"] = max(hi)
        after = [v for tt, v in zip(t, s) if e["t_impact"] + 1.0 <= tt <= e["t_impact"] + 3.0]
        e["after_max"] = max(after) if after else float("nan")
        e["after_min"] = min(after) if after else float("nan")
    return events


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    t, s = load(sys.argv[1])
    ev = find_events(t, s)
    print(f"File: {sys.argv[1]} | {len(s)} mau | {t[-1]:.1f} s | ~{(len(s)-1)/t[-1]:.0f} Hz")
    print(f"So su kien nghi nga (SVM<{FREEFALL_G} g roi >{IMPACT_G} g trong {PHASE_S} s): {len(ev)}\n")
    print("| STT | Thoi diem (s) | SVM thap nhat (g) | SVM dinh (g) | SVM 1-3 s sau (min-max, g) |")
    print("|---|---|---|---|---|")
    for k, e in enumerate(ev, 1):
        print(f"| {k} | {e['t_impact']:.2f} | {e['min']:.2f} | {e['peak']:.2f} | "
              f"{e['after_min']:.2f} - {e['after_max']:.2f} |")
