# ml/ - TinyML phát hiện ngã (T04, T05)

Quy trình: thu dữ liệu -> tiền xử lý -> huấn luyện -> đánh giá -> export -> nhúng vào Node 1.

## Cài đặt
```
python -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt
```

## Các bước
1. `python collect_data.py --label fall --person A`   # thu CSV vào data/
2. `python train.py`                                   # tiền xử lý + huấn luyện
3. `python evaluate.py`                                # ma trận nhầm lẫn
4. `python export_tflite.py`                           # sinh ../ASSIGMENT IOT/NODE1/include/model_data.h

(TODO: bổ sung kết quả, ảnh minh chứng)
