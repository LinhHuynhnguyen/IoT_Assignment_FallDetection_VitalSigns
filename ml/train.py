"""Định nghĩa model Keras và huấn luyện."""
import os

import numpy as np
from sklearn.utils.class_weight import compute_class_weight
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from tensorflow import keras
from tensorflow.keras import layers

import config
from preprocess import get_dataset


def build_model():
    """Model nhỏ để vừa ESP32-S3 (vài nghìn tham số)."""
    model = keras.Sequential([
        layers.Input(shape=(config.WINDOW_SIZE, config.NUM_CHANNELS)),
        layers.Conv1D(16, 5, activation="relu"),
        layers.MaxPooling1D(2),
        layers.Conv1D(32, 5, activation="relu"),
        layers.GlobalAveragePooling1D(),
        layers.Dense(32, activation="relu"),
        layers.Dense(len(config.LABELS), activation="softmax"),
    ])
    model.compile(optimizer="adam",
                  loss="sparse_categorical_crossentropy",
                  metrics=["accuracy"])
    return model


def main():
    keras.utils.set_random_seed(config.SEED)
    X_train, X_test, y_train, y_test = get_dataset()
    os.makedirs(config.OUTPUT_DIR, exist_ok=True)

    # Nhãn ít mẫu (ví dụ fall) được tăng trọng số
    classes = np.unique(y_train)
    weights = compute_class_weight("balanced", classes=classes, y=y_train)
    class_weight = {int(c): float(w) for c, w in zip(classes, weights)}

    model = build_model()
    model.summary()
    val = (X_test, y_test) if len(X_test) else None
    history = model.fit(X_train, y_train, epochs=40, batch_size=32,
                        validation_data=val, class_weight=class_weight, verbose=2)
    model.save(config.MODEL_KERAS)
    print("Da luu", config.MODEL_KERAS)

    plt.figure(figsize=(8, 3))
    plt.subplot(1, 2, 1)
    plt.plot(history.history["loss"], label="train")
    if val:
        plt.plot(history.history["val_loss"], label="test")
    plt.title("loss"); plt.legend()
    plt.subplot(1, 2, 2)
    plt.plot(history.history["accuracy"], label="train")
    if val:
        plt.plot(history.history["val_accuracy"], label="test")
    plt.title("accuracy"); plt.legend()
    plt.tight_layout()
    plt.savefig(os.path.join(config.OUTPUT_DIR, "training_curve.png"), dpi=150)


if __name__ == "__main__":
    main()
