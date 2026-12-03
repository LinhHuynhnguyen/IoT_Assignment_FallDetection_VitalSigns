#ifndef __FALL_DETECTION_H__
#define __FALL_DETECTION_H__

#include "global.h"

#ifdef BOARD_C3_SUPERMINI
// LED đơn rời: GPIO5 -> điện trở 220 ohm -> chân dài (anode); chân ngắn (cathode) -> GND
#define LED_FALL_PIN 5
#define LED_IS_NEOPIXEL 0     // LED thường
#define LED_ACTIVE_LOW 0      // sáng khi chân = HIGH
// Muốn dùng LED xanh có sẵn trên board thì đổi: LED_FALL_PIN 8 và LED_ACTIVE_LOW 1
#define CANCEL_BUTTON_PIN 9   // Nút BOOT của C3 Super Mini nối GPIO9
#else
#define LED_FALL_PIN 48     // LED trên board YoloUNO
#define LED_IS_NEOPIXEL 1   // 1 = NeoPixel RGB (dùng thư viện), 0 = LED thường (digitalWrite)
#define LED_ACTIVE_LOW 0
#endif

void task_fall_detection(void *pvParameters);

#endif
