# Ngoại hình Wayfarer

Sau khi nhập tên, màn hình Appearance đặt Wayfarer bên phải, các nhóm Features, Clothing và Accessories bên trái. Chọn dòng và bấm mũi tên để đổi kiểu, bấm ô màu để nhuộm. Có thể dùng Tab chuyển nhóm, ↑ ↓ chọn mục, ← → đổi kiểu và Z / X đổi màu. Kéo nhân vật hoặc dùng Q / R để xoay, Space thử đứng, đi, chạy, bay hay lộn. Enter ghi ngoại hình. Character → Edit appearance mở lại trình chỉnh, Esc hủy thay đổi khi sửa hồ sơ đã tạo.

| Thành phần | Lựa chọn |
| --- | --- |
| Đầu và mặt | Đầu cạo, tóc mái lệch, tóc hất, tóc tết, tóc búi và sáu kiểu sợi mảnh (đuôi tỉa, lọn sóng, đuôi ngựa, hai dải buộc, mái tơ, vương miện tóc). Lưới tóc có hai trang. Bốn kiểu da mặt, ba dáng mắt và ba dáng mũi. Mũi có thể theo màu da hoặc dùng sắc riêng. |
| Trang phục | Áo tunic, doublet, áo khoác hoặc để trần. Quần lửng, quần dài và quần cưỡi ngựa. Đi chân trần, ủng da hoặc ủng giáp. |
| Phụ kiện | Kính gọng, kính bảo hộ hoặc kính một mắt. Khăn choàng ngắn, áo hành hương dài, áo xẻ tà. Có thể tháo kính và áo choàng riêng. |

[wardrobe.glb](wardrobe.glb) chứa các mảnh gắn theo xương ở tư thế bind của Wayfarer. [weave.png](weave.png) là atlas pixel nhuộm màu dùng chung cho tóc, vải, da thuộc và kim loại. Để dựng lại, chạy `python art/player/build_wardrobe.py`. Tên node GLB lưu nhóm, khớp, vai trò màu và nhóm lọn tóc. Chân tóc neo vào đầu. Ngọn tóc, bím và búi có quán tính và lực hồi. Vải và tóc được mô phỏng trong hệ tọa độ có tính cả góc xoay của model, sau đó đưa về tư thế vẽ cho cả bóng và màu. Mặt, mũi và tròng mắt sử dụng atlas và các đỉnh của model nhân vật nên vẫn theo chuyển động gốc.

Áo choàng được dựng thành lưới 10 × 13 điểm. Bộ giải native chạy bước cố định 1/120 giây với quán tính, trọng lực, lực gió, ràng buộc kéo, chéo và uốn. Hàng trên neo vào vai. Các hộp va chạm theo đầu, tai, cổ, thân, cánh tay, bàn tay, hông và chân theo pose đang phát. Bộ giải đẩy tóc ra ngoài các khối giao nhau, giữ vải về phía lưng và kiểm tra cả tâm tam giác vải. Pose vải được cập nhật một lần trước pass bóng và pass màu. Kiểu xẻ tà có hai vạt dưới độc lập.

Tên nằm trong `character.name`. Kiểu dáng và bảng màu nằm trong `appearance.cfg` cạnh file tên. Trên Windows, game lưu cả hai tại `%LOCALAPPDATA%/AshenWilds`. Lần đầu dùng hồ sơ cũ đã có tên, game mở phần chọn ngoại hình. Trang phục đi theo rig Wayfarer mặc định. Model thay thế từ mod tiếp tục dùng hình học và vật liệu riêng.


## Màu tự chọn và hình in trên áo choàng

Chọn một mục trong Appearance → **Custom color** (phím C). Kéo thanh sắc độ và chọn độ bão hòa, độ sáng trong ô lớn, hoặc bấm ô **Hex color** rồi nhập hay dán `#RRGGBB`. Có thể nhập dạng rút gọn `#RGB`. **Apply color** áp dụng vào bản xem trước. Mỗi mục giữ màu riêng. Chọn lại một ô màu có sẵn để dùng màu đó.

Trong **Accessories → Cloak → Cape artwork** (phím L), bấm **Import images** để chọn một hoặc nhiều ảnh trên máy. Cũng có thể thả file vào cửa sổ hoặc dán đường dẫn rồi nhấn Enter. Windows dùng bộ giải mã ảnh hệ thống và các định dạng raylib hỗ trợ. PNG có alpha phù hợp với logo nền trong suốt. JPG, BMP và TIFF cũng dùng được. Với ảnh động hoặc nhiều trang, game lấy khung đầu tiên.

Mỗi ảnh tạo một lớp. Chọn lớp trong danh sách rồi bấm hoặc kéo trên khung **Placement** để định vị tâm. Ba thanh bên dưới điều chỉnh kích thước, góc xoay và độ đậm. **Raise** đưa lớp lên trên, **Lower** đưa xuống dưới, **Remove** bỏ lớp đang chọn. Dùng bánh xe hoặc ↑ ↓ để duyệt danh sách dài. Khung đặt hình và mặt lưng áo dùng chung UV. Hình in giữ màu gốc và chuyển động cùng lưới vải.

Bấm **Done**, sau đó **Save appearance** hoặc **Enter the wilds**. Thứ tự và phép biến đổi của từng lớp được lưu trong `appearance.cfg`. Ảnh đã nhập nằm trong `cape-images/` cạnh file này. Game giữ tỉ lệ khi thu ảnh nhập về cạnh dài tối đa 1024 px. Khi sao lưu hồ sơ, chép cả thư mục ảnh. Hồ sơ tạo bằng bản trước tự đọc được và chuyển định dạng ở lần lưu sau.
