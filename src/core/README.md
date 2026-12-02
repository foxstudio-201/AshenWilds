# Core: ModRegistry

ModRegistry::Scan đọc mỗi thư mục trực tiếp dưới mods/ nếu có manifest.json. Nó giữ id, name, version, description, trạng thái enabled và đường dẫn model player. GetPlayerModelOverride trả model của mod enabled đầu tiên có file hợp lệ.

Đây chỉ là discovery cho model preview; JSON parser hiện là regex tối giản, chưa kiểm tra schema, escape chuỗi hay đường dẫn độc hại. Không dùng cho gói tải từ nguồn không tin cậy cho đến khi thêm parser chuẩn và validation.

## Hồ sơ nhân vật

`CharacterLibrary` lưu tên, tuổi, giới tính, thứ tự skin, chỉ số skin đang dùng và toàn bộ `Appearance` trong `character-library.cfg`. Appearance v3 lưu thêm hình thể nam/nữ và các lựa chọn tai, mắt, chân mày, miệng; bộ đọc vẫn chuyển đổi tệp appearance v1/v2. Việc ghi tệp tạm rồi đổi tên giữ thông tin và lựa chọn skin trong cùng một lần lưu. Khi mở hồ sơ cũ, game lấy skin đầu tiên từ `appearance.cfg` và tên từ `character.name`. Các lớp ảnh áo choàng dùng lại thư mục `cape-images` của hồ sơ.
