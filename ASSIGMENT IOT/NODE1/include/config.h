// include/config.h - cấu hình Node 1 (thiết bị đeo)
#ifndef __CONFIG_H__
#define __CONFIG_H__

// ---------- ESP-NOW ----------
// MAC STA của Node 2 (do Node 2 in ra khi khởi động: "Node 2 STA MAC: ...").
// Muốn thử broadcast thì đổi thành {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}.
#define NODE2_MAC {0x10, 0x20, 0xBA, 0x06, 0x57, 0x94}  // Node 2: 10:20:BA:06:57:94

// Kênh WiFi dùng cho ESP-NOW. PHẢI trùng kênh Node 2.
// ĐÃ CHỐT CẢ NHÓM: kênh 11. Router/hotspot phải đặt kênh cố định 11 (không để Auto).
// Node 2 phát AP ở kênh 11 (web_server.cpp) nên chưa nối router vẫn cùng kênh.
#define ESPNOW_CHANNEL 11

// Chu kỳ gửi gói bình thường (ms). Hợp đồng ghi 1-2 s; tạm để 500 ms để bù mất gói khi Node 2 bận WiFi (báo nhóm). Sự kiện ngã gửi ngay.
#define ESPNOW_SEND_PERIOD_MS 500

// 1 = gửi dữ liệu giả (HR/SpO2 ngẫu nhiên) để B test nhận khi chưa có cảm biến thật
#define USE_FAKE_DATA 0

// ---------- I2C ----------
#ifdef BOARD_C3_SUPERMINI
// ESP32-C3 Super Mini: chân ghi số 4 (SDA) và 3 (SCL) trên board
#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 3
#else
// YoloUNO
#define I2C_SDA_PIN 11
#define I2C_SCL_PIN 12
#endif

// Số lần thử khởi tạo cảm biến (cách nhau 1 s) trước khi bỏ cuộc
#define SENSOR_INIT_RETRIES 5

// ---------- MAX30102 ----------
#define FINGER_IR_THRESHOLD 15000   // IR dưới mức này = không có ngón tay (không tay ~800; hạ từ 50000 vì LED 0x1F yếu)
#define HR_TIMEOUT_MS       8000    // quá lâu không có nhịp mới -> HR không hợp lệ (nới từ 5000 để HR không chớp về --)

// ---------- MPU6050 / phát hiện ngã ----------
#define MPU_SAMPLE_PERIOD_MS 20     // 50 Hz
#define FREEFALL_G_THRESH    0.45f  // pha 1: SVM tụt xuống dưới mức này
#define IMPACT_G_THRESH      1.80f  // pha 2: đỉnh va đập
#define GYRO_CHANGE_THRESH   45.0f  // pha 3: đổi tư thế (deg/s)
#define STILL_GYRO_THRESH    15.0f  // coi là nằm yên (deg/s)
#define PHASE_WINDOW_MS      600    // thời gian chờ giữa các pha
#define STILL_CHECK_MS       1000   // thời gian kiểm tra bất động sau pha 3
#define GRACE_PERIOD_MS      5000   // thời gian ân hạn bấm nút hủy báo giả

// ---------- Chế độ in Serial ----------
// 0 = log trạng thái dễ đọc (mặc định)
// 1 = in "ms,ax,ay,az,svm" mỗi mẫu 50 Hz để vẽ đồ thị (dùng tools/plot_svm.py)
// 2 = thu dữ liệu có nhãn cho TinyML: in "time,ax,ay,az,label"
#define SERIAL_OUTPUT_MODE 0

// ---------- Cách quyết định ngã ----------
// 0 = chỉ dùng ngưỡng (thuật toán 3 pha hiện tại)
// 1 = chỉ dùng TinyML
// 2 = chạy cả hai, ngưỡng quyết định, TinyML chỉ in log để so sánh
#define FALL_MODE 2

#endif
