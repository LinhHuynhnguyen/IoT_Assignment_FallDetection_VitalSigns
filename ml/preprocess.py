"""Đọc CSV trong data/, cắt cửa sổ, chuẩn hóa, chia train/test THEO FILE."""
import csv
import glob
import os
import random

import numpy as np

import config


def load_csvs():
    """Trả về list (tên_file, mảng (n,3) đơn vị g, chỉ số nhãn)."""
    files = sorted(glob.glob(os.path.join(config.DATA_DIR, "*.csv")))
    recordings = []
    for path in files:
        rows, label = [], None
        with open(path, newline="") as f:
            for r in csv.reader(f):
                # bỏ dòng tiêu đề / dòng hỏng
                if len(r) != 5 or r[4] not in config.LABELS:
                    continue
                try:
                    rows.append([float(r[1]), float(r[2]), float(r[3])])
                except ValueError:
                    continue
                label = r[4]
        if len(rows) < config.WINDOW_SIZE:
            print(f"[preprocess] bo qua {os.path.basename(path)}: qua ngan ({len(rows)} mau)")
            continue
        recordings.append((os.path.basename(path), np.array(rows, dtype=np.float32),
                           config.LABELS.index(label)))
    return recordings


def make_windows(arr):
    """Cắt (n,3) thành (N, WINDOW_SIZE, 3), bước STEP_SIZE, đã chuẩn hóa."""
    out = [arr[i:i + config.WINDOW_SIZE]
           for i in range(0, len(arr) - config.WINDOW_SIZE + 1, config.STEP_SIZE)]
    return np.stack(out) / config.NORM_SCALE


def split_files(recordings):
    """Chia file vào train/test, phân tầng theo nhãn (mỗi nhãn >=2 file thì có >=1 file test)."""
    rng = random.Random(config.SEED)
    train, test = [], []
    for k in range(len(config.LABELS)):
        group = [r for r in recordings if r[2] == k]
        rng.shuffle(group)
        n_test = round(len(group) * config.TEST_RATIO)
        if len(group) >= 2:
            n_test = max(1, n_test)
        test += group[:n_test]
        train += group[n_test:]
    return train, test


def _to_xy(recordings):
    if not recordings:
        return (np.zeros((0, config.WINDOW_SIZE, 3), np.float32), np.zeros((0,), np.int64))
    xs, ys = [], []
    for _, arr, y in recordings:
        w = make_windows(arr)
        xs.append(w)
        ys.append(np.full(len(w), y, dtype=np.int64))
    return np.concatenate(xs).astype(np.float32), np.concatenate(ys)


def get_dataset():
    """Trả về X_train, X_test, y_train, y_test."""
    recordings = load_csvs()
    if not recordings:
        raise SystemExit(f"Khong co du lieu trong {config.DATA_DIR}")
    train, test = split_files(recordings)
    X_train, y_train = _to_xy(train)
    X_test, y_test = _to_xy(test)

    print(f"[preprocess] {len(recordings)} file: {len(train)} train, {len(test)} test")
    print(f"[preprocess] X_train {X_train.shape}, X_test {X_test.shape}")
    for k, name in enumerate(config.LABELS):
        print(f"   {name:9s} train={int((y_train == k).sum()):5d}  test={int((y_test == k).sum()):5d}")
    return X_train, X_test, y_train, y_test


if __name__ == "__main__":
    get_dataset()
