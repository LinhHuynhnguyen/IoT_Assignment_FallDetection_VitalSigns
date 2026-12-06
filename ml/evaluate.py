"""Đánh giá model Keras: độ chính xác, ma trận nhầm lẫn, so với thuật toán ngưỡng."""
import os

import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from sklearn.metrics import classification_report, confusion_matrix, ConfusionMatrixDisplay
from tensorflow import keras

import config
from preprocess import get_dataset

FALL = config.LABELS.index("fall")
# Cùng ngưỡng với firmware (config.h): rơi tự do rồi va đập trong một cửa sổ
FREEFALL_G = 0.45
IMPACT_G = 1.80


def threshold_predict(X):
    """Cách ngưỡng đơn giản trên cửa sổ: có đáy < FREEFALL_G rồi đỉnh >= IMPACT_G sau đó."""
    svm = X[:, :, 3] * config.NORM_SCALE   # kenh SVM, doi lai don vi g: (N, WINDOW_SIZE)
    pred = []
    for s in svm:
        low = np.where(s <= FREEFALL_G)[0]
        pred.append(bool(len(low) and (s[low[0]:] >= IMPACT_G).any()))
    return np.array(pred)


def binary_report(name, y_true_fall, y_pred_fall):
    tp = int((y_true_fall & y_pred_fall).sum())
    fp = int((~y_true_fall & y_pred_fall).sum())
    fn = int((y_true_fall & ~y_pred_fall).sum())
    tn = int((~y_true_fall & ~y_pred_fall).sum())
    rec = tp / (tp + fn) if tp + fn else float("nan")
    prec = tp / (tp + fp) if tp + fp else float("nan")
    print(f"{name:10s} TP={tp} FP={fp} FN={fn} TN={tn}  recall={rec:.3f}  precision={prec:.3f}")


def main():
    _, X_test, _, y_test = get_dataset()
    if not len(X_test):
        raise SystemExit("Tap test rong: can it nhat 2 file moi nhan")
    os.makedirs(config.OUTPUT_DIR, exist_ok=True)

    model = keras.models.load_model(config.MODEL_KERAS)
    y_pred = model.predict(X_test, verbose=0).argmax(axis=1)

    print(f"\nAccuracy ({len(config.LABELS)} lop): {(y_pred == y_test).mean():.3f}\n")
    labels = list(range(len(config.LABELS)))
    print(classification_report(y_test, y_pred, labels=labels,
                                target_names=config.LABELS, zero_division=0))

    cm = confusion_matrix(y_test, y_pred, labels=labels)
    disp = ConfusionMatrixDisplay(cm, display_labels=config.LABELS)
    fig, ax = plt.subplots(figsize=(6, 6))
    disp.plot(ax=ax, xticks_rotation=45, colorbar=False)
    plt.tight_layout()
    plt.savefig(os.path.join(config.OUTPUT_DIR, "confusion_matrix.png"), dpi=150)

    print("So sanh nga / khong nga (theo cua so):")
    truth = y_test == FALL
    binary_report("AI", truth, y_pred == FALL)
    binary_report("Nguong", truth, threshold_predict(X_test))


if __name__ == "__main__":
    main()
