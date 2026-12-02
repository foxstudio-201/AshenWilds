# Giao diện title

Khi khởi động, game hiện biểu trưng Emberfall trong 2,8 giây. Sau khi biểu trưng mờ hết, ba logo Unreal Engine, Blender và NVIDIA hiện trên một hàng giữa màn hình trong 3 giây, gồm cả hai nhịp fade. Game sau đó mở dần màn hình của hồ sơ hiện tại. Enter, Space hoặc nhấp chuột bỏ qua toàn bộ splash. Các ảnh nằm trong `assets/branding`. File UE5 do chủ dự án cung cấp. Logo công cụ lấy từ [Blender](https://download.blender.org/branding/blender_logo_kit.zip) và [NVIDIA](https://nvidianews.nvidia.com/multimedia/corporate/nvidia-logos).

Splash mở hộp đặt tên ở lần chạy đầu. Hộp tên được căn giữa theo viewport và ẩn nhân vật. Enter xác nhận tên rồi mở Appearance. Từ đây người chơi chọn các mục bên trái, thử màu trên Wayfarer bên phải và lưu để vào Main. Khi sửa hồ sơ, Character → Edit appearance mở lại cùng màn hình. Tên dài tối đa 24 ký tự và hỗ trợ tiếng Việt có dấu. Có thể dán bằng Ctrl+V. F2 trên title mở đổi tên nhanh. Khung chân dung ở góc trên bên phải và nhãn phiên bản góc dưới bên phải chỉ xuất hiện trên title. Bấm chân dung hoặc P mở hồ sơ. Update info sửa tên, tuổi và giới tính. Create skin tạo mẫu mới từ ngoại hình mặc định, còn Edit active skin sửa mẫu đang dùng. Các ô thư viện hiển thị model thật, mỗi trang có sáu mẫu. Bấm ô để áp dụng và lưu lựa chọn ngay. Nút Back to title nằm góc dưới bên phải các màn quay trực tiếp về title. Esc hủy đổi và giữ tên cũ. Tên được ghi bằng UTF-8 vào hồ sơ riêng của người dùng.

Character có hai tab Motion và Expression. Nhấn Tab hoặc bấm tiêu đề để đổi tab, dùng mũi tên hoặc con lăn để duyệt, Enter để xem trước. Motion đọc danh sách clip từ model đã nạp. Expression chỉnh nét mặt ngay trên clip đang phát. Bảng tên bám theo đầu trong cả hai tab.

Settings có Display, Graphics và Advanced. Tab đổi nhóm, phím trái/phải đổi nhóm con và Esc trở về title. Create world mở ba thẻ chế độ và thiết lập seed. Sinh tồn và Phiêu lưu phát cảnh khởi nguyên. Sáng tạo hiển thị tranh pixel trong `assets/ui/creative_landscape.png`, tên world và tiến độ tạo địa hình trước khi nhân vật xuất hiện. Load world mở danh sách thế giới đã lưu. Các nhãn tên sử dụng font có ký tự tiếng Việt. UI được vẽ theo viewport đầu ra sau các pass hậu kỳ.

**Preferences** gồm Ngôn ngữ, Bàn phím và Tay cầm. Mở danh sách ngôn ngữ bằng chuột hoặc phím xác nhận. Chọn một trong 32 thao tác trong menu và khi chơi để gán lại. Các phím chỉnh văn bản, F9 chụp hình và Esc hủy bắt phím được xử lý riêng. Hai nhóm nút có chức năng khôi phục mặc định độc lập. Dữ liệu dịch và texture nền nằm trong `assets/ui`. Để tạo lại texture dệt, chạy `python art/branding/paint_weave.py`.

Trong world, **E** mở 27 ô túi đồ và chín ô hotbar. Có thể kéo thả bằng chuột, Shift + nhấp để chuyển nhanh, hoặc dùng phím mũi tên và Enter để nhấc rồi đặt chồng. **Esc → Cài đặt** giữ world đang mở. Quay về menu tạm dừng rồi chọn Tiếp tục để chơi tiếp.

## Thư viện thế giới

`WorldGallery.cpp` quản lý lưới sáu ô, ảnh preview 480 × 270 và hộp xác nhận xóa. Save cũ được mở tạm để dựng ảnh từ cảnh thật trước khi lưu preview cạnh file realm. Mở lại thư viện dùng ảnh trên đĩa. Phím mũi tên đổi ô, Enter mở world, Delete mở xác nhận, Esc hủy. Trong bản đồ, thanh công cụ cho phép mở túi đồ, xem người chơi, đổi mức zoom và đưa tâm bản đồ về nhân vật.

## Trò chuyện trong thế giới

Khi chọn world đã lưu, màn hình tải hiện tên world và thanh chuyển động trong lúc luồng nền đọc save. Game tiếp tục dựng mesh trên luồng đồ họa sau khi dữ liệu sẵn sàng.

Nhấn **T** để mở trò chuyện hoặc **/** để nhập lệnh. Enter gửi, Esc đóng, Tab hoàn thành gợi ý. Phím lên và xuống gọi lại nội dung đã nhập. Cuộn chuột hoặc dùng Page Up, Page Down để đọc các tin trước. Mỗi phiên giữ tối đa 128 lượt trong bộ nhớ. Khi rời thế giới, lịch sử trò chuyện và lệnh đã nhập được xoá. Có thể gán lại phím mở trò chuyện trong cài đặt.

| Lệnh | Tác dụng |
|---|---|
| `/gamemode survival`, `/gamemode creative`, `/gamemode adventure` | Đổi chế độ của thế giới hiện tại. Có thể dùng `/gm 0`, `/gm 1`, `/gm 2`. |
| `/time set day`, `/time query` | Đặt hoặc xem giờ. Nhận day, noon, night, midnight hoặc số tick từ 0 đến 23999. |
| `/weather clear` | Chuyển dần trong 12 giây đến trời quang, mưa (rain), giông (thunder) hoặc lốc (tornado) tại vị trí người chơi. Lốc đi qua mặt nước tạo vòi rồng có màn nước bắn. Dùng `/weather tornado 1` đến `/weather tornado 5` để chọn cấp lốc. `/weather waterspout` tìm một đợt lốc gần người chơi có tâm trên nước. |
| `/give torch 8` | Thêm vật phẩm vào túi. Dùng tên tiếng Anh nối bằng dấu gạch dưới hoặc ID số. |
| `/tp ~ ~5 ~` | Dịch chuyển. Mỗi trục nhận tọa độ tuyệt đối hoặc tương đối với dấu ngã. |
| `/seed`, `/where`, `/heal`, `/help` | Xem seed, tọa độ, hồi sức hoặc xem danh sách lệnh. |

## Túi đồ và chỉ số trong gameplay

Di chuột lên một ô có vật phẩm để xem khung thông tin cạnh con trỏ. Túi đồ, thanh chọn nhanh trong túi, danh mục Sáng tạo, nguyên liệu và ô kết quả chế tạo dùng cùng cách hiển thị với vật phẩm rơi. Khung tự đổi sang bên trái khi con trỏ sát mép phải. Sáu thanh phía trên hotbar hiển thị máu, mana, thể lực, độ no, giáp và tiến độ EXP của cấp hiện tại.
