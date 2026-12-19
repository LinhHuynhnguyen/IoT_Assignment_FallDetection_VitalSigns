#ifndef __TINYML_H__
#define __TINYML_H__
#include "global.h"

// Đẩy mẫu gia tốc (g) vào cửa sổ, gọi ở 50 Hz
void tinyml_push_sample(float ax_g, float ay_g, float az_g);

// Task suy luận, chạy mỗi INFER_PERIOD_MS
void task_tinyml(void *pvParameters);

// Mã hoạt động đã làm mượt (ACT_*)
uint8_t tinyml_activity();

// true nếu model báo ngã (đủ xác suất, đủ số lần liên tiếp)
bool tinyml_fall_detected();

#endif