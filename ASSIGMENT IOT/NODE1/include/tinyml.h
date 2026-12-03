#ifndef __TINYML_H__
#define __TINYML_H__
#include "global.h"

// Gọi mỗi mẫu 50 Hz từ task phát hiện ngã (đơn vị g)
void tinyml_push_sample(float ax_g, float ay_g, float az_g);

// Task suy luận: mỗi INFER_PERIOD_MS đưa cửa sổ gần nhất vào model
void task_tinyml(void *pvParameters);

// true nếu model đang báo ngã (đã qua ngưỡng xác suất và đủ số lần liên tiếp)
bool tinyml_fall_detected();

#endif