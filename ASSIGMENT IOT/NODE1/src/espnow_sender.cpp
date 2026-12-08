// src/espnow_sender.cpp
#include "espnow_sender.h"
#include <esp_err.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_idf_version.h>
#include <WiFi.h>

static volatile uint32_t sent_ok = 0;
static volatile uint32_t sent_fail = 0;
static volatile uint32_t fail_streak = 0;   // số gói liên tiếp không có ACK (dùng để tự dò kênh)

// Tự dò kênh: gửi riêng mà liên tiếp HOP_AFTER_FAILS gói không có ACK thì nhảy sang kênh kế tiếp (1..13).
// Node 2 đi theo kênh router nên kênh có thể khác ESPNOW_CHANNEL; khi có ACK thì giữ kênh đó.
#define HOP_AFTER_FAILS 3
#define HOP_PERIOD_MS   200   // chu kỳ gửi khi đang dò kênh (nhanh hơn bình thường)
#define MAX_CHANNEL     13

// Chữ ký callback gửi đổi từ ESP-IDF 5.5 (Arduino core 3.3+)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void onDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
#else
static void onDataSent(const uint8_t *mac, esp_now_send_status_t status) {
#endif
    if (status == ESP_NOW_SEND_SUCCESS) { sent_ok++; fail_streak = 0; }
    else { sent_fail++; fail_streak++; }
}

static bool isBroadcast(const uint8_t *mac) {
    for (int i = 0; i < 6; i++) if (mac[i] != 0xFF) return false;
    return true;
}

void task_espnow_send(void *pvParameters) {
    WiFi.mode(WIFI_STA); // Bắt buộc bật chế độ STA để dùng ESP-NOW
    WiFi.disconnect();
    WiFi.setTxPower(WIFI_POWER_8_5dBm); // C3 Super Mini: cong suat mac dinh de loi phat, ha xuong cho on dinh
    esp_err_t chErr = esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE); // phải trùng kênh Node 2

    Serial.print("[ESPNOW] MAC Node 1: ");
    Serial.println(WiFi.macAddress());

    // Kiểm tra kênh thật sự đang dùng (để chắc lệnh đặt kênh có tác dụng)
    uint8_t curCh = 0;
    wifi_second_chan_t curSec;
    const esp_err_t getChErr = esp_wifi_get_channel(&curCh, &curSec);
    Serial.printf("[ESPNOW] channel requested=%u actual=%u set=%s (%d) get=%s (%d)\n",
                  ESPNOW_CHANNEL, curCh, esp_err_to_name(chErr), (int)chErr,
                  esp_err_to_name(getChErr), (int)getChErr);
    if (chErr != ESP_OK || getChErr != ESP_OK || curCh != ESPNOW_CHANNEL) {
        vTaskDelete(NULL);
        return;
    }

    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESPNOW] Error initializing ESP-NOW");
        vTaskDelete(NULL);
    }
    esp_now_register_send_cb(onDataSent);

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, node2_mac_addr, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 0;   // 0 = dùng kênh hiện tại của radio (để tự dò kênh được)
    peerInfo.encrypt = false;
    const esp_err_t peerErr = esp_now_add_peer(&peerInfo);
    const uint8_t *mac = peerInfo.peer_addr;
    Serial.printf("[ESPNOW] esp_now_add_peer dst=%02X:%02X:%02X:%02X:%02X:%02X result=%s (%d)\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                  esp_err_to_name(peerErr), (int)peerErr);
    if (peerErr != ESP_OK) {
        vTaskDelete(NULL);
        return;
    }
    if (isBroadcast(node2_mac_addr)) {
        Serial.println("[ESPNOW] Dang gui BROADCAST (chua dat MAC Node 2 trong config.h)");
    }

    uint32_t seq = 0;
    SensorPacket pkt;
    uint8_t last_fall = 0;

    while (1) {
        // Lấy snapshot dữ liệu cảm biến; nếu không lấy được mutex thì bỏ qua lượt này
        bool got = false;
        if (xSemaphoreTake(xDataMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            pkt = glob_data;
            xSemaphoreGive(xDataMutex);
            got = true;
        }

#if USE_FAKE_DATA
        // Dữ liệu giả để B test nhận khi chưa có cảm biến thật
        pkt.hr    = 70 + random(0, 15);
        pkt.spo2  = 96 + random(0, 4);
        pkt.fall  = 0;
        pkt.valid = 1;
        got = true;
#endif

        // Tự dò kênh (chỉ khi gửi riêng; broadcast không có ACK nên không biết đúng hay sai)
        static bool hunting = false;
        static uint32_t ok_at_hop = 0;   // sent_ok lúc nhảy kênh gần nhất, để biết có ACK mới sau đó chưa
        if (!isBroadcast(node2_mac_addr)) {
            if (fail_streak >= HOP_AFTER_FAILS) {
                uint8_t cur = 0; wifi_second_chan_t sec;
                esp_wifi_get_channel(&cur, &sec);
                uint8_t next = (cur % MAX_CHANNEL) + 1;
                esp_wifi_set_channel(next, WIFI_SECOND_CHAN_NONE);
                fail_streak = 0;
                hunting = true;
                ok_at_hop = sent_ok;
                Serial.printf("[ESPNOW] Khong co ACK, thu kenh %u\n", next);
            } else if (hunting && sent_ok > ok_at_hop) {
                uint8_t cur = 0; wifi_second_chan_t sec;
                esp_wifi_get_channel(&cur, &sec);
                hunting = false;
                Serial.printf("[ESPNOW] Da khoa kenh %u (co ACK tu Node 2)\n", cur);
            }
        }

        if (got) {
            pkt.seq = seq++;
            esp_err_t r = esp_now_send(node2_mac_addr, (uint8_t *)&pkt, sizeof(pkt));
            uint8_t ch = 0; wifi_second_chan_t sc;
            esp_wifi_get_channel(&ch, &sc);
            Serial.printf("[ESPNOW] TX seq=%lu hr=%u spo2=%u fall=%u valid=%u ch=%u -> %s (ok=%lu fail=%lu)\n",
                          (unsigned long)pkt.seq, pkt.hr, pkt.spo2, pkt.fall, pkt.valid, ch,
                          r == ESP_OK ? "queued" : "ERR",
                          (unsigned long)sent_ok, (unsigned long)sent_fail);
            last_fall = pkt.fall;
        }

        // Ngủ theo chu kỳ, nhưng thoát sớm nếu task phát hiện ngã gọi xTaskNotifyGive
        // (sự kiện ngã gửi ngay). Khi đang ngã thì gửi dồn mỗi 200 ms.
        uint32_t period = last_fall ? 200 : (hunting ? HOP_PERIOD_MS : ESPNOW_SEND_PERIOD_MS);
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(period));
    }
}
