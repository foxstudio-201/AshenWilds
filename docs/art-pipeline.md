# Pipeline art

## Nhân vật

Nguồn là [Wayfarer.blend](../art/player/Wayfarer.blend), atlas và 17 action dùng chung rig. Xem [quy trình chỉnh sửa, xuất GLB và FBX](../art/player/README.md). Blender dùng Z-up, mặt nhân vật hướng −Y. File GLB dùng Y-up, đơn vị mét và chứa atlas. Ánh sáng trong game được tính lại trên mesh đã biến dạng.

Loader tìm `mods/<id>/models/player.*` trước, sau đó tới `assets/models/player.*`. Ưu tiên GLB, glTF, OBJ. Với glTF tách file, giữ các tệp buffer và texture ở đúng đường dẫn tương đối. OBJ có thể đi kèm MTL. Renderer tự căn đáy và scale model cho chiều cao trưng bày 1,83 đơn vị. Các clip có skeleton tương thích hiện tự động trong mục Character. Chọn Idle mặc định nếu có.

## Phong cảnh

Cảnh lấy hình học từ [thư viện model khối](../assets/models/blocks/README.md). Chạy `python art/world/build_models.py` để xuất lại GLB và catalog. Họa tiết của 16 vật liệu được vẽ ở 128 × 128 bằng `python art/world/paint_tiles.py`. Cả hai lệnh chạy từ gốc dự án và dùng thư viện chuẩn Python. Có thể xem hoặc sửa model trong Blender cùng các texture ngoài. `HeightAt` quyết định cao độ đặt cây và nhân vật. [Các loại texture](../assets/textures/README.md)

## Font và icon

Có thể thêm `assets/fonts/Marcellus-Regular.ttf` kèm giấy phép phân phối. Game ưu tiên font này, kế đó là serif có sẵn trên hệ điều hành và font tích hợp. [Icon và nguồn hình học](../art/branding/README.md) được xuất riêng cho cửa sổ, splash và file chạy Windows.
