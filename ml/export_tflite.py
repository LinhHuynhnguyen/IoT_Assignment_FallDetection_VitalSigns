"""Keras -> TFLite int8 -> sinh model_data.h cho firmware Node 1."""
import os

import numpy as np
import tensorflow as tf
from tensorflow import keras

import config
from preprocess import get_dataset


def main():
    X_train, X_test, _, y_test = get_dataset()
    os.makedirs(config.OUTPUT_DIR, exist_ok=True)
    model = keras.models.load_model(config.MODEL_KERAS)

    def representative():
        for i in range(min(200, len(X_train))):
            yield [X_train[i:i + 1]]

    conv = tf.lite.TFLiteConverter.from_keras_model(model)
    conv.optimizations = [tf.lite.Optimize.DEFAULT]
    conv.representative_dataset = representative
    conv.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    conv.inference_input_type = tf.int8
    conv.inference_output_type = tf.int8
    tflite = conv.convert()
    with open(config.MODEL_TFLITE, "wb") as f:
        f.write(tflite)
    print(f"Da luu {config.MODEL_TFLITE} ({len(tflite)} byte)")

    interp = tf.lite.Interpreter(model_content=tflite)
    interp.allocate_tensors()
    inp, out = interp.get_input_details()[0], interp.get_output_details()[0]
    in_scale, in_zp = inp["quantization"]
    out_scale, out_zp = out["quantization"]

    # Kiểm tra độ chính xác của bản int8 trên tập test
    if len(X_test):
        correct = 0
        for x, y in zip(X_test, y_test):
            q = np.clip(np.round(x / in_scale + in_zp), -128, 127).astype(np.int8)
            interp.set_tensor(inp["index"], q[None])
            interp.invoke()
            correct += int(interp.get_tensor(out["index"])[0].argmax() == y)
        print(f"Accuracy ban int8 tren tap test: {correct / len(X_test):.3f}")

    # Sinh model_data.h
    lines = []
    for i in range(0, len(tflite), 12):
        lines.append("  " + ", ".join(f"0x{b:02x}" for b in tflite[i:i + 12]) + ",")
    names = ", ".join(f'"{n}"' for n in config.LABELS)
    header = f"""// SINH TU DONG boi ml/export_tflite.py - KHONG SUA TAY
#ifndef __MODEL_DATA_H__
#define __MODEL_DATA_H__
#include <stdint.h>

#define MODEL_WINDOW_SIZE   {config.WINDOW_SIZE}
#define MODEL_NUM_LABELS    {len(config.LABELS)}
#define MODEL_NUM_CHANNELS  {config.NUM_CHANNELS}   // ax, ay (tru TB cua so), az (tru TB), svm goc
#define MODEL_SAMPLE_RATE   {config.SAMPLE_RATE_HZ}
#define MODEL_NORM_SCALE    {config.NORM_SCALE}f   // x_norm = x_g / NORM_SCALE
#define MODEL_INPUT_SCALE   {float(in_scale)!r}f
#define MODEL_INPUT_ZP      {int(in_zp)}
#define MODEL_OUTPUT_SCALE  {float(out_scale)!r}f
#define MODEL_OUTPUT_ZP     {int(out_zp)}

static const char *const MODEL_LABELS[MODEL_NUM_LABELS] = {{{names}}};

alignas(16) static const unsigned char model_data[] = {{
{chr(10).join(lines)}
}};
static const unsigned int model_data_len = {len(tflite)};

#endif
"""
    os.makedirs(os.path.dirname(config.HEADER_OUT), exist_ok=True)
    with open(config.HEADER_OUT, "w") as f:
        f.write(header)
    print("Da sinh", os.path.normpath(config.HEADER_OUT))


if __name__ == "__main__":
    main()
