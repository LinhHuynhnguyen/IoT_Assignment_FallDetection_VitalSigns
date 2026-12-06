"""Đọc CSV trong data/, cắt cửa sổ, chuẩn hóa, chia train/test THEO FILE."""
import csv
import glob
import os
import random

import numpy as np

import config


def crop_around_peak(arr):
    """Giữ đoạn quanh đỉnh SVM (cú va đập) của một file fall."""
    svm = np.linalg.norm(arr, axis=1)
    k = int(svm.argmax())
    half = int(config.FALL_CROP_SEC * config.SAMPLE_RATE_HZ)
    return arr[max(0, k - half):k + half]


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
        arr = np.array(rows, dtype=np.float32)
        if label == "fall":
            arr = crop_around_peak(arr)
        if len(arr) < config.WINDOW_SIZE:
            print(f"[preprocess] bo qua {os.path.basename(path)}: qua ngan ({len(arr)} mau)")
            continue
        recordings.append((os.path.basename(path), arr, config.LABELS.index(label)))
    return recordings


def make_windows(arr):
    """Cắt (n,3) thành (N, WINDOW_SIZE, NUM_CHANNELS), bước STEP_SIZE.

    Mỗi cửa sổ gồm 4 kênh, rồi chia cho NORM_SCALE:
      - ax, ay, az đã trừ trung bình của chính cửa sổ đó (bỏ trọng lực, nên không
        phụ thuộc hướng đeo)
      - SVM = sqrt(ax^2 + ay^2 + az^2) tính từ giá trị gốc (cũng không phụ thuộc hướng)
    """
    out = [arr[i:i + config.WINDOW_SIZE]
           for i in range(0, len(arr) - config.WINDOW_SIZE + 1, config.STEP_SIZE)]
    w = np.stack(out)                                   # (N, WINDOW_SIZE, 3), đơn vị g
    svm = np.linalg.norm(w, axis=2, keepdims=True)      # (N, WINDOW_SIZE, 1)
    acc = w - w.mean(axis=1, keepdims=True)             # bỏ trọng lực theo từng cửa sổ
    return np.concatenate([acc, svm], axis=2) / config.NORM_SCALE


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
        return (np.zeros((0, config.WINDOW_SIZE, config.NUM_CHANNELS), np.float32), np.zeros((0,), np.int64))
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
