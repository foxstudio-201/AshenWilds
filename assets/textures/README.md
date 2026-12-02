# Texture khối và thực vật

[world/blocks](world/blocks) chứa các PNG bề mặt khối ở độ phân giải nguồn. [world/foliage](world/foliage) chứa texture cỏ, hoa, lá, thân, rễ, xương rồng và thực vật thủy sinh. Thư mục `world/foliage/Shared` chứa các ảnh tham chiếu từ định nghĩa block thực vật, gồm hạt, nông sản theo giai đoạn và nấm. Những thư mục này giữ nguyên pixel và kênh alpha của các PNG nhập từ bản cài Hytale cục bộ.

[world/tiles](world/tiles) chứa các tile 128 × 128 mà game sử dụng. Tile lá sồi và lá kim lấy đúng hình của một tấm lá từ ảnh nguồn. Hoa, dương xỉ, sậy và rong dùng các vùng màu phù hợp với UV của model hiện có. Mỗi loài cỏ trong bộ 12 model có PNG riêng tại đây.

Màn hình chính và gameplay đọc các PNG trong `world/tiles` cạnh file chạy. Gameplay ghép atlas trong bộ nhớ khi vào world. [world/effects](world/effects) chứa vệt chân, bụi và dữ liệu sóng nước. Build chép toàn bộ thư mục `world` vào `assets/textures` cạnh executable.

Khi sửa PNG 128 × 128 trong `world/tiles`, build lại rồi mở game để xem. Khi sửa ảnh nguồn trong `world/blocks` hoặc `world/foliage`, chạy `python art/world/sync_world_textures.py` trước khi build để dựng lại các tile đã ánh xạ. Có thể truyền đường dẫn tới `Assets.zip` khi chủ động nhập lại thư viện. Các PNG của bộ 12 loài cỏ được xuất bằng `art/world/export_grasses.py`.

| Bề mặt | Tile |
| --- | --- |
| Sân đá | `flagstone`, `weathered`, `sealstone` |
| Kiến trúc và bệ lửa | `masonry`, `carved`, `votive`, `slate`, `bronze`, `coals` |
| Đất và vách núi | `grass`, `grass_bank`, `cliff` |
| Cây | `bark`, `endgrain`, `leaves`, `needles` |

UV được lưu trong từng [model khối](../models/blocks/README.md). Mặt trên của mỗi phiến sân dùng một hình nguyên vẹn. Tán cây và tường lớn có thể lặp hình theo kích thước. Mặt cắt thân cây dùng vòng gỗ, mép đất dùng đường cỏ buông xuống. Sửa trực tiếp PNG hoặc chỉnh [nét vẽ gốc](../../art/world/paint_tiles.py) và chạy `python art/world/paint_tiles.py` để tái tạo. Build lại để chép asset cạnh executable.

Texture Quality dùng cùng PNG và UV ở cả bốn mức. Low (original) hiển thị màu nguồn. Medium, High và Ultra tăng dần tương phản ở cạnh texel. Ở xa, renderer giảm tăng nét và sử dụng mip trong chế độ lọc Pixel art. Lửa chuyển động trên bệ dùng shader riêng. Atlas của Wayfarer nằm trong GLB nhân vật. [Shader lửa](../../shaders/fire.fs) · [Nguồn nhân vật](../../art/player/README.md)
