#include "sensor_vitals.h"
#include <Wire.h>
#include <math.h>
#include "MAX30105.h"
#include "heartRate.h"

MAX30105 particleSensor;

// ---- Nhịp tim: trung vị của RATE_SIZE nhịp gần nhất, lọc nhiễu ----
static const byte RATE_SIZE = 5;       // cửa sổ trung vị
static const byte MIN_BEATS_VALID = 3; // đủ số nhịp này thì HR hợp lệ
static const float BPM_MIN = 40.0f, BPM_MAX = 180.0f;
static const float OUTLIER_FRAC = 0.30f; // lệch >30% so với trung vị = nhiễu
static const byte MAX_REJECT_RUN = 3;    // bị loại liên tiếp ngần này lần thì nhận lại
static byte rejectRun = 0;
static float rates[RATE_SIZE];
static byte rateSpot = 0;
static byte beatCount = 0;        // số nhịp hợp lệ từ lúc đặt tay
static unsigned long lastBeat = 0; // 0 = chưa có nhịp
static float beatAvg = 0;

// ---- SpO2: tỉ số AC/DC của Red và IR, SpO2 ~ 110 - 25*R (ước lượng, chưa hiệu chuẩn) ----
static const int SPO2_WIN = 100;   // ~1 s ở 100 Hz
static float redBuf[SPO2_WIN];
static float irBuf[SPO2_WIN];
static int winPos = 0;
static int winFill = 0;
static int sinceCalc = 0;
static float spo2Avg = 0;          // đã làm mượt
static byte spo2Count = 0;

static void resetState() {
    rateSpot = 0; beatCount = 0; lastBeat = 0; beatAvg = 0; rejectRun = 0;
    winPos = 0; winFill = 0; sinceCalc = 0; spo2Avg = 0; spo2Count = 0;
}

static void pushSample(float red, float ir) {
    redBuf[winPos] = red;
    irBuf[winPos] = ir;
    winPos = (winPos + 1) % SPO2_WIN;
    if (winFill < SPO2_WIN) winFill++;
    sinceCalc++;
}

// Tính SpO2 mỗi 25 mẫu khi cửa sổ đầy
static void updateSpo2() {
    if (winFill < SPO2_WIN || sinceCalc < 25) return;
    sinceCalc = 0;

    float dcR = 0, dcI = 0;
    for (int i = 0; i < SPO2_WIN; i++) { dcR += redBuf[i]; dcI += irBuf[i]; }
    dcR /= SPO2_WIN; dcI /= SPO2_WIN;
    if (dcR < 1 || dcI < 1) return;

    float acR = 0, acI = 0;
    for (int i = 0; i < SPO2_WIN; i++) {
        float dr = redBuf[i] - dcR, di = irBuf[i] - dcI;
        acR += dr * dr; acI += di * di;
    }
    acR = sqrtf(acR / SPO2_WIN);
    acI = sqrtf(acI / SPO2_WIN);
    if (acI < 1) return;

    float R = (acR / dcR) / (acI / dcI);
    float s = constrain(110.0f - 25.0f * R, 70.0f, 100.0f);
    spo2Avg = (spo2Count == 0) ? s : (0.8f * spo2Avg + 0.2f * s); // lọc mượt
    if (spo2Count < 255) spo2Count++;
}

// Trung vị n phần tử đầu mảng a
static float medianOf(const float *a, byte n) {
    float t[RATE_SIZE];
    for (byte i = 0; i < n; i++) t[i] = a[i];
    for (byte i = 1; i < n; i++) {
        float v = t[i]; int j = i - 1;
        while (j >= 0 && t[j] > v) { t[j + 1] = t[j]; j--; }
        t[j + 1] = v;
    }
    return (n % 2) ? t[n / 2] : 0.5f * (t[n / 2 - 1] + t[n / 2]);
}

void task_read_vitals(void *pvParameters) {
    Serial.println("[MAX30102] Initializing...");

    bool ok = false;
    for (int attempt = 1; attempt <= SENSOR_INIT_RETRIES && !ok; attempt++) {
        if (xSemaphoreTake(xI2CMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
            ok = particleSensor.begin(Wire, I2C_SPEED_FAST);
            if (ok) {
                // LED 0x1F, trung bình 4 mẫu, Red+IR, ~100 Hz
                particleSensor.setup(0x1F, 4, 2, 400, 411, 4096);
                // Red và IR cùng độ sáng
                particleSensor.setPulseAmplitudeRed(0x1F);
                particleSensor.setPulseAmplitudeIR(0x1F);
                particleSensor.setPulseAmplitudeGreen(0);
            }
            xSemaphoreGive(xI2CMutex);
        }
        if (!ok) {
            Serial.printf("[MAX30102] Khong tim thay, thu lai %d/%d\n", attempt, SENSOR_INIT_RETRIES);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    if (!ok) {
        Serial.println("[MAX30102] Was not found. Please check wiring/power.");
        vTaskDelete(NULL);
    }
    Serial.println("[MAX30102] Place your index finger on the sensor with steady pressure.");

    unsigned long lastPrintMs = 0;
    const int MAXB = 32;
    uint32_t redS[MAXB], irS[MAXB];
    long lastIr = 0;

    while (1) {
        // Đọc mẫu mới trong FIFO
        int n = 0;
        if (xSemaphoreTake(xI2CMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            particleSensor.check();
            while (particleSensor.available() && n < MAXB) {
                redS[n] = particleSensor.getFIFORed();
                irS[n]  = particleSensor.getFIFOIR();
                particleSensor.nextSample();
                n++;
            }
            xSemaphoreGive(xI2CMutex);
        }

        for (int i = 0; i < n; i++) {
            long ir = (long)irS[i];
            lastIr = ir;

            if (ir < FINGER_IR_THRESHOLD) {
                if (beatCount > 0 || winFill > 0) resetState(); // rút tay -> reset
                continue;
            }

            pushSample((float)redS[i], (float)ir);
            updateSpo2();

            if (checkForBeat(ir)) {
                unsigned long now = millis();
                if (lastBeat != 0) {
                    float bpm = 60.0f / ((now - lastBeat) / 1000.0f);
                    bool accept = (bpm >= BPM_MIN && bpm <= BPM_MAX);
                    // Loại nhịp lệch xa (đếm đôi / bỏ sót)
                    if (accept && beatCount >= 3 && beatAvg > 0 &&
                        fabsf(bpm - beatAvg) > OUTLIER_FRAC * beatAvg) {
                        if (++rejectRun >= MAX_REJECT_RUN) {
                            // Lệch liên tục: nhịp đổi thật -> bắt đầu lại
                            rateSpot = 0; beatCount = 0; rejectRun = 0;
                        } else {
                            accept = false;
                        }
                    } else if (accept) {
                        rejectRun = 0;
                    }
                    if (accept) {
                        rates[rateSpot++] = bpm;
                        rateSpot %= RATE_SIZE;
                        if (beatCount < RATE_SIZE) beatCount++;
                        beatAvg = medianOf(rates, beatCount);
                    }
                }
                lastBeat = now;
            }
        }

        // valid = có tay + đủ nhịp + còn nhịp mới + có SpO2
        bool finger = (lastIr >= FINGER_IR_THRESHOLD);
        bool valid = finger
                  && beatCount >= MIN_BEATS_VALID
                  && (millis() - lastBeat) < HR_TIMEOUT_MS
                  && spo2Count > 0;

        if (xSemaphoreTake(xDataMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            glob_data.valid = valid ? 1 : 0;
            glob_data.hr    = valid ? (uint8_t)constrain((int)(beatAvg + 0.5f), 0, 255) : 0;
            glob_data.spo2  = valid ? (uint8_t)constrain((int)(spo2Avg + 0.5f), 0, 100) : 0;
            xSemaphoreGive(xDataMutex);
        }

#if SERIAL_OUTPUT_MODE == 0
        if (millis() - lastPrintMs >= 500) {
            lastPrintMs = millis();
            Serial.printf("[MAX30102] IR=%ld HR=%.0f SpO2=%.1f beats=%u valid=%d%s\n",
                          lastIr, beatAvg, spo2Avg, beatCount, valid ? 1 : 0,
                          finger ? "" : " (no finger)");
        }
#endif

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
