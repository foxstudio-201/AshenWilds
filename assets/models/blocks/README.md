# Thư viện khối của The Ashen Wilds

Mỗi dòng trong [catalog.txt](catalog.txt) là một ID có file `<id>.glb` cùng thư mục. Cảnh title nạp chính các file này. GLB chứa mesh tam giác, normal phẳng, UV0 và tham chiếu tương đối tới bộ PNG 128 × 128 ở [world/tiles](../../textures/world/tiles). Giữ cấu trúc thư mục khi mở trong Blender hoặc chuyển sang một dự án khác.

| ID | Model và cách đặt |
| --- | --- |
| `grass_block`, `cliff_block` | Khối đơn vị 1 × 1 × 1. Khối cỏ có mặt cỏ, mép đất phủ cỏ và đáy đá. Núi trong title đặt các khối ở tỷ lệ 2,5. |
| `log`, `leaf_block`, `masonry_block`, `roof_block` | Gỗ có vòng tuổi ở hai đầu, block lá một ô gồm hai lớp mặt giao nhau, đá xây và ngói. Dùng như các khối đơn vị. |
| `pine`, `oak`, `boulder` | Cây thông, cây tán rộng và mỏm đá. Tâm đáy là điểm tiếp đất. Mỗi tán cây ghép từ các ô lá. Game đặt chính mesh của `leaf_block.glb` vào từng ô trong cây. Texture vuông 128 × 128 dùng alpha để khoét bốn góc và tạo khoảng hở giữa phiến lá. Pass màu và bóng dùng cùng pha gió. |
| `terrace_slab`, `weathered_slab`, `wayfinder_slab` | Ba phiến lát có cùng kích thước. Đặt ở bước 1,60 × 0,96, mặt trên cao 0,68 so với pivot. Phiến wayfinder mang dấu chỉ phương. |
| `wall_bay`, `coping` | Đoạn tường đá xây và nắp tường rộng 2 m. Một đoạn tường cao 2 m. |
| `arcade_pier`, `arcade_arch`, `broken_arch` | Trụ có phù điêu, nhịp vòm và vòm phế tích. Hai trụ cách nhau 4 m. Đặt tâm nhịp vào trung điểm, cao hơn chân trụ 2,18 m. |
| `watchtower` | Tháp canh có mái ngói bậc và cửa sổ phát sáng. |
| `meadow_grass`, `wildflower`, `fern` | Cỏ, hoa và dương xỉ có phiến, thân, cánh hoặc lá chét tạo từ mesh với UV riêng. Mỗi model có texture pixel 128 × 128 cùng tên. |
| `brazier` | Bệ đá, các đai đồng, mâm than và khe phát xạ. Trong title, hiệu ứng lửa được đặt ở tâm bệ, cao 0,95 m. |

## Sửa và đặt model

GLB dùng mét, trục Y hướng lên và gốc ở giữa chân model. Trong Blender, dùng **File → Import → glTF 2.0** để xem mesh và các khe vật liệu. Để sửa mẫu bằng mã, chạy `python art/world/build_models.py` từ gốc dự án. Các GLB chia sẻ PNG ngoài để chỉ cần cập nhật một bộ texture.

Ở phía C++, mở `BlockLibrary("assets/models/blocks")`, lấy model qua `Get(id)`, rồi gọi `BlockMeshBuilder::Place` với điểm đặt, tỷ lệ và số góc quay 90°. Khối địa hình nhận mặt nạ sáu hướng để chỉ ghép mặt lộ. Khối trang trí dùng toàn bộ mesh. `Upload()` nhóm tam giác theo vật liệu cho pass màu và bóng.

Khi thêm một model tự xuất, dùng một scene tĩnh, UV0, normal và mesh tam giác. Trỏ Base Color của vật liệu đến PNG ngoài 128 × 128, thêm ID vào catalog và build lại. Các model cần xuất từ Blender với tùy chọn ảnh ngoài hoặc chuyển ảnh nhúng thành URI tương đối tương ứng. [Quy trình vẽ texture](../../textures/README.md)
