"""Hằng số dùng chung cho thu dữ liệu, huấn luyện và export.
Firmware Node 1 PHẢI dùng cùng giá trị (xem export_tflite.py sinh ra model_data.h)."""

SAMPLE_RATE_HZ = 50                      # khớp MPU_SAMPLE_PERIOD_MS = 20 ms
WINDOW_SEC = 2.0                         # TODO: chốt 1-2 s
STEP_SEC = 0.5                           # bước trượt cửa sổ khi tạo dữ liệu huấn luyện
WINDOW_SIZE = int(SAMPLE_RATE_HZ * WINDOW_SEC)
STEP_SIZE = int(SAMPLE_RATE_HZ * STEP_SEC)

# Thứ tự nhãn = thứ tự đầu ra của model. Không đổi thứ tự sau khi đã huấn luyện.
LABELS = ["walk", "idle", "transition", "fall"]

import os
BASE_DIR = os.path.dirname(os.path.abspath(__file__))
# Có thể ghi đè bằng biến môi trường (dùng khi test với dữ liệu giả)
DATA_DIR = os.environ.get("ML_DATA_DIR", os.path.join(BASE_DIR, "data"))
OUTPUT_DIR = os.environ.get("ML_OUTPUT_DIR", os.path.join(BASE_DIR, "outputs"))
MODEL_KERAS = os.path.join(OUTPUT_DIR, "model.keras")
MODEL_TFLITE = os.path.join(OUTPUT_DIR, "model.tflite")
HEADER_OUT = os.environ.get(
    "ML_HEADER_OUT",
    os.path.join(BASE_DIR, "..", "ASSIGMENT IOT", "NODE1", "include", "model_data.h"))

# Chuẩn hóa đầu vào: x_norm = x_g / NORM_SCALE (MPU6050 đặt dải +-8 g).
# Firmware phải chia cho đúng giá trị này trước khi đưa vào model.
NORM_SCALE = 8.0

# Dau vao model: 4 kenh = (ax, ay, az) da tru trung binh cua cua so (bo trong luc,
# khong phu thuoc huong deo) + SVM goc. Tat ca chia cho NORM_SCALE.
# Firmware (tinyml.cpp) phai tinh y het.
NUM_CHANNELS = 4

# Chia train/test theo file: tỉ lệ file dành cho test ở mỗi nhãn
TEST_RATIO = 0.2

# File fall: chỉ giữ bấy nhiêu giây trước và sau đỉnh va đập (bỏ phần đứng chờ / nằm yên)
FALL_CROP_SEC = 1.5
SEED = 42

# CSV: time,ax,ay,az,label ; ax/ay/az đơn vị g
TIME_UNIT = "ms"                         # TODO: chốt với nhóm (ms hay s)
