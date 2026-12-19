// include/config.h - cấu hình Node 1 (thiết bị đeo)
#ifndef __CONFIG_H__
#define __CONFIG_H__

// ---------- ESP-NOW ----------
// MAC STA của Node 2 (Node 2 in ra lúc khởi động); broadcast: FF:FF:FF:FF:FF:FF
#define NODE2_MAC {0x10, 0x20, 0xBA, 0x06, 0x17, 0x90}  // 10:20:BA:06:17:90

// Kênh ESP-NOW, phải trùng Node 2 (nhóm chốt kênh 11, router đặt cố định)
#define ESPNOW_CHANNEL 11

// Chu kỳ gửi gói (ms); sự kiện ngã gửi ngay
#define ESPNOW_SEND_PERIOD_MS 500

// 1 = gửi dữ liệu giả (test khi chưa có cảm biến)
#define USE_FAKE_DATA 0

// ---------- I2C ----------
#ifdef BOARD_C3_SUPERMINI
// C3 Super Mini
#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 3
#else
// YoloUNO
#define I2C_SDA_PIN 11
#define I2C_SCL_PIN 12
#endif

// Số lần thử khởi tạo cảm biến (cách 1 s)
#define SENSOR_INIT_RETRIES 5

// ---------- MAX30102 ----------
#define FINGER_IR_THRESHOLD 15000   // IR dưới mức này = không có ngón tay
#define HR_TIMEOUT_MS       8000    // quá lâu không có nhịp mới -> HR không hợp lệ

// ---------- MPU6050 / phát hiện ngã ----------
#define MPU_SAMPLE_PERIOD_MS 20     // 50 Hz
#define FREEFALL_G_THRESH    0.45f  // pha 1: SVM tụt xuống dưới mức này
#define IMPACT_G_THRESH      1.80f  // pha 2: đỉnh va đập
#define GYRO_CHANGE_THRESH   45.0f  // pha 3: đổi tư thế (deg/s)
#define STILL_GYRO_THRESH    15.0f  // coi là nằm yên (deg/s)
#define PHASE_WINDOW_MS      600    // thời gian chờ giữa các pha
#define STILL_CHECK_MS       1000   // kiểm tra bất động sau pha 3
#define GRACE_PERIOD_MS      5000   // ân hạn bấm nút hủy báo giả

// ---------- Chế độ in Serial ----------
// 0 = log dễ đọc, 1 = in ms,ax,ay,az,svm (vẽ đồ thị), 2 = thu dữ liệu có nhãn cho TinyML
#define SERIAL_OUTPUT_MODE 0

// ---------- Cách quyết định ngã ----------
// 0 = ngưỡng 3 pha, 1 = TinyML, 2 = cả hai (ngưỡng quyết định, TinyML chỉ log)
#define FALL_MODE 1

#endif
