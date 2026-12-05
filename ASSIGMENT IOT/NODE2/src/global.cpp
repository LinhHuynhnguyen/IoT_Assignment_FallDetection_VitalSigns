#include "global.h"

float glob_hr = 0.0;
float glob_spo2 = 0.0;
bool glob_is_fall = false;
unsigned long glob_last_seen_ms = 0;
bool glob_sensor_valid = false;
portMUX_TYPE glob_alert_mux = portMUX_INITIALIZER_UNLOCKED;

Node1Snapshot readNode1Snapshot() {
    portENTER_CRITICAL(&glob_alert_mux);
    const Node1Snapshot snapshot{glob_hr, glob_spo2, glob_is_fall,
                                 glob_sensor_valid, glob_last_seen_ms};
    portEXIT_CRITICAL(&glob_alert_mux);
    return snapshot;
}

float glob_hr_max_threshold = 120.0;
float glob_hr_min_threshold = 0.0f;
float glob_spo2_min_threshold = 92.0;

String ap_ssid = "ESP32-HEALTH-GW";
String ap_password = "12345678";
String wifi_ssid = "";
String wifi_password = "";

std::atomic_bool isWifiConnected{false};
SemaphoreHandle_t xBinarySemaphoreInternet = NULL;
