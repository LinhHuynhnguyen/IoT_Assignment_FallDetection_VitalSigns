#include "global.h"
#include "sensor_vitals.h"
#include "fall_detection.h"
#include "espnow_sender.h"
#include "tinyml.h"
#include "Wire.h"

void setup() {
    Serial.begin(115200);
    xDataMutex = xSemaphoreCreateMutex(); // Tạo Mutex trước khi tạo Task
    xI2CMutex  = xSemaphoreCreateMutex();
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

#if !USE_FAKE_DATA
#if SERIAL_OUTPUT_MODE != 2
    xTaskCreate(task_read_vitals,    "Vitals", 4096, NULL, 2, NULL);
#endif
    xTaskCreate(task_fall_detection, "Fall",   8192, NULL, 3, NULL); // mẫu 50 Hz nên ưu tiên cao hơn
#if FALL_MODE != 0 && SERIAL_OUTPUT_MODE != 2
    xTaskCreate(task_tinyml,         "TinyML", 8192, NULL, 2, NULL);
#endif
#endif
#if SERIAL_OUTPUT_MODE != 2
    xTaskCreate(task_espnow_send,    "ESPNow", 4096, NULL, 2, &xEspNowTaskHandle);
#endif
}

void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
