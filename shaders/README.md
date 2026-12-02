# Shader GLSL 330

| Shader | Đầu vào và tác dụng |
| --- | --- |
| depth.vs / depth.fs | Ghi độ sâu cho hai tầng bóng mặt trời và sáu hướng quanh từng ngọn lửa. Giữ hình dáng lá theo kênh alpha. |
| terrain.vs / terrain.fs | Tính ánh sáng trời và lửa trên từng mặt vật liệu, lọc shadow map theo thiết lập bóng chung, rồi hòa màu sương. |
| sky.vs / sky.fs | Vẽ mây nhiễu động, vùng sáng chân trời, trăng và sao trên vòm trời. |
| fire.fs | Vẽ lưỡi lửa trên lưới 26 × 24 texel với bốn màu phát xạ HDR và 11 nhịp hoạt họa mỗi giây. |
| bloom.fs | Trích phần sáng HDR theo ngưỡng mềm, thu nhỏ qua năm mức rồi cộng dồn mẫu theo chiều ngược lại. Bloom Off bỏ qua các pass này. |
| radiance.fs | Lọc 36 mẫu màu thành một ô ánh sáng khuếch tán. SSGI lấy mẫu nội suy từ các ô này để tránh in hình chân lên sàn. |
| composite.fs | Tái dựng vị trí từ depth cho SSAO và SSGI một lần dội. Tích phân sương tới bề mặt gần nhất, kiểm tra hai shadow map theo hướng mặt trăng, lọc cạnh, làm sắc nét, ghép bloom, chỉnh exposure và tone mapping. |

Cảnh và bloom dùng texture màu RGBA16F khi framebuffer hỗ trợ. CMake chép shader cạnh file chạy. Sửa shader, build lại rồi mở lại game để kiểm tra bằng F9.
