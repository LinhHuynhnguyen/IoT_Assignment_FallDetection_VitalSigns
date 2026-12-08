    // src/espnow_receiver.cpp
#include "espnow_receiver.h"
#include <esp_err.h>
#include <esp_now.h>
#include <freertos/queue.h>

typedef struct __attribute__((packed)) {
    uint8_t hr;
    uint8_t spo2;
    uint8_t fall;
    uint8_t valid;
    uint32_t seq;
} SensorPacket;
static_assert(sizeof(SensorPacket) == 8, "ESP-NOW sensor packet must be 8 bytes");

typedef struct {
    SensorPacket packet;
    uint32_t lost;
    uint8_t source_mac[6];
} RxLogEntry;

volatile uint32_t espnow_rx_cb_count = 0;  // DEBUG: so lan callback nhan duoc goi (ke ca goi sai do dai)
volatile int espnow_rx_last_len = -1;
volatile uint32_t node2_fall_total = 0;   // tổng số lần ngã (tăng 1 mỗi lần fall chuyển 0 -> 1), gửi lên CoreIOT
static uint8_t prev_fall_flag = 0;

// Chi nhan goi tu Node 1. SUA MAC nay thanh MAC in ra tu Node 1 ("[ESPNOW] MAC Node 1: ...").
// Dat NODE1_MAC_FILTER = 0 de tat bo loc (nhan tu moi nguon).
#define NODE1_MAC_FILTER 1
static const uint8_t allowed_node1_mac[6] = {0xB8, 0x1F, 0x3F, 0x0F, 0x3B, 0xF8};

// DEBUG: goi bi loai (sai MAC nguon hoac sai do dai), in ra o main.cpp moi 5 s
volatile uint32_t espnow_drop_count = 0;
volatile int espnow_drop_len = -1;
volatile uint8_t espnow_drop_src[6] = {0};
static QueueHandle_t rx_log_queue = nullptr;
static bool has_last_seq = false;
static uint32_t last_seq = 0;
static uint32_t lost_packets = 0;

static bool checkEspNowSeq(uint32_t seq, unsigned long now_ms) {
    if (!has_last_seq || now_ms - glob_last_seen_ms >= NODE1_TIMEOUT_MS) {
        has_last_seq = true;
        last_seq = seq;
        return true;
    }

    // Phép trừ không dấu vẫn đúng khi seq quay từ UINT32_MAX về 0.
    const uint32_t delta = seq - last_seq;
    if (delta == 0 || delta >= 0x80000000U) {
        return false;
    }

    lost_packets += delta - 1;
    last_seq = seq;
    return true;
}

// Callback nhận gói theo API của framework ESP32 đang dùng.
static void OnDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
    espnow_rx_cb_count++;
    espnow_rx_last_len = len;
#if NODE1_MAC_FILTER
    if (mac == nullptr || memcmp(mac, allowed_node1_mac, sizeof(allowed_node1_mac)) != 0) {
        espnow_drop_count++;
        espnow_drop_len = len;
        if (mac != nullptr) {
            for (int i = 0; i < 6; i++) espnow_drop_src[i] = mac[i];
        }
        return;
    }
#endif
    if (len != sizeof(SensorPacket)) {
        espnow_drop_count++;
        espnow_drop_len = len;
        if (mac != nullptr) {
            for (int i = 0; i < 6; i++) espnow_drop_src[i] = mac[i];
        }
        return;
    }
    {
        SensorPacket pkt;
        memcpy(&pkt, incomingData, sizeof(pkt));
        const unsigned long now_ms = millis();
        if (!checkEspNowSeq(pkt.seq, now_ms)) {
            return;
        }

        portENTER_CRITICAL(&glob_alert_mux);
        glob_hr = pkt.hr;
        glob_spo2 = pkt.spo2;
        glob_is_fall = pkt.fall;
        if (pkt.fall && !prev_fall_flag) node2_fall_total++;
        prev_fall_flag = pkt.fall ? 1 : 0;
        glob_sensor_valid = pkt.valid;
        if (pkt.valid == 0) {
            glob_hr = 0;
            glob_spo2 = 0;
        }
        glob_last_seen_ms = now_ms; // Cập nhật thời điểm nhận tin cuối
        portEXIT_CRITICAL(&glob_alert_mux);
        if (rx_log_queue != nullptr) {
            RxLogEntry entry{pkt, lost_packets, {}};
            memcpy(entry.source_mac, mac, sizeof(entry.source_mac));
            xQueueSend(rx_log_queue, &entry, 0);
        }
    }
}

void init_espnow_receiver() {
    const esp_err_t initResult = esp_now_init();
    if (initResult != ESP_OK) {
        Serial.printf("[ESP-NOW] Init failed: %s (%d)\n", esp_err_to_name(initResult), initResult);
        return;
    }

    rx_log_queue = xQueueCreate(8, sizeof(RxLogEntry));
    if (rx_log_queue == nullptr) {
        Serial.println("[ESP-NOW] Create queue failed");
    }

    const esp_err_t registerResult = esp_now_register_recv_cb(OnDataRecv);
    if (registerResult != ESP_OK) {
        Serial.printf("[ESP-NOW] Register callback failed: %s (%d)\n", esp_err_to_name(registerResult), registerResult);
        esp_now_deinit();
        if (rx_log_queue != nullptr) {
            vQueueDelete(rx_log_queue);
            rx_log_queue = nullptr;
        }
        return;
    }

    Serial.println("[ESP-NOW] RX ready");
}

void logEspNowRx() {
    if (rx_log_queue == nullptr) {
        return;
    }

    RxLogEntry entry;
    while (xQueueReceive(rx_log_queue, &entry, 0) == pdTRUE) {
        const uint8_t *mac = entry.source_mac;
        Serial.printf("[ESP-NOW RX] src=%02X:%02X:%02X:%02X:%02X:%02X seq=%lu lost=%lu hr=%u spo2=%u fall=%u valid=%u\n",
                      mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                      static_cast<unsigned long>(entry.packet.seq),
                      static_cast<unsigned long>(entry.lost),
                      static_cast<unsigned int>(entry.packet.hr),
                      static_cast<unsigned int>(entry.packet.spo2),
                      static_cast<unsigned int>(entry.packet.fall),
                      static_cast<unsigned int>(entry.packet.valid));
    }
}
