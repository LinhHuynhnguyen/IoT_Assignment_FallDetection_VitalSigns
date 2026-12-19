#ifndef __FALL_DETECTION_H__
#define __FALL_DETECTION_H__

#include "global.h"

#ifdef BOARD_C3_SUPERMINI
// LED rời: GPIO2 -> 220 ohm -> anode, cathode -> GND
#define LED_FALL_PIN 2
#define LED_IS_NEOPIXEL 0     // LED thường
#define LED_ACTIVE_LOW 0      // sáng khi chân = HIGH
// LED sẵn trên board: LED_FALL_PIN 8, LED_ACTIVE_LOW 1
#define CANCEL_BUTTON_PIN 9   // nút BOOT (hủy báo ngã)
#else
#define LED_FALL_PIN 2      // LED ngoài trên GPIO 2
#define LED_IS_NEOPIXEL 0   // 1 = NeoPixel, 0 = LED thường
#define LED_ACTIVE_LOW 0
#endif

void task_fall_detection(void *pvParameters);

#endif
