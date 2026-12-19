// src/tinyml.cpp
#include "tinyml.h"
#include <string.h>
#include <math.h>

// Chưa có model_data.h thì build vẫn qua
#if __has_include("model_data.h")
#include "model_data.h"
#define HAVE_MODEL 1
#else
#define HAVE_MODEL 0
#endif

#if HAVE_MODEL

#include <TensorFlowLite_ESP32.h>
#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_error_reporter.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"

#define INFER_PERIOD_MS    250      // chu kỳ suy luận
#define FALL_PROB_THRESH   0.8f     // xác suất tối thiểu để tính là ngã
#define FALL_CONFIRM_COUNT 2        // số lần liên tiếp để xác nhận ngã
#define ARENA_SIZE         (60 * 1024)   // tăng nếu AllocateTensors() thiếu

alignas(16) static uint8_t tensor_arena[ARENA_SIZE];

// Bộ đệm vòng chứa các mẫu gần nhất (ax, ay, az)
static float ring[MODEL_WINDOW_SIZE][3];
static int head = 0;      // vị trí ghi tiếp theo
static int filled = 0;    // số mẫu đã có
static portMUX_TYPE ring_mux = portMUX_INITIALIZER_UNLOCKED;

static volatile bool fall_flag = false;

// Hoạt động gửi Node 2 (đã làm mượt)
#define ACT_CONFIRM_COUNT 2          // số lần liên tiếp để đổi nhãn
static volatile uint8_t activity_code = ACT_UNKNOWN;

// Tên nhãn -> mã cố định
static uint8_t activityFromLabel(const char *label) {
    if (strcmp(label, "walk") == 0) return ACT_WALK;
    if (strcmp(label, "idle") == 0) return ACT_IDLE;
    if (strcmp(label, "transition") == 0) return ACT_TRANSITION;
    if (strcmp(label, "fall") == 0) return ACT_FALL;
    return ACT_UNKNOWN;
}

void tinyml_push_sample(float ax_g, float ay_g, float az_g) {
    portENTER_CRITICAL(&ring_mux);
    ring[head][0] = ax_g;
    ring[head][1] = ay_g;
    ring[head][2] = az_g;
    head = (head + 1) % MODEL_WINDOW_SIZE;
    if (filled < MODEL_WINDOW_SIZE) filled++;
    portEXIT_CRITICAL(&ring_mux);
}

bool tinyml_fall_detected() { return fall_flag; }
uint8_t tinyml_activity() { return activity_code; }

void task_tinyml(void *pvParameters) {
    // 1. Nạp model
    static tflite::MicroErrorReporter error_reporter;
    const tflite::Model *model = tflite::GetModel(model_data);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        Serial.printf("[TINYML] Sai schema: model %d, thu vien %d\n",
                      model->version(), TFLITE_SCHEMA_VERSION);
        vTaskDelete(NULL);
    }

    // 2. Tạo interpreter
    static tflite::AllOpsResolver resolver;
    static tflite::MicroInterpreter interpreter(model, resolver, tensor_arena,
                                                ARENA_SIZE, &error_reporter);
    if (interpreter.AllocateTensors() != kTfLiteOk) {
        Serial.println("[TINYML] AllocateTensors() that bai (tang ARENA_SIZE?)");
        vTaskDelete(NULL);
    }

    TfLiteTensor *input = interpreter.input(0);
    TfLiteTensor *output = interpreter.output(0);
    if (input->type != kTfLiteInt8 ||
        input->bytes != (size_t)(MODEL_WINDOW_SIZE * MODEL_NUM_CHANNELS)) {
        Serial.printf("[TINYML] Input khong khop: type=%d bytes=%u\n",
                      input->type, (unsigned)input->bytes);
        vTaskDelete(NULL);
    }

    // Chỉ số nhãn fall theo tên
    int fall_idx = -1;
    for (int i = 0; i < MODEL_NUM_LABELS; i++) {
        if (strcmp(MODEL_LABELS[i], "fall") == 0) fall_idx = i;
    }
    if (fall_idx < 0) {
        Serial.println("[TINYML] Model khong co nhan 'fall'");
        vTaskDelete(NULL);
    }
    Serial.println("[TINYML] San sang");

    int hits = 0;   // số lần liên tiếp báo ngã
    int cand_label = -1;   // nhãn ứng viên để làm mượt
    int cand_count = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(INFER_PERIOD_MS));

        // 3. Sao chép cửa sổ (cũ nhất trước)
        static float win[MODEL_WINDOW_SIZE][3];
        bool ready;
        portENTER_CRITICAL(&ring_mux);
        ready = (filled >= MODEL_WINDOW_SIZE);
        if (ready) {
            for (int i = 0; i < MODEL_WINDOW_SIZE; i++) {
                memcpy(win[i], ring[(head + i) % MODEL_WINDOW_SIZE], sizeof(win[i]));
            }
        }
        portEXIT_CRITICAL(&ring_mux);
        if (!ready) continue;   // chưa đủ cửa sổ

        // 4. 4 kênh như ml/preprocess.py: ax, ay, az trừ trung bình + SVM, chia NORM_SCALE, lượng tử int8
        float mean[3] = {0, 0, 0};
        for (int i = 0; i < MODEL_WINDOW_SIZE; i++) {
            for (int k = 0; k < 3; k++) mean[k] += win[i][k];
        }
        for (int k = 0; k < 3; k++) mean[k] /= MODEL_WINDOW_SIZE;

        int8_t *in = input->data.int8;
        for (int i = 0; i < MODEL_WINDOW_SIZE; i++) {
            float ch[MODEL_NUM_CHANNELS];
            ch[0] = win[i][0] - mean[0];
            ch[1] = win[i][1] - mean[1];
            ch[2] = win[i][2] - mean[2];
            ch[3] = sqrtf(win[i][0] * win[i][0] + win[i][1] * win[i][1] + win[i][2] * win[i][2]);
            for (int k = 0; k < MODEL_NUM_CHANNELS; k++) {
                float x = ch[k] / MODEL_NORM_SCALE;
                int q = (int)roundf(x / MODEL_INPUT_SCALE) + MODEL_INPUT_ZP;
                if (q < -128) q = -128;
                if (q > 127) q = 127;
                in[i * MODEL_NUM_CHANNELS + k] = (int8_t)q;
            }
        }

        // 5. Suy luận
        if (interpreter.Invoke() != kTfLiteOk) {
            Serial.println("[TINYML] Invoke() that bai");
            continue;
        }

        // 6. Nhãn có điểm cao nhất
        int best = 0;
        for (int i = 1; i < MODEL_NUM_LABELS; i++) {
            if (output->data.int8[i] > output->data.int8[best]) best = i;
        }
        float prob = (output->data.int8[best] - MODEL_OUTPUT_ZP) * MODEL_OUTPUT_SCALE;

        // 7. Ngã: nhãn fall, đủ xác suất, đủ lần liên tiếp
        if (best == fall_idx && prob >= FALL_PROB_THRESH) hits++;
        else hits = 0;
        fall_flag = (hits >= FALL_CONFIRM_COUNT);

        // Làm mượt nhãn hoạt động
        if (best == cand_label) cand_count++;
        else { cand_label = best; cand_count = 1; }
        if (cand_count >= ACT_CONFIRM_COUNT) {
            const uint8_t next_code = activityFromLabel(MODEL_LABELS[best]);
            if (next_code != activity_code) {
                activity_code = next_code;
                // Nhãn đổi: gửi ESP-NOW ngay
                if (xEspNowTaskHandle) xTaskNotifyGive(xEspNowTaskHandle);
            }
        }

#if SERIAL_OUTPUT_MODE == 0
        Serial.printf("[TINYML] %s p=%.2f hits=%d%s\n",
                      MODEL_LABELS[best], prob, hits, fall_flag ? " -> FALL" : "");
#endif
    }
}

#else  // Chưa có model: hàm rỗng

void tinyml_push_sample(float, float, float) {}
bool tinyml_fall_detected() { return false; }
uint8_t tinyml_activity() { return ACT_UNKNOWN; }
void task_tinyml(void *pvParameters) {
    Serial.println("[TINYML] Chua co model_data.h, task dung");
    vTaskDelete(NULL);
}

#endif
