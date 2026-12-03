# Bảng kết quả thử phát hiện ngã – Node 1

> Quy ước: ô có **[ĐIỀN]** là phần chỉ người làm thí nghiệm biết (kịch bản đã làm, thiết bị có báo ngã không). Số liệu SVM được tính tự động từ file CSV bằng `tools/analyze_events.py`.
> Thử ngã **lên nệm dày**, không ngã thật trên nền cứng.

## 1. Sự kiện tìm thấy trong `evidence.csv`

File: `NODE1/evidence.csv`, 1630 mẫu, 32.6 s, 50 Hz (thu bằng `SERIAL_OUTPUT_MODE 1`).
Quy tắc phân tích: SVM < 0.5 g (rơi tự do) rồi > 1.8 g (va đập) trong vòng 0.6 s.

| STT | Thời điểm (s) | SVM thấp nhất (g) | SVM đỉnh (g) | SVM 1–3 s sau (min–max, g) | Kịch bản đã làm | Thiết bị báo ngã? (log `[FALL]`) |
|---|---|---|---|---|---|---|
| 1 | 7.80 | 0.21 | 6.04 | 0.76 – 1.27 | **[ĐIỀN]** | **[ĐIỀN]** |
| 2 | 17.04 | 0.27 | 3.19 | 0.73 – 1.57 | **[ĐIỀN]** | **[ĐIỀN]** |

Nhận xét từ dữ liệu:
- Cả hai sự kiện đều có đủ **pha 1 (rơi tự do)** và **pha 2 (va đập)**.
- Sau va đập SVM vẫn dao động khoảng 0.7–1.6 g, tức thiết bị **chưa nằm yên hẳn** trong 1–3 s sau đó. Firmware còn yêu cầu đổi tư thế (gyro ≥ 45 °/s) rồi bất động 1 s (gyro ≤ 15 °/s), nên **chưa chắc thiết bị đã xác nhận ngã** ở hai sự kiện này.
- File CSV chỉ có gia tốc, **không có gyro** và **không có quyết định của firmware**. Muốn biết thiết bị có báo hay không phải xem log `[FALL]` (xem mục 4).

## 2. Các lần thử theo kịch bản (để điền)

### 2.1 Ngã giả – hệ thống PHẢI báo

| Lần | Kịch bản | Có báo ngã? (Có/Không) | Đúng/Sai | SVM thấp nhất (g) | SVM đỉnh (g) | Ghi chú |
|---|---|---|---|---|---|---|
| 1 | Ngã về phía trước | | | | | |
| 2 | Ngã về phía trước | | | | | |
| 3 | Ngã về phía trước | | | | | |
| 4 | Ngã ngửa ra sau | | | | | |
| 5 | Ngã ngửa ra sau | | | | | |
| 6 | Ngã ngửa ra sau | | | | | |
| 7 | Ngã nghiêng trái | | | | | |
| 8 | Ngã nghiêng trái | | | | | |
| 9 | Ngã nghiêng phải | | | | | |
| 10 | Ngã nghiêng phải | | | | | |

### 2.2 Hoạt động bình thường – hệ thống KHÔNG được báo

| Lần | Kịch bản | Có báo ngã? | Đúng/Sai | SVM đỉnh (g) | Ghi chú |
|---|---|---|---|---|---|
| 11 | Đi bộ bình thường | | | | |
| 12 | Chạy chậm | | | | |
| 13 | Ngồi phịch xuống ghế | | | | |
| 14 | Ngồi phịch xuống ghế | | | | |
| 15 | Nằm xuống giường nhanh | | | | |
| 16 | Đứng lên từ ghế | | | | |
| 17 | Cúi nhặt đồ | | | | |
| 18 | Vung tay mạnh | | | | |

### 2.3 Thử nút hủy báo động

| Lần | Kịch bản | Kết quả mong đợi | Kết quả thực tế |
|---|---|---|---|
| 19 | Ngã giả, bấm BOOT (GPIO9) trong 5 s | Hủy, không gửi `fall=1` | |
| 20 | Ngã giả, không bấm | Sau 5 s: `XAC NHAN TE NGA`, gửi `fall=1` | |

## 3. Tổng kết (điền sau khi có số liệu)

| Chỉ số | Công thức | Giá trị |
|---|---|---|
| Tỉ lệ phát hiện đúng | số lần ngã được báo / tổng số lần ngã (mục 2.1) | |
| Số báo nhầm | số lần hoạt động thường bị báo ngã (mục 2.2) | |
| Tỉ lệ báo nhầm | số báo nhầm / tổng số lần thử mục 2.2 | |

Nếu kết quả chưa tốt, ghi lại ngưỡng **trước** và **sau** khi chỉnh (`config.h`), rồi lặp lại thử nghiệm:

| Lần chỉnh | FREEFALL_G_THRESH | IMPACT_G_THRESH | GYRO_CHANGE_THRESH | STILL_GYRO_THRESH | Tỉ lệ phát hiện | Số báo nhầm |
|---|---|---|---|---|---|---|
| Ban đầu | 0.45 | 1.80 | 45 | 15 | | |
| Sau chỉnh 1 | | | | | | |

## 4. Cách thu dữ liệu cho bảng
1. Để biết thiết bị có báo ngã không: chạy `SERIAL_OUTPUT_MODE 0`, mở Serial Monitor, ghi lại các dòng `[FALL] Trigger 1/2/3`, `NGHI NGO TE NGA`, `XAC NHAN TE NGA`. Chụp màn hình hoặc lưu log ra file.
2. Để có SVM đỉnh: dùng `SERIAL_OUTPUT_MODE 1` và `tools/plot_svm.py --out ...`, rồi `python tools/analyze_events.py file.csv` để lấy bảng số liệu.
3. Hai chế độ không chạy cùng lúc, nên có thể phải thử mỗi kịch bản hai lần, hoặc ghi lại nhật ký riêng.
4. Quay video có thấy người ngã và màn hình log trong cùng khung hình.

## 5. Đối chiếu các minh chứng đã có trong `evidence/`

| File | Nội dung | Dùng làm minh chứng cho |
|---|---|---|
| `evidence/log_finger.png` | HR 64–66, SpO2 95–97, `beats` 2→3, `valid=0` (chưa đủ 4 nhịp) | MAX30102 khi có ngón tay (cho thấy cờ `valid` hoạt động) |
| `evidence/log_no_finger.png` | IR ≈ 1100, `HR=0`, `(no finger)`, `valid=0` | MAX30102 khi không có ngón tay |
| `evidence/svm_plot.png` | SVM live, nền tô màu, có một đoạn chuyển động rồi va đập 3.19 g | Đồ thị SVM (MPU6050) |
| `evidence.csv` | 1630 mẫu SVM, 50 Hz | Dữ liệu thô của đồ thị |
| `docs/real_circuit_*.jpg`, `docs/wiring_node1.png` | Ảnh mạch thật và sơ đồ nối chân | Ảnh mạch |
| (chưa có) | Log nhận ESP-NOW phía Node 2 | Cần B |
| (chưa có) | Đồ thị SVM đứng yên riêng và đi bộ riêng | Nên thu thêm hai file CSV riêng |
