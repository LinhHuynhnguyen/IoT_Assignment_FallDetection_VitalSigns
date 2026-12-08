#include "fall_detection.h"
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <math.h>
#include <Adafruit_NeoPixel.h>
#include "tinyml.h"

Adafruit_MPU6050 mpu;

// Nút BOOT (GPIO 0) làm nút hủy báo động giả
#ifndef CANCEL_BUTTON_PIN
#define CANCEL_BUTTON_PIN 0
#endif

// Các pha của thuật toán phát hiện ngã
enum FallStage { STAGE_IDLE = 0, STAGE_FREEFALL, STAGE_IMPACT, STAGE_TILT };

static void publishFall(uint8_t fall) {
    if (xSemaphoreTake(xDataMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        glob_data.fall = fall;
        xSemaphoreGive(xDataMutex);
    }
    // Đánh thức task ESP-NOW để gửi ngay, không chờ hết chu kỳ
    if (xEspNowTaskHandle) xTaskNotifyGive(xEspNowTaskHandle);
}

// ---- LED báo ngã (NeoPixel hoặc LED thường, chọn bằng LED_IS_NEOPIXEL) ----
#if LED_IS_NEOPIXEL
static Adafruit_NeoPixel led_strip(1, LED_FALL_PIN, NEO_GRB + NEO_KHZ800);
#endif

static void initFallLed() {
#if LED_IS_NEOPIXEL
    led_strip.begin();
    led_strip.setBrightness(50);
#else
    pinMode(LED_FALL_PIN, OUTPUT);
#endif
}

// Chỉ cập nhật khi trạng thái đổi (tránh gọi show() mỗi 20 ms)
static void setFallLed(bool on) {
    static int last = -1;
    if (last == (int)on) return;
    last = on;
#if LED_IS_NEOPIXEL
    led_strip.setPixelColor(0, on ? led_strip.Color(255, 0, 0) : 0);
    led_strip.show();
#else
    digitalWrite(LED_FALL_PIN, (on != (bool)LED_ACTIVE_LOW) ? HIGH : LOW);
#endif
}

void task_fall_detection(void *pvParameters) {
    initFallLed();
    pinMode(CANCEL_BUTTON_PIN, INPUT_PULLUP);
    setFallLed(false);

    Serial.println("[MPU6050] Initializing...");
    bool ok = false;
    for (int attempt = 1; attempt <= SENSOR_INIT_RETRIES && !ok; attempt++) {
        if (xSemaphoreTake(xI2CMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
            ok = mpu.begin();
            if (ok) {
                mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
                mpu.setGyroRange(MPU6050_RANGE_500_DEG);
                mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
            }
            xSemaphoreGive(xI2CMutex);
        }
        if (!ok) {
            Serial.printf("[MPU6050] Khong tim thay, thu lai %d/%d\n", attempt, SENSOR_INIT_RETRIES);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    if (!ok) {
        Serial.println("[MPU6050] Failed to find MPU6050 chip! Task stopped.");
        vTaskDelete(NULL);
    }
    Serial.println("[MPU6050] Found!");
    vTaskDelay(pdMS_TO_TICKS(100));

    FallStage stage = STAGE_IDLE;
    unsigned long stageStart = 0;
    bool pending_fall = false;        // đang trong thời gian ân hạn chờ bấm nút hủy
    unsigned long pending_start = 0;
    bool confirmed_fall = false;
    unsigned long lastPrintMs = 0;
#if SERIAL_OUTPUT_MODE == 2
    const char* cur_label = nullptr;
#endif
#if FALL_MODE != 0
    bool ml_prev = false;             // trạng thái báo ngã của TinyML ở vòng trước
#endif

    // Lấy mẫu đều 50 Hz (20 ms)
    TickType_t xLastWake = xTaskGetTickCount();

    while (1) {
        sensors_event_t a, g, temp;
        bool got = false;
        if (xSemaphoreTake(xI2CMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            got = mpu.getEvent(&a, &g, &temp);
            xSemaphoreGive(xI2CMutex);
        }
        if (!got) {
            vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(MPU_SAMPLE_PERIOD_MS));
            continue;
        }

        unsigned long now = millis();

        // m/s^2 -> g
        float ax_g = a.acceleration.x / 9.80665f;
        float ay_g = a.acceleration.y / 9.80665f;
        float az_g = a.acceleration.z / 9.80665f;
        float svm = sqrtf(ax_g * ax_g + ay_g * ay_g + az_g * az_g);

        // rad/s -> deg/s
        float gx = g.gyro.x * 57.29578f;
        float gy = g.gyro.y * 57.29578f;
        float gz = g.gyro.z * 57.29578f;
        float gyro_mag = sqrtf(gx * gx + gy * gy + gz * gz);

#if FALL_MODE != 0
        tinyml_push_sample(ax_g, ay_g, az_g);   // đưa mẫu vào cửa sổ của TinyML
#endif

#if SERIAL_OUTPUT_MODE == 1
        // Dạng CSV để vẽ đồ thị SVM: ms,ax,ay,az,svm (đơn vị g)
        Serial.printf("%lu,%.3f,%.3f,%.3f,%.3f\n", now, ax_g, ay_g, az_g, svm);
#endif

#if SERIAL_OUTPUT_MODE == 2
        while(Serial.available()) {
            switch(Serial.read()) {
                case 'w': cur_label = "walk"; break;
                case 'i': cur_label = "idle"; break;
                case 't': cur_label = "transition"; break;
                case 'f': cur_label = "fall"; break;
                case 'x': cur_label = nullptr; break;
            }
        }
        if (cur_label) {
            Serial.printf("%lu,%.3f,%.3f,%.3f,%s\n", now, ax_g, ay_g, az_g, cur_label);
        }
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(MPU_SAMPLE_PERIOD_MS));
        continue; // bỏ qua thuật toán ngã khi đang thu dữ liệu
#endif

#if FALL_MODE != 1
        // --- THUẬT TOÁN 3 PHA: rơi tự do -> va đập -> đổi tư thế -> bất động ---
        if (!pending_fall && !confirmed_fall) {
            switch (stage) {
            case STAGE_IDLE:
                if (svm <= FREEFALL_G_THRESH) {
                    stage = STAGE_FREEFALL;
                    stageStart = now;
                    Serial.println("[FALL] Trigger 1: roi tu do");
                }
                break;
            case STAGE_FREEFALL:
                if (svm >= IMPACT_G_THRESH) {
                    stage = STAGE_IMPACT;
                    stageStart = now;
                    Serial.printf("[FALL] Trigger 2: va dap %.2f g\n", svm);
                } else if (svm <= FREEFALL_G_THRESH) {
                    stageStart = now; // còn đang rơi tự do -> gia hạn cửa sổ
                } else if (now - stageStart >= PHASE_WINDOW_MS) {
                    stage = STAGE_IDLE;
                }
                break;
            case STAGE_IMPACT:
                if (gyro_mag >= GYRO_CHANGE_THRESH) {
                    stage = STAGE_TILT;
                    stageStart = now;
                    Serial.println("[FALL] Trigger 3: doi tu the, kiem tra bat dong...");
                } else if (now - stageStart >= PHASE_WINDOW_MS) {
                    stage = STAGE_IDLE;
                }
                break;
            case STAGE_TILT:
                if (now - stageStart >= STILL_CHECK_MS) {
                    if (gyro_mag <= STILL_GYRO_THRESH) {
                        pending_fall = true;
                        pending_start = now;
                        publishFall(1); // báo Node 2 ngay, không chờ hết thời gian ân hạn
                        Serial.println("[FALL] NGHI NGO TE NGA! Bam nut BOOT trong 5s de huy neu bao gia");
#if FALL_MODE == 2
                        Serial.printf("[CMP] Nguong bao nga | TinyML: %s\n",
                                      tinyml_fall_detected() ? "cung bao nga" : "chua bao");
#endif
                    } else {
                        Serial.println("[FALL] Nguoi dung tu dung day -> huy canh bao");
                    }
                    stage = STAGE_IDLE;
                }
                break;
            }
        }
#endif  // FALL_MODE != 1

#if FALL_MODE != 0
        // --- TINYML: phát hiện thời điểm model chuyển sang báo ngã ---
        bool ml_now = tinyml_fall_detected();
        if (ml_now && !ml_prev) {
#if FALL_MODE == 1
            // Chỉ dùng TinyML: coi như nghi ngờ ngã, vẫn có thời gian ân hạn + nút hủy
            if (!pending_fall && !confirmed_fall) {
                pending_fall = true;
                pending_start = now;
                publishFall(1); // báo Node 2 ngay
                Serial.println("[FALL] TinyML NGHI NGO TE NGA! Bam nut BOOT trong 5s de huy neu bao gia");
            }
#else
            // Chạy cả hai: chỉ in log để so sánh, ngưỡng vẫn là bên quyết định
            Serial.printf("[CMP] TinyML bao nga | nguong: %s\n",
                          (pending_fall || confirmed_fall) ? "da bao" : "chua bao");
#endif
        }
        ml_prev = ml_now;
#endif

        // --- THỜI GIAN ÂN HẠN & NÚT HỦY ---
        if (pending_fall) {
            setFallLed((now / 200) % 2);

            if (digitalRead(CANCEL_BUTTON_PIN) == LOW) {
                pending_fall = false;
                setFallLed(false);
                publishFall(0); // hủy -> báo Node 2 về bình thường
                Serial.println("[FALL] DA HUY BAO DONG GIA BANG NUT NHAN");
                vTaskDelay(pdMS_TO_TICKS(300)); // chống dội phím
                xLastWake = xTaskGetTickCount();
            } else if (now - pending_start >= GRACE_PERIOD_MS) {
                pending_fall = false;
                confirmed_fall = true;
                setFallLed(true);
                Serial.println("[FALL] XAC NHAN TE NGA KHAN CAP! Gui ESP-NOW ngay");
                publishFall(1); // gửi ngay lập tức
            }
        }

        // Bấm BOOT để reset trạng thái sau khi đã xử lý sự cố
        if (confirmed_fall && digitalRead(CANCEL_BUTTON_PIN) == LOW) {
            confirmed_fall = false;
            setFallLed(false);
            Serial.println("[FALL] Da xac nhan an toan, reset trang thai");
            publishFall(0);
            vTaskDelay(pdMS_TO_TICKS(300));
            xLastWake = xTaskGetTickCount();
        }

#if SERIAL_OUTPUT_MODE == 0
        if (now - lastPrintMs >= 500) {
            lastPrintMs = now;
            Serial.printf("[MPU6050] SVM:%.2fg | Gyro:%.1f deg/s | State: %s\n",
                          svm, gyro_mag,
                          confirmed_fall ? "FALL_CONFIRMED" : (pending_fall ? "PENDING" : "NORMAL"));
        }
#endif

        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(MPU_SAMPLE_PERIOD_MS));
    }
}
