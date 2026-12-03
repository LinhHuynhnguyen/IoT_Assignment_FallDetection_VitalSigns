#!/usr/bin/env python3
"""Thu dữ liệu SVM từ Node 1 và vẽ đồ thị, tô màu nền theo trạng thái.

Cách dùng:
  1. Trong include/config.h đặt SERIAL_OUTPUT_MODE 1, nạp firmware.
  2. pip install pyserial matplotlib
  3. ĐÓNG Serial Monitor (cổng COM chỉ một chương trình dùng được).

  a) Đồ thị LIVE (cập nhật liên tục, chỉ hiện N giây gần nhất):
        python tools/plot_svm.py --port COM3 --live --window 10 --out svm.csv
  b) Thu một đoạn rồi vẽ:
        python tools/plot_svm.py --port COM3 --seconds 20 --out svm_walk.csv --png svm_walk.png
  c) Vẽ lại từ file CSV đã lưu:
        python tools/plot_svm.py --csv svm_walk.csv --png svm_walk.png

Định dạng dòng dữ liệu từ firmware: ms,ax,ay,az,svm (đơn vị g). Các dòng khác (log) bị bỏ qua.

Màu nền (phân loại ĐƠN GIẢN chạy trên máy tính, không phải mô hình TinyML):
  xanh = đứng yên, cam = di chuyển / đi bộ, đỏ = nghi ngã (rơi tự do rồi va đập).
"""
import argparse
import csv
import math
import re
import sys
import threading
import time
from collections import deque

LINE = re.compile(r"^\d+,-?\d+\.\d+,-?\d+\.\d+,-?\d+\.\d+,-?\d+\.\d+$")

# ---- Phân loại trạng thái từ SVM ----
STILL, MOVING, FALL = 0, 1, 2
STATE_NAME = {STILL: "Dung yen", MOVING: "Di chuyen / di bo", FALL: "Nghi nga"}
STATE_COLOR = {STILL: "#2ca02c", MOVING: "#ff9f1c", FALL: "#d62728"}

STD_WIN_S = 0.5        # cửa sổ tính độ lệch chuẩn (giây)
STILL_STD_G = 0.04     # độ lệch chuẩn nhỏ hơn mức này = đứng yên
FALL_LOW_G = 0.5       # pha rơi tự do: SVM tụt xuống dưới mức này
FALL_HIGH_G = 1.8      # pha va đập: SVM vọt lên trên mức này
FALL_GAP_S = 0.6       # va đập phải xảy ra trong khoảng này sau rơi tự do
FALL_HOLD_S = 2.0      # giữ màu đỏ thêm bấy nhiêu giây sau khi phát hiện


def classify(ts, ys):
    """Trả về danh sách trạng thái cho từng mẫu (ts: giây, ys: SVM g)."""
    n = len(ys)
    states = [STILL] * n
    last_low = None      # thời điểm gần nhất SVM < FALL_LOW_G
    fall_until = -1.0
    lo = 0
    for i in range(n):
        t = ts[i]
        while ts[lo] < t - STD_WIN_S:
            lo += 1
        w = ys[lo:i + 1]
        mean = sum(w) / len(w)
        std = math.sqrt(sum((v - mean) ** 2 for v in w) / len(w))

        if ys[i] < FALL_LOW_G:
            last_low = t
        if ys[i] > FALL_HIGH_G and last_low is not None and t - last_low <= FALL_GAP_S:
            fall_until = t + FALL_HOLD_S

        if t <= fall_until:
            states[i] = FALL
        elif std < STILL_STD_G:
            states[i] = STILL
        else:
            states[i] = MOVING
    return states


def shade(ax, ts, states):
    """Tô nền theo từng đoạn liên tiếp cùng trạng thái. Trả về các patch để xóa khi vẽ lại."""
    patches = []
    if not ts:
        return patches
    start = 0
    for i in range(1, len(ts) + 1):
        if i == len(ts) or states[i] != states[start]:
            x1 = ts[i] if i < len(ts) else ts[-1]
            patches.append(ax.axvspan(ts[start], x1, color=STATE_COLOR[states[start]],
                                      alpha=0.25, lw=0))
            start = i
    return patches


def add_legend(ax):
    from matplotlib.patches import Patch
    items = [Patch(facecolor=STATE_COLOR[s], alpha=0.35, label=STATE_NAME[s])
             for s in (STILL, MOVING, FALL)]
    ax.legend(handles=items, loc="upper right", fontsize=8)


def save_csv(rows, out):
    with open(out, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["ms", "ax", "ay", "az", "svm"])
        w.writerows(rows)
    print(f"Da luu {len(rows)} mau vao {out}")


def capture(port, baud, seconds, out):
    import serial  # pip install pyserial
    rows = []
    with serial.Serial(port, baud, timeout=1) as ser:
        end = time.time() + seconds
        while time.time() < end:
            line = ser.readline().decode("utf-8", errors="ignore").strip()
            if LINE.match(line):
                rows.append([float(x) for x in line.split(",")])
    if out:
        save_csv(rows, out)
    return rows


def load(path):
    with open(path) as f:
        r = csv.reader(f)
        next(r, None)  # bỏ header
        return [[float(x) for x in row] for row in r if row]


def plot(rows, png):
    import matplotlib.pyplot as plt  # pip install matplotlib
    if not rows:
        sys.exit("Khong co du lieu de ve (kiem tra SERIAL_OUTPUT_MODE=1 va cong COM).")
    t0 = rows[0][0]
    t = [(r[0] - t0) / 1000.0 for r in rows]
    svm = [r[4] for r in rows]
    rate = (len(rows) - 1) / max(t[-1], 1e-6)
    states = classify(t, svm)

    fig, ax = plt.subplots(figsize=(10, 4))
    shade(ax, t, states)
    ax.plot(t, svm, lw=1, color="#1f3b73")
    ax.axhline(1.0, color="gray", ls=":")
    ax.set_xlabel("Thoi gian (s)")
    ax.set_ylabel("SVM (g)")
    ax.set_title(f"SVM tu MPU6050 (~{rate:.0f} Hz, {len(rows)} mau)")
    ax.grid(alpha=0.3)
    add_legend(ax)
    fig.tight_layout()
    if png:
        fig.savefig(png, dpi=150)
        print(f"Da luu anh {png}")
    plt.show()


def live(port, baud, window, out, max_frames=None):
    """Đồ thị cập nhật liên tục. Một luồng đọc serial, luồng chính vẽ."""
    import serial  # pip install pyserial
    import matplotlib.pyplot as plt  # pip install matplotlib
    from matplotlib.animation import FuncAnimation

    all_rows = []                 # toàn bộ dữ liệu (để lưu CSV khi thoát)
    buf = deque()                 # mẫu trong cửa sổ hiển thị: (t_s, svm)
    lock = threading.Lock()
    stop = threading.Event()
    state = {"t0": None}

    def reader():
        try:
            with serial.Serial(port, baud, timeout=0.5) as ser:
                while not stop.is_set():
                    line = ser.readline().decode("utf-8", errors="ignore").strip()
                    if not LINE.match(line):
                        continue
                    vals = [float(x) for x in line.split(",")]
                    with lock:
                        if state["t0"] is None:
                            state["t0"] = vals[0]
                        all_rows.append(vals)
                        buf.append(((vals[0] - state["t0"]) / 1000.0, vals[4]))
        except Exception as e:  # lỗi mở cổng, rút cáp, ...
            print(f"Loi doc serial: {e}")
            state["err"] = str(e)
            stop.set()

    th = threading.Thread(target=reader, daemon=True)
    th.start()

    fig, ax = plt.subplots(figsize=(10, 4))
    (line,) = ax.plot([], [], lw=1, color="#1f3b73")
    ax.axhline(1.0, color="gray", ls=":")
    ax.set_xlabel("Thoi gian (s)")
    ax.set_ylabel("SVM (g)")
    ax.set_ylim(0, 3.5)
    ax.grid(alpha=0.3)
    add_legend(ax)
    title = ax.set_title("Dang cho du lieu...")
    spans = []

    def update(_):
        with lock:
            pts = list(buf)
        if not pts:
            if state.get("err"):
                title.set_text("LOI cong serial: dong Serial Monitor / kiem tra COM roi chay lai")
            return line, title
        t_end = pts[-1][0]
        # bỏ mẫu cũ hơn cửa sổ hiển thị
        with lock:
            while buf and buf[0][0] < t_end - window:
                buf.popleft()
            pts = list(buf)
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        line.set_data(xs, ys)
        ax.set_xlim(max(0, t_end - window), max(window, t_end))
        ax.set_ylim(0, max(3.5, max(ys) * 1.1))

        sts = classify(xs, ys)
        for p in spans:
            p.remove()
        spans[:] = shade(ax, xs, sts)
        title.set_text(f"SVM live: {ys[-1]:.2f} g | Trang thai: {STATE_NAME[sts[-1]]}")
        return line, title

    anim = FuncAnimation(fig, update, interval=100, blit=False,
                         frames=max_frames, cache_frame_data=False,
                         repeat=False)
    try:
        plt.show()
    finally:
        stop.set()
        th.join(timeout=2)
        if out and all_rows:
            save_csv(all_rows, out)
    return anim


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=20)
    ap.add_argument("--out", help="luu CSV khi thu tu serial")
    ap.add_argument("--csv", help="doc CSV co san thay vi serial")
    ap.add_argument("--png", help="luu anh do thi")
    ap.add_argument("--live", action="store_true", help="ve do thi cap nhat lien tuc")
    ap.add_argument("--window", type=float, default=10,
                    help="so giay hien thi trong che do --live (mac dinh 10)")
    a = ap.parse_args()
    if a.csv:
        plot(load(a.csv), a.png)
    elif a.port and a.live:
        live(a.port, a.baud, a.window, a.out)
    elif a.port:
        plot(capture(a.port, a.baud, a.seconds, a.out), a.png)
    else:
        ap.error("can --port hoac --csv")
