#include "global.h"
#include "cloud_coreiot.h"
#include "local_alert.h"
#include <PubSubClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <HTTPUpdate.h>
#include <cmath>

WiFiClient espClient;
PubSubClient mqttClient(espClient);

const char* COREIOT_SERVER = "app.coreiot.io";
const char* ACCESS_TOKEN   = "YenLinh2162006";

static constexpr char rpc_request_prefix[] = "v1/devices/me/rpc/request/";
static constexpr unsigned long mqtt_retry_ms = 5000;
static constexpr unsigned long threshold_retry_ms = 5000;
static constexpr unsigned long telemetry_period_ms = 2000;

static char pending_threshold_response[64] = {};
static unsigned long threshold_request_ms = 0;
static unsigned long threshold_request_id = 0;
static bool thresholds_synced = false;
extern volatile uint32_t node2_fall_total;

static bool handleSetBuzzer(JsonVariantConst params) {
    if (!params.is<bool>()) {
        return false;
    }

    const bool enabled = params.as<bool>();
    setManualBuzzer(enabled);
    return true;
}

static void replySetBuzzer(const char* requestId, bool accepted) {
    if (*requestId == '\0') {
        return;
    }
    for (const char* digit = requestId; *digit != '\0'; ++digit) {
        if (*digit < '0' || *digit > '9') {
            return;
        }
    }

    char topic[64];
    const int topicLength = snprintf(topic, sizeof(topic), "v1/devices/me/rpc/response/%s", requestId);
    if (topicLength < 0 || static_cast<size_t>(topicLength) >= sizeof(topic)) {
        return;
    }

    const char* response = "{\"success\":false,\"error\":\"params_must_be_boolean\"}";
    if (accepted) {
        response = isBuzzerOn() ? "{\"success\":true,\"enabled\":true}" :
                                  "{\"success\":true,\"enabled\":false}";
    }
    if (!mqttClient.publish(topic, response)) {
        Serial.println("[CoreIoT] Could not reply to setBuzzer");
    }
}

static void applyHrThresholds(float nextHrMin, float nextHrMax) {
    if (!std::isfinite(nextHrMin) || !std::isfinite(nextHrMax) ||
        nextHrMin < 0.0f || nextHrMin >= nextHrMax) {
        Serial.println("[CoreIoT] HR thresholds rejected: expected 0 <= hr_min < hr_max");
        return;
    }

    portENTER_CRITICAL(&glob_alert_mux);
    glob_hr_min_threshold = nextHrMin;
    glob_hr_max_threshold = nextHrMax;
    portEXIT_CRITICAL(&glob_alert_mux);
    Serial.printf("[CoreIoT] HR thresholds: hr_min=%.2f hr_max=%.2f\n", nextHrMin, nextHrMax);
}

static void applySharedAttributes(JsonObjectConst attrs) {
    const JsonVariantConst hrMin = attrs["hr_min"];
    const JsonVariantConst hrMax = attrs["hr_max"];
    const bool hasHrMin = hrMin.is<float>();
    const bool hasHrMax = hrMax.is<float>();
    if (hasHrMin || hasHrMax) {
        const float nextHrMin = hasHrMin ? hrMin.as<float>() : glob_hr_min_threshold;
        const float nextHrMax = hasHrMax ? hrMax.as<float>() : glob_hr_max_threshold;
        applyHrThresholds(nextHrMin, nextHrMax);
    }

    const JsonVariantConst spo2Min = attrs["spo2_min"];
    if (!spo2Min.is<float>()) {
        return;
    }

    const float nextSpo2Min = spo2Min.as<float>();
    if (!(nextSpo2Min > 0.0f && nextSpo2Min <= 100.0f)) {
        Serial.println("[CoreIoT] SpO2 threshold rejected: expected 0 < spo2_min <= 100");
        return;
    }

    portENTER_CRITICAL(&glob_alert_mux);
    glob_spo2_min_threshold = nextSpo2Min;
    portEXIT_CRITICAL(&glob_alert_mux);
    Serial.printf("[CoreIoT] SpO2 threshold: spo2_min=%.2f\n", nextSpo2Min);
}

static void requestSharedThresholds(unsigned long now) {
    threshold_request_ms = now;
    pending_threshold_response[0] = '\0';
    const unsigned long requestId = ++threshold_request_id;
    char topic[64];
    snprintf(topic, sizeof(topic), "v1/devices/me/attributes/request/%lu", requestId);
    if (!mqttClient.publish(topic, "{\"sharedKeys\":\"hr_min,hr_max,spo2_min\"}")) {
        Serial.println("[CoreIoT] Could not request shared thresholds; will retry");
        return;
    }

    snprintf(pending_threshold_response, sizeof(pending_threshold_response),
             "v1/devices/me/attributes/response/%lu", requestId);
}

static void handleThresholdResponse(const JsonDocument& doc) {
    const JsonVariantConst shared = doc["shared"];
    if (!doc.is<JsonObjectConst>() || !doc["error"].isNull() ||
        (!shared.isNull() && !shared.is<JsonObjectConst>())) {
        Serial.println("[CoreIoT] Invalid shared thresholds response; will retry");
        return;
    }

    applySharedAttributes(shared.as<JsonObjectConst>());
    pending_threshold_response[0] = '\0';
    thresholds_synced = true;
    Serial.println(shared.isNull() ? "[CoreIoT] No shared thresholds configured; keeping local values" :
                                    "[CoreIoT] Shared thresholds synchronized");
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
    const String topicStr = topic;
    JsonDocument doc;
    if (deserializeJson(doc, reinterpret_cast<const char*>(payload), length)) {
        Serial.println("[CoreIoT] Invalid MQTT JSON");
        return;
    }

    if (pending_threshold_response[0] != '\0' && topicStr == pending_threshold_response) {
        handleThresholdResponse(doc);
        return;
    }

    // 1. Xử lý lệnh điều khiển RPC từ Dashboard (Chỉ giữ Buzzer và chỉnh ngưỡng)
    if (topicStr.startsWith(rpc_request_prefix)) {
        String method = doc["method"] | "";
        if (method == "setBuzzer") {
            const bool accepted = handleSetBuzzer(doc["params"]);
            if (!accepted) {
                Serial.println("[CoreIoT] setBuzzer rejected: params must be a boolean");
            }
            replySetBuzzer(topicStr.c_str() + sizeof(rpc_request_prefix) - 1, accepted);
        } else if (method == "setHrThreshold") {
            const JsonVariantConst params = doc["params"];
            if (params.is<float>()) {
                applyHrThresholds(glob_hr_min_threshold, params.as<float>());
            }
        }
        return;
    }

    // 2. Nhận ngưỡng và thông tin bản firmware được gán.
    if (topicStr == "v1/devices/me/attributes") {
        const JsonObjectConst attrs = doc.as<JsonObjectConst>();
        applySharedAttributes(attrs);
        // Khi vừa nhận thay đổi trực tiếp, xin lại snapshot thay vì áp dụng phản hồi cũ.
        if (pending_threshold_response[0] != '\0' &&
            (attrs["hr_min"].is<float>() || attrs["hr_max"].is<float>() || attrs["spo2_min"].is<float>())) {
            pending_threshold_response[0] = '\0';
        }
        if (doc["fw_url"].is<const char*>()) {
            String fw_url = doc["fw_url"].as<String>();
            Serial.println("[OTA] Starting update from: " + fw_url);
            WiFiClient otaClient;
            t_httpUpdate_return ret = httpUpdate.update(otaClient, fw_url);
            if (ret == HTTP_UPDATE_FAILED) {
                Serial.printf("[OTA] Failed (%d): %s\n", httpUpdate.getLastError(), httpUpdate.getLastErrorString().c_str());
            }
        }
    }
}

static void publishTelemetry() {
    if (!mqttClient.connected()) {
        return;
    }

    const Node1Snapshot snapshot = readNode1Snapshot();
    const bool node1Online = snapshot.last_seen_ms != 0 &&
                             millis() - snapshot.last_seen_ms < NODE1_TIMEOUT_MS;
    const bool sensorOk = node1Online && snapshot.sensor_valid;

    JsonDocument outDoc;
    outDoc["heart_rate"] = sensorOk ? snapshot.hr : 0.0f;
    outDoc["spo2"] = sensorOk ? snapshot.spo2 : 0.0f;
    outDoc["fall_detected"] = snapshot.is_fall ? 1 : 0;
    outDoc["total_falls"] = node2_fall_total;   // widget Total: +1 mỗi lần ngã (đổi tên key nếu widget dùng key khác)
    outDoc["is_fall"] = snapshot.is_fall;   // key cũ mà widget Is_Fall trên dashboard đang đọc (bool)
    outDoc["sensor_ok"] = sensorOk ? 1 : 0;
    outDoc["buzzer"] = isBuzzerOn();
    outDoc["node1_online"] = node1Online;

    char buffer[256];
    if (outDoc.overflowed() || serializeJson(outDoc, buffer, sizeof(buffer)) >= sizeof(buffer)) {
        Serial.println("[CoreIoT] Telemetry serialization failed");
        return;
    }

    if (!mqttClient.publish("v1/devices/me/telemetry", buffer)) {
        Serial.println("[CoreIoT] Telemetry publish failed");
    }
}

static bool connectCoreIoT() {
    if (!mqttClient.connect("Node2_Gateway", ACCESS_TOKEN, NULL)) {
        Serial.printf("[CoreIoT] MQTT connect failed (%d)\n", mqttClient.state());
        return false;
    }
    if (!mqttClient.subscribe("v1/devices/me/rpc/request/+") ||
        !mqttClient.subscribe("v1/devices/me/attributes") ||
        !mqttClient.subscribe("v1/devices/me/attributes/response/+")) {
        Serial.println("[CoreIoT] MQTT subscribe failed; reconnecting");
        mqttClient.disconnect();
        return false;
    }

    Serial.println("[CoreIoT] Connected!");
    thresholds_synced = false;
    requestSharedThresholds(millis());
    return true;
}

void task_cloud_coreiot(void *pvParameters) {
    xSemaphoreTake(xBinarySemaphoreInternet, portMAX_DELAY);

    mqttClient.setServer(COREIOT_SERVER, 1883);
    mqttClient.setCallback(mqttCallback);
    mqttClient.setSocketTimeout(3);

    bool connect_immediately = true;
    unsigned long last_connect_attempt = 0;
    unsigned long last_telemetry = 0;

    while (1) {
        const unsigned long now = millis();
        if (!isWifiConnected.load() || WiFi.status() != WL_CONNECTED) {
            if (mqttClient.connected()) {
                mqttClient.disconnect();
            }
            connect_immediately = true;
        } else if (!mqttClient.connected()) {
            if (connect_immediately || now - last_connect_attempt >= mqtt_retry_ms) {
                connect_immediately = false;
                last_connect_attempt = now;
                if (connectCoreIoT()) {
                    publishTelemetry();
                    last_telemetry = millis();
                }
            }
        } else if (mqttClient.loop()) {
            const unsigned long tick = millis();
            if (!thresholds_synced && tick - threshold_request_ms >= threshold_retry_ms) {
                requestSharedThresholds(tick);
            }
            static bool last_fall_sent = false;
            const bool fall_now = readNode1Snapshot().is_fall;
            if (fall_now != last_fall_sent || tick - last_telemetry >= telemetry_period_ms) {
                last_fall_sent = fall_now;
                last_telemetry = tick;
                publishTelemetry();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
