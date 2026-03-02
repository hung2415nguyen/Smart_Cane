📖 Giới Thiệu (Introduction)
Dự án "Smart Cane" là một thiết bị hỗ trợ di chuyển an toàn dành cho người khiếm thị. Sản phẩm kết hợp giữa vi điều khiển ESP32, giao thức truyền thông MQTT tốc độ cao và mô hình học sâu YOLOv8 để chủ động nhận diện và cảnh báo vật cản. Ngoài ra, hệ thống tích hợp các tính năng định vị thời gian thực và tự động phát tín hiệu SOS để tăng cường an toàn cho người sử dụng.
+4

✨ Tính Năng Nổi Bật (Key Features)

Nhận diện vật thể bằng AI: Sử dụng module ESP32-CAM chụp ảnh và gửi qua MQTT đến Server chạy mô hình YOLOv8. Hệ thống có thể nhận diện chính xác 5 loại vật thể quen thuộc (bàn, ghế, người, cửa, tủ lạnh).
+1


Cảnh báo khoảng cách đa lớp: Kết hợp cảm biến siêu âm HC-SR04 (phát hiện vật cản trong phạm vi 40-120cm) và phản hồi bằng giọng nói tiếng Việt thông qua module DFPlayer Mini.
+2


Theo dõi vị trí thời gian thực (Real-time Tracking): Sử dụng module GPS NEO-6M V2 để lấy tọa độ hiện tại. Dữ liệu được gửi về Web Server (Python Flask) và hiển thị trực quan trên bản đồ Leafmap/OpenStreetMap.
+2

Hệ thống cảnh báo khẩn cấp (SOS & Fall Detection):

Tự động phát hiện sự cố vấp ngã thông qua cảm biến rung SW-420.
+1

Khi người dùng nhấn nút SOS hoặc gậy bị rơi, mạch ESP32 sẽ điều khiển module SIM 4G A7680C qua tập lệnh AT Command để gửi tin nhắn SMS chứa tọa độ GPS và tự động gọi điện đến số người giám hộ.
+4

⚙️ Kiến Trúc Hệ Thống (System Architecture)
Hệ thống được thiết kế theo kiến trúc phân tán (Client-Server) để tối ưu hóa năng lực xử lý:


Khối phần cứng (End-devices): ESP32 đóng vai trò là Main Controller, thu thập dữ liệu từ cụm cảm biến (Ultrasonic, GPS, Vibration, Button) và điều khiển các module đầu ra (SIM 4G, Audio).
+2


Khối truyền thông (Communication): Hình ảnh từ ESP32-CAM được đẩy liên tục lên Mosquitto MQTT Broker thông qua topic cam/image.


Khối máy chủ (Backend/AI): Một script Python đóng vai trò Subscriber, nhận ảnh từ Broker, đưa qua mô hình YOLOv8 (đã được huấn luyện với hơn 6000 ảnh) để nhận diện, sau đó trả nhãn (label) về cho mạch ESP32 phát âm thanh tương ứng.
+1

🛠 Công Nghệ Sử Dụng (Tech Stack)

Embedded / Hardware: C/C++, PlatformIO, ESP32, ESP32-CAM, UART, AT Commands.
+1


AI / Computer Vision: Python, YOLOv8 (Ultralytics), OpenCV.
+4


Backend / IoT: MQTT (Mosquitto), HTTP REST, Python Flask, SQLite.
+2


Frontend: HTML/CSS/JS, Leafmap.
+4

📊 Đánh Giá Hiệu Năng Mô Hình AI (Model Performance)
Mô hình YOLOv8 được tinh chỉnh (fine-tuned) cho bài toán không gian hẹp với các kết quả:


mAP@0.5: Đạt 86.7% cho toàn bộ các lớp.


F1-Score: Đạt 0.82 tại ngưỡng confidence 0.47.

🚀 Hướng Dẫn Cài Đặt (Getting Started)
(Lưu ý: Hãy điền các bước bạn thường dùng để nạp code và chạy server vào đây)

Clone các repository phần cứng và server.

Cài đặt các thư viện C++ cần thiết thông qua PlatformIO.

Đổi thông tin cấu hình WiFi, MQTT Broker và Số điện thoại SOS trong file src/config.h.
+1

Cài đặt các gói thư viện Python: pip install ultralytics flask paho-mqtt leafmap.
+3

Chạy Mosquitto Broker và khởi động file server.py.
