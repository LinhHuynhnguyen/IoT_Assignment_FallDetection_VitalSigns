// include/local_alert.h
#ifndef __LOCAL_ALERT_H__
#define __LOCAL_ALERT_H__
#include "global.h"

#define BUZZER_PIN 6   // D3 tren YoloUNO = GPIO 6
void setManualBuzzer(bool enabled);
void toggleManualBuzzer();
bool isBuzzerOn();
void task_local_alert(void *pvParameters);
#endif
