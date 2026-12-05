#include "local_alert.h"

#include <Wire.h>
#include <Adafruit_SSD1306.h>

static Adafruit_SSD1306 display(128, 64, &Wire, -1);

#ifdef NODE2_PASSIVE_BUZZER
static constexpr uint8_t buzzer_pwm_channel = 0;
static constexpr uint8_t buzzer_pwm_bits = 10;
static constexpr unsigned buzzer_frequency_hz = 2000;
#endif

static constexpr unsigned long alert_hold_ms = 3000;
static bool manual_buzzer_on = false;
static bool buzzer_muted = false;
static bool buzzer_on = false;
static bool alert_in_progress = false;

struct ThresholdTimer {
    bool tracking = false;
    float limit = 0.0f;
    unsigned long started_ms = 0;
    unsigned long previous_sample_ms = 0;

    bool update(bool exceeded, float current_limit, unsigned long now_ms, unsigned long sample_ms) {
        if (!exceeded) {
            tracking = false;
            return false;
        }

        if (!tracking || current_limit != limit ||
            sample_ms - previous_sample_ms >= NODE1_TIMEOUT_MS) {
            tracking = true;
            limit = current_limit;
            started_ms = now_ms;
        }
        previous_sample_ms = sample_ms;

        // Chỉ xác nhận khi mẫu mới nhất nằm sau mốc bắt đầu ít nhất N giây.
        const unsigned long elapsed = now_ms - started_ms;
        const unsigned long sample_age = now_ms - sample_ms;
        return elapsed >= alert_hold_ms && sample_age <= elapsed - alert_hold_ms;
    }
};

// Hàm này được gọi khi đã giữ glob_alert_mux.
static void setManualBuzzerLocked(bool enabled) {
    manual_buzzer_on = enabled;
    buzzer_muted = !enabled && alert_in_progress;
    buzzer_on = enabled;
}

void setManualBuzzer(bool enabled) {
    portENTER_CRITICAL(&glob_alert_mux);
    setManualBuzzerLocked(enabled);
    portEXIT_CRITICAL(&glob_alert_mux);
}

void toggleManualBuzzer() {
    portENTER_CRITICAL(&glob_alert_mux);
    setManualBuzzerLocked(!buzzer_on);
    portEXIT_CRITICAL(&glob_alert_mux);
}

bool isBuzzerOn() {
    portENTER_CRITICAL(&glob_alert_mux);
    const bool enabled = buzzer_on;
    portEXIT_CRITICAL(&glob_alert_mux);
    return enabled;
}

static bool updateLocalAlert() {
    static ThresholdTimer high_hr_timer;
    static ThresholdTimer low_hr_timer;
    static ThresholdTimer low_spo2_timer;

    portENTER_CRITICAL(&glob_alert_mux);
    const unsigned long last_seen = glob_last_seen_ms;
    const unsigned long now = millis();
    const bool fresh = last_seen != 0 && now - last_seen < NODE1_TIMEOUT_MS;
    const bool vitals_valid = fresh && glob_sensor_valid;
    const bool fall = fresh && glob_is_fall;
    const bool high_hr = vitals_valid && glob_hr > glob_hr_max_threshold;
    const bool low_hr = vitals_valid && glob_hr_min_threshold > 0.0f &&
                        glob_hr < glob_hr_min_threshold;
    const bool low_spo2 = vitals_valid && glob_spo2 < glob_spo2_min_threshold;

    const bool high_hr_held = high_hr_timer.update(high_hr, glob_hr_max_threshold, now, last_seen);
    const bool low_hr_held = low_hr_timer.update(low_hr, glob_hr_min_threshold, now, last_seen);
    const bool low_spo2_held = low_spo2_timer.update(low_spo2, glob_spo2_min_threshold, now, last_seen);
    const bool auto_alert = fall || high_hr_held || low_hr_held || low_spo2_held;

    alert_in_progress = fall || high_hr || low_hr || low_spo2;
    if (!alert_in_progress) {
        buzzer_muted = false;
    }
    const bool enabled = manual_buzzer_on || (auto_alert && !buzzer_muted);
    buzzer_on = enabled;
    portEXIT_CRITICAL(&glob_alert_mux);
    return enabled;
}

static bool showOledReady() {
    constexpr uint8_t address = 0x3C;

    Wire.begin(11, 12);
    Wire.beginTransmission(address);
    if (Wire.endTransmission() != 0 ||
        !display.begin(SSD1306_SWITCHCAPVCC, address, false, false)) {
        Serial.println("[OLED] Init failed");
        return false;
    }

    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.println("NODE 2 READY");
    display.display();

    return true;
}

static void updateOled() {
    display.clearDisplay();
    display.setCursor(0, 0);

    const Node1Snapshot snapshot = readNode1Snapshot();
    if (snapshot.last_seen_ms == 0) {
        display.println("Wait Node 1");
    } else if (millis() - snapshot.last_seen_ms >= NODE1_TIMEOUT_MS) {
        display.println("Node 1 Offline");
    } else {
        if (snapshot.sensor_valid) {
            display.printf("HR: %.1f bpm\n", snapshot.hr);
            display.printf("SpO2: %.1f%%\n", snapshot.spo2);
        } else {
            display.println("HR: -- bpm");
            display.println("SpO2: --%");
        }
        display.println(snapshot.is_fall ? "FALL!" : "Normal");
    }

    display.display();
}

void task_local_alert(void *pvParameters) {
#ifdef NODE2_PASSIVE_BUZZER
    ledcSetup(buzzer_pwm_channel, buzzer_frequency_hz, buzzer_pwm_bits);
    ledcWrite(buzzer_pwm_channel, 0);
    ledcAttachPin(BUZZER_PIN, buzzer_pwm_channel);
#else
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
#endif

    bool oled_ready = showOledReady();

    while (1) {
        const bool enabled = updateLocalAlert();

        // Xuất tín hiệu ra chân còi thực tế
#ifdef NODE2_PASSIVE_BUZZER
        constexpr uint32_t buzzer_half_duty = 1U << (buzzer_pwm_bits - 1);
        ledcWrite(buzzer_pwm_channel, enabled ? buzzer_half_duty : 0);
#else
        digitalWrite(BUZZER_PIN, enabled ? HIGH : LOW);
#endif

        if (oled_ready) {
            updateOled();
        }

        vTaskDelay(pdMS_TO_TICKS(200));

    }
}
