# Skin nhân vật và gói mod

Trong menu **Mods → Skin nhân vật → Nhập skin**, chọn tệp FBX hoặc GLB. Cũng có thể thả một tệp, hoặc thả thư mục có một model ở cấp đầu hay trong thư mục con `source`. Skin nhập thành công được áp dụng ngay. Trong **Skin đã cài**, chọn **Nhân vật gốc** để dùng lại ngoại hình đã lưu. Tab **Gói mod** hiển thị những gói có manifest mà game tìm thấy.

### FBX hình người

Bản Windows dùng Blender đã cài trên máy để chuyển FBX một lần. Game tìm `blender.exe` trên PATH và trong thư mục cài Blender Foundation của Windows. Texture có thể nhúng trong FBX hoặc nằm trong thư mục của model. Với cấu trúc `source/nhan-vat.fbx` và `textures/`, game tìm texture theo tên tệp trong cùng bộ model.

Bộ chuyển nhận rig hình người có một armature, gồm các khớp thân, đầu, chân và tay. Nó nhận tên khớp của game, Mixamo và cách đặt tên của mẫu Skirk. Mesh, UV, texture, trọng số và những xương phụ của model được giữ lại. Bộ chuyển căn lại chuyển động của player theo tư thế nghỉ và tỉ lệ xương của model. Rig dùng tên khớp khác cần đổi tên trước khi nhập. Định dạng runtime hỗ trợ tối đa 255 xương và 65.535 đỉnh trên mỗi phần mesh.

### GLB đã chuẩn bị cho game

GLB có thể nhập trực tiếp và dùng trên máy chơi không cài Blender. File cần chứa mesh tam giác có trọng số, một bộ xương tương thích với player, texture nhúng và các clip `Idle`, `WalkForward`, `RunForward`. GLB do bộ chuyển FBX tạo ra có đầy đủ bộ clip của player.

Thư viện cá nhân nằm trong `player-skins/` dưới thư mục dữ liệu game. Mỗi skin có một `player.glb`. File `active.txt` ghi lựa chọn cho lần mở tiếp theo. Có thể đem riêng `player.glb` sang máy khác và nhập lại.

### Gói mod có manifest

Game vẫn quét `mods/<tên-gói>/manifest.json`. Gói có model đặt tại `models/player.glb`, `models/player.gltf` hoặc `models/player.obj` sẽ xuất hiện trong danh sách skin. Thứ tự ưu tiên định dạng là GLB, glTF, rồi OBJ. Khi hồ sơ chưa từng chọn skin, game dùng gói đang bật đầu tiên có model, theo thứ tự tên thư mục. Trường `enabled` trong manifest điều khiển việc cho phép chọn gói.

```json
{
  "id": "my-knight",
  "name": "My Knight",
  "version": "1.0.0",
  "description": "Armored character.",
  "enabled": true
}
```
