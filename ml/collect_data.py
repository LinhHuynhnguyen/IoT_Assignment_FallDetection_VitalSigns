"""Đọc Serial từ Node 1 (SERIAL_OUTPUT_MODE 2), ghi CSV vào data/{label}_{person}_{nn}.csv.

Ví dụ:
    python collect_data.py --port COM5 --label walk --person A
    python collect_data.py --port /dev/ttyACM0 --label fall --person A
Dừng bằng Ctrl+C.
"""
import argparse
import glob
import os
import time

import serial # pip install pyserial

import config

# Phím gửi cho firmware
KEYS = {"walk" : "w", "idle" : "i", "transition" : "t", "fall" : "f"}
STOP_KEY = "x"

def parse_args():
    p = argparse.ArgumentParser(description="Thu du lieu co nhan tu NODE 1")
    p.add_argument("--port", required=True, help="COM5 or /dev/ttyACM0")
    p.add_argument("--baud", type=int, default=115200)
    p.add_argument("--label", required=True, choices=config.LABELS)
    p.add_argument("--person", required=True, help="Ex: A")

    return p.parse_args()

def next_index(label, person):
    """Số thứ tự file tiếp theo: đếm file đã có rồi cộng 1."""
    pattern = os.path.join(config.DATA_DIR, f"{label}_{person}_*.csv")

    return len(glob.glob(pattern)) + 1

def parse_line(line, label):
    """Trả về (time, ã, ay, az) nếu dòng đúng định dạng và nhãn, không thì None"""
    parts = line.strip().split(",")
    if len(parts) != 5 or parts[4] != label:
        return None
    try:
        t = int(parts[0])
        ax, ay, az = float(parts[1]), float(parts[2]), float(parts[3])
    except ValueError:
        return None

    return t, ax, ay, az

def main():
    args = parse_args()
    os.makedirs(config.DATA_DIR, exist_ok=True)

    idx = next_index(args.label, args.person)
    path = os.path.join(config.DATA_DIR, f"{args.label}_{args.person}_{idx:02d}.csv")

    ser = serial.Serial(args.port, args.baud, timeout=1)
    time.sleep(2)               # mở cổng có thể làm board reset, chờ nó chạy lại
    ser.reset_input_buffer()    # bỏ các dòng log lúc boot

    ser.write(KEYS[args.label].encode())   # bắt đầu thu nhãn này
    print(f"Dang thu '{args.label}' -> {path}  (Ctrl+C de dung)")

    count = 0
    try:
        with open(path, "w", newline="") as f:
            f.write("time,ax,ay,az,label\n")
            while True:
                line = ser.readline().decode(errors="ignore")
                row = parse_line(line, args.label)
                if row is None:
                    continue
                f.write(f"{row[0]},{row[1]:.3f},{row[2]:.3f},{row[3]:.3f},{args.label}\n")
                count += 1
                if count % 50 == 0:                     # mỗi ~1 giây
                    print(f"\r{count} mau ({count / config.SAMPLE_RATE_HZ:.1f} s)", end="")
    except KeyboardInterrupt:
        pass
    finally:
        ser.write(STOP_KEY.encode())    # bảo board dừng in
        ser.close()

    secs = count / config.SAMPLE_RATE_HZ
    print(f"\nXong: {count} mau (~{secs:.1f} s) -> {path}")
    if count < config.WINDOW_SIZE:
        print(f"CANH BAO: it hon 1 cua so ({config.WINDOW_SIZE} mau), file nay se bi bo qua khi train")


if __name__ == "__main__":
    main()
