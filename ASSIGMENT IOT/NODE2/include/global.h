#ifndef __GLOBAL_H__
#define __GLOBAL_H__

#include <Arduino.h>
#include <atomic>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// Dữ liệu cảm biến nhận từ Node 1
constexpr unsigned long NODE1_TIMEOUT_MS = 5000;
extern float glob_hr;
extern float glob_spo2;
extern bool glob_is_fall;
extern unsigned long glob_last_seen_ms;
extern bool glob_sensor_valid;
extern portMUX_TYPE glob_alert_mux;

struct Node1Snapshot {
    float hr;
    float spo2;
    bool is_fall;
    bool sensor_valid;
    unsigned long last_seen_ms;
};

Node1Snapshot readNode1Snapshot();

// Ngưỡng cảnh báo
extern float glob_hr_max_threshold;
extern float glob_hr_min_threshold;
extern float glob_spo2_min_threshold;

// Cấu hình Wi-Fi
extern String ap_ssid;
extern String ap_password;
extern String wifi_ssid;
extern String wifi_password;

// Đồng bộ trạng thái mạng
extern std::atomic_bool isWifiConnected;
extern SemaphoreHandle_t xBinarySemaphoreInternet;

#endif
