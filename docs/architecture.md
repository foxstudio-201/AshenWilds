# Kiến trúc cảnh title và hướng xây sandbox

## Một khung hình

1. `main.cpp` cập nhật UI và tùy chọn. `TitleScene` tính pose của clip đã chọn một lần cho cả khung hình.
2. Khi bật bóng hoặc tia trăng trong sương, renderer vẽ hình học từ hai camera đèn trực giao vào depth texture 512², 1024² hoặc 2048². Ma trận lấy trực tiếp từ từng pass. Fragment shader nội suy hai cascade trong vùng chuyển và lấy một mẫu hoặc lọc PCF 3 × 3 / 5 × 5.
3. Renderer vẽ vòm trời, phong cảnh, sân, kiến trúc và mesh đã skin từ camera title vào framebuffer HDR nếu phần cứng hỗ trợ. Ánh sáng trời và đèn lửa tác động lên bề mặt. Hai ngọn lửa dùng shader hoạt hình và hòa trộn cộng.
4. Bloom trích năng lượng HDR ở vùng sáng, thu nhỏ qua năm mức rồi phóng lớn và cộng dồn để ánh lửa lan tới vùng xung quanh. Pass cuối ghép bloom, tái dựng vị trí từ depth cho SSAO, lấy ánh sáng khuếch tán từ bản màu đã lọc ở độ phân giải thấp cho SSGI và tích phân mật độ sương từ camera đến bề mặt đầu tiên, tra hai shadow map trên đường đi để tạo tia trăng, áp exposure, tone mapping, làm mềm cạnh và vignette. UI được vẽ sau cùng.

## Hình học khối

`BlockLibrary` đọc GLB theo ID và lấy normal, UV0, PNG cùng hệ số phát xạ từ vật liệu glTF. `HeightAt` lấy mẫu tại tâm ô và lượng tử hóa theo bước 2,5 đơn vị. `BuildTerrain` đặt khối cỏ hoặc đá và chỉ lấy những mặt lộ ở mỗi cao độ. Rừng, đá, sân, hàng vòm, thành tháp và hai bệ lửa được đặt từ cùng thư viện. `BlockMeshBuilder` ghép các mặt theo vật liệu khi khởi tạo. Pass màu và hai pass bóng cùng sử dụng các buffer này. Than trên mỗi bệ có nhịp phát sáng riêng. [ID và kích thước các model](../assets/models/blocks/README.md)

## Model và UI

`ModRegistry` quét manifest khi khởi động. Renderer ưu tiên model của gói đang bật, sau đó tới Wayfarer mặc định. Với model có skin, renderer đọc các clip tương thích từ GLB và dùng thời gian lấy mẫu của raylib. Character liệt kê trực tiếp các clip trong Motion. Expression chỉnh mí mắt, chân mày, má miệng, hàm và con ngươi. Bản GLB dùng pose gốc cho các kênh mặt, game tạo chuyển động bổ sung theo thời gian thực. Quay đầu là lớp pose cộng thêm sau khi lấy mẫu clip. Renderer chiếu khớp đầu vào viewport, làm mượt góc nhìn theo chuột, rồi xoay đầu và các xương con quanh pivot trước khi skin mesh. Settings có Display (Window, Camera), Graphics (Quality, Lighting, Effects) và Advanced (Image, Sampling, Hardware). Hardware cung cấp thông tin khả năng của renderer hiện tại.

## Gameplay và hướng mở rộng

| Mốc | Thành phần cần xây | Điều kiện thử |
| --- | --- | --- |
| Khối và chunk | Lưu ID từ thư viện khối trong chunk, sinh từ seed và cập nhật mặt lộ khi sửa thế giới | Hai chunk kề nhau khớp biên và tái tạo được từ cùng seed |
| Điều khiển | Camera chơi, va chạm voxel, chọn clip theo hướng và tốc độ | Nhân vật đi tiến/lùi, nhảy và tiếp đất đúng va chạm |
| Tương tác và lưu trữ | Phá/đặt khối, inventory, phiên bản định dạng save | Mở lại thế giới giữ các chỉnh sửa |
| Mở rộng mod | Manifest có phiên bản, registry nội dung, thứ tự phụ thuộc | Hai gói thêm vật phẩm và khối riêng mà vẫn nạp được save |

Bản 0.5 sinh chunk theo seed quanh người chơi và lưu các vùng đã khám phá. Góc nhìn thứ nhất và thứ ba dùng cùng nhân vật, trạng thái chuyển động, tiếp xúc chân và trang phục. [Dữ liệu và kiểm thử gameplay](../src/world/README.md)
