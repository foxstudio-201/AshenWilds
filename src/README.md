# Thành phần C++

| Thành phần | Trách nhiệm |
| --- | --- |
| main.cpp | Tạo cửa sổ và icon, đọc tùy chọn, quét mod, chạy vòng lặp và lưu cấu hình khi thoát. Chế độ replay đưa sự kiện vào cùng luồng input và đọc ảnh từ framebuffer. |
| core/ModRegistry | Đọc gói mod, quản lý thư viện skin bên ngoài và lưu lựa chọn model player của hồ sơ. |
| render/TitleScene | Dựng phong cảnh khối, nạp model, lấy mẫu animation, điều phối shadow/scene/bloom/composite và đổi kích thước render target. |
| render/PlayerRig | Tính IK, nét mặt, chớp mắt và skin vị trí cùng pháp tuyến trước các pass màu và bóng. |
| ui/CharacterProfile | Nhập, đổi, lưu tên UTF-8, ghép avatar và neo bảng tên lên đầu đã hoạt họa. |
| render/GraphicsSettings | Trạng thái hiệu ứng mà Settings và renderer cùng sử dụng. |
| ui/TitleScreen | Điều khiển splash, title, Character, Mods, Settings và các màn tạo/tải thế giới. Chấp nhận bàn phím hoặc chuột. |
| world/VoxelWorld | Sinh bản đồ, xử lý lớp vật liệu, sửa voxel, dòng nước và tệp lưu. |
| render/RealmView | Vẽ dải Ngân Hà và hành tinh, tạo mesh chunk, ánh sáng mặt trời, nước và bầu trời khi chơi. |
| ui/WorldScreens, ui/RealmGameplay | Chọn chế độ, tùy chỉnh, hội thoại khởi nguyên, di chuyển và tương tác theo chế độ chơi. |
| windows/App.rc.in | Tài nguyên icon Windows được biên dịch vào executable. |

Tài nguyên GPU được tạo sau InitWindow và giải phóng trước CloseWindow. Mesh phong cảnh giữ các mặt lộ và màu từng đỉnh. Clip được nạp cùng model và chỉ lấy mẫu một lần cho mỗi khung hình, kể cả khi có nhiều pass đổ bóng. [Chi tiết renderer](../docs/architecture.md)
