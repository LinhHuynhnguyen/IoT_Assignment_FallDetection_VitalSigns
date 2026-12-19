"""Hằng số dùng chung cho thu dữ liệu, huấn luyện và export (firmware dùng cùng giá trị qua model_data.h)."""

SAMPLE_RATE_HZ = 50                      # Hz, khớp MPU_SAMPLE_PERIOD_MS = 20 ms
WINDOW_SEC = 2.0                         # độ dài cửa sổ (giây)
STEP_SEC = 0.5                           # bước trượt cửa sổ (giây)
WINDOW_SIZE = int(SAMPLE_RATE_HZ * WINDOW_SEC)
STEP_SIZE = int(SAMPLE_RATE_HZ * STEP_SEC)

# Thứ tự nhãn = thứ tự đầu ra của model
LABELS = ["walk", "idle", "transition", "fall"]

import os
BASE_DIR = os.path.dirname(os.path.abspath(__file__))
# có thể ghi đè bằng biến môi trường
DATA_DIR = os.environ.get("ML_DATA_DIR", os.path.join(BASE_DIR, "data"))
OUTPUT_DIR = os.environ.get("ML_OUTPUT_DIR", os.path.join(BASE_DIR, "outputs"))
MODEL_KERAS = os.path.join(OUTPUT_DIR, "model.keras")
MODEL_TFLITE = os.path.join(OUTPUT_DIR, "model.tflite")
HEADER_OUT = os.environ.get(
    "ML_HEADER_OUT",
    os.path.join(BASE_DIR, "..", "ASSIGMENT IOT", "NODE1", "include", "model_data.h"))

# Chuẩn hóa đầu vào: x_norm = x_g / NORM_SCALE (dải MPU6050 ±8 g)
NORM_SCALE = 8.0

# Đầu vào model: 4 kênh = ax, ay, az trừ trung bình cửa sổ + SVM gốc
NUM_CHANNELS = 4

# Tỉ lệ file dành cho test (chia theo file)
TEST_RATIO = 0.2

# File fall: giữ ±giây quanh đỉnh va đập
FALL_CROP_SEC = 1.5
SEED = 42

# CSV: time,ax,ay,az,label (đơn vị g)
TIME_UNIT = "ms"                         # đơn vị cột time
