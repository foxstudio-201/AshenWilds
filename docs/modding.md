# Gói mod model

Bản đầu hiện hỗ trợ discovery manifest và thay model nhân vật từ thư mục mod. Đây chưa phải scripting API hoặc hệ mod gameplay.

## Cấu trúc

    mods/
    └── my-knight/
        ├── manifest.json
        └── models/
            ├── player.glb
            └── textures/

Ví dụ manifest tối thiểu:

    {
      "id": "my-knight",
      "name": "My Knight",
      "version": "1.0.0",
      "description": "Armored showcase character.",
      "enabled": true
    }

Hỗ trợ model theo thứ tự ưu tiên player.glb, player.gltf, player.obj. Mod đầu tiên đang bật có model player sẽ được dùng. Hiện chưa hỗ trợ thứ tự ưu tiên trong manifest, dependency, hot reload, signature, script, hoặc bật/tắt mod từ menu; thay đổi manifest/model cần khởi động lại.

Ứng dụng quét thư mục mods/ bên trong working directory đang dùng. Khi mở từ Explorer, thêm gói vào thư mục mods cạnh executable; khi chạy từ thư mục source, thêm vào mods trong workspace.

Hãy đặt model cao khoảng 1.7–2.0 đơn vị, Y-up, pivot ở chân. GLB dễ phân phối vì texture có thể gói chung. Nếu dùng glTF hoặc OBJ, giữ file texture và đường dẫn tương đối ở cạnh model. Xem docs/art-pipeline.md để biết giới hạn tỉ lệ và vật liệu.

Menu Mods liệt kê tên, mô tả, trạng thái model. Registry hiện đọc manifest đơn giản bằng các trường chuỗi và boolean; cần coi file JSON là dữ liệu tin cậy trong bản prototype này. Muốn mở mod cho cộng đồng, bước tiếp theo là đưa vào JSON parser có schema version và kiểm tra đường dẫn.
