// include/global.h
#ifndef __GLOBAL_H__
#define __GLOBAL_H__

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "config.h"

// Gói ESP-NOW gửi Node 2 (9 byte, activity ở cuối)
typedef struct __attribute__((packed)) {
    uint8_t  hr;     // nhịp tim, bpm
    uint8_t  spo2;   // SpO2, %
    uint8_t  fall;   // 1 = ngã
    uint8_t  valid;  // 1 = HR/SpO2 hợp lệ (có ngón tay)
    uint32_t seq;    // tăng dần mỗi gói để Node 2 phát hiện mất gói
    uint8_t  activity; // nhãn TinyML (ACT_*)
} SensorPacket;
static_assert(sizeof(SensorPacket) == 9, "SensorPacket phai dung 9 byte");

// Mã hoạt động (cố định theo tên nhãn)
#define ACT_WALK       0
#define ACT_IDLE       1
#define ACT_TRANSITION 2
#define ACT_FALL       3
#define ACT_UNKNOWN    255

// Dữ liệu dùng chung giữa các task
extern SensorPacket glob_data;
extern SemaphoreHandle_t xDataMutex;  // bảo vệ glob_data
extern SemaphoreHandle_t xI2CMutex;   // bảo vệ bus I2C
extern TaskHandle_t xEspNowTaskHandle; // đánh thức task gửi
extern uint8_t node2_mac_addr[6];

#endif
