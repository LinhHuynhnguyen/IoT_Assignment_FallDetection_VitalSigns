#include "global.h"
#include "espnow_receiver.h"
#include "local_alert.h"
#include "web_server.h"
#include "cloud_coreiot.h"
#include <WiFi.h>
#include <esp_wifi.h>

extern volatile uint32_t espnow_rx_cb_count;
extern volatile int espnow_rx_last_len;
extern volatile uint32_t espnow_drop_count;
extern volatile int espnow_drop_len;
extern volatile uint8_t espnow_drop_src[6];

// DEBUG tam: nghe goi tho tren kenh hien tai de xem Node 1 co toi duoc radio Node 2 khong.
// Dem cac frame "action" (0xD0) - ESP-NOW di trong loai frame nay.
static volatile uint32_t dbg_mgmt_count = 0;
static volatile uint32_t dbg_action_count = 0;
static volatile int dbg_action_rssi = 0;
static volatile uint8_t dbg_action_src[6] = {0};

static void IRAM_ATTR dbgPromiscCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t *pkt = static_cast<const wifi_promiscuous_pkt_t *>(buf);
    dbg_mgmt_count++;
    if (pkt->payload[0] == 0xD0) {
        dbg_action_count++;
        dbg_action_rssi = pkt->rx_ctrl.rssi;
        for (int i = 0; i < 6; i++) dbg_action_src[i] = pkt->payload[10 + i];
    }
}

void setup() {
    Serial.begin(115200);
    delay(3000);
    
    // 1. Tạo Semaphore trước khi tạo Task (Bắt buộc như LAB 4)
    xBinarySemaphoreInternet = xSemaphoreCreateBinary();

    // 2. Bật chế độ AP_STA và khởi động ESP-NOW Receiver
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // tắt modem-sleep để không bỏ lỡ gói ESP-NOW khi đang nối router
    Serial.print("Node 2 STA MAC: ");
    Serial.println(WiFi.macAddress());
    init_espnow_receiver();

    wifi_promiscuous_filter_t filt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(&dbgPromiscCb);
    esp_wifi_set_promiscuous(true);

    // 3. Khởi tạo các Task FreeRTOS
    xTaskCreate(main_server_task,   "WebServer", 8192, NULL, 2, NULL);
    xTaskCreate(task_local_alert,   "OLED_Buzz", 4096, NULL, 2, NULL);
    xTaskCreate(task_cloud_coreiot, "CoreIoT",   8192, NULL, 1, NULL); // Stack 8KB cho MQTT + OTA
}

void loop() {
    logEspNowRx();
    static unsigned long lastChannelLog = 0;
    const unsigned long now = millis();
    if (now - lastChannelLog >= 5000) {
        Serial.printf("[ESP-NOW] Node 2 channel=%d STA connected=%u rx_cb=%lu last_len=%d\n",
                      WiFi.channel(), static_cast<unsigned int>(WiFi.status() == WL_CONNECTED),
                      static_cast<unsigned long>(espnow_rx_cb_count), espnow_rx_last_len);
        Serial.printf("[DROP] count=%lu last_src=%02X:%02X:%02X:%02X:%02X:%02X len=%d\n",
                      static_cast<unsigned long>(espnow_drop_count),
                      espnow_drop_src[0], espnow_drop_src[1], espnow_drop_src[2],
                      espnow_drop_src[3], espnow_drop_src[4], espnow_drop_src[5], espnow_drop_len);
        Serial.printf("[DBG] mgmt=%lu action=%lu last_action_src=%02X:%02X:%02X:%02X:%02X:%02X rssi=%d\n",
                      static_cast<unsigned long>(dbg_mgmt_count), static_cast<unsigned long>(dbg_action_count),
                      dbg_action_src[0], dbg_action_src[1], dbg_action_src[2],
                      dbg_action_src[3], dbg_action_src[4], dbg_action_src[5], dbg_action_rssi);
        lastChannelLog = now;
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}
