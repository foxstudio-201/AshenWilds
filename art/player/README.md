# Wayfarer

Wayfarer cao khoảng 1,84 m ở tư thế nghỉ và nhìn theo trục −Y trong Blender. Nhân vật có bàn tay và bàn chân dạng khối liền. Mắt, mày và miệng dùng các ô pixel 32 × 32 trong [Wayfarer_Face.png](Wayfarer_Face.png). Tròng mắt và màng mí dùng hai lớp mỏng có bề dày để chuyển hướng nhìn và chớp mắt. Trong tab **Wayfarer**, dùng hai mũi tên cạnh **Mắt**, **Mày** và **Miệng** để đổi kiểu. Kéo điểm **JAW** để xem ba mức mở của từng kiểu miệng.

- Mở [Wayfarer.blend](Wayfarer.blend) trong Blender 5.3. Chọn Armature trong Outliner, mở Dope Sheet → Action Editor và chọn clip. Bấm Space để phát. Chọn Pose Mode để chỉnh từng khớp.
- [Xem 17 chuyển động](Wayfarer_Motion.gif) hoặc [xem nhân vật ở tư thế nghỉ](Wayfarer_Portrait.png).
- [Wayfarer_Albedo.png](Wayfarer_Albedo.png) là atlas sRGB 256 × 128 với 32 ô màu và hoa văn pixel 32 × 32. File blend cũng chứa bản texture đã pack. Tóc dùng atlas vật liệu 128 × 128 với từng kênh 64 × 64. Trong UV Editing, chọn mặt cần sửa để thấy ô UV tương ứng. Các mặt dùng chung ô vải hoặc da sẽ cùng nhận thay đổi.
- [Mesh FBX](exports/SK_Wayfarer.fbx) và 23 FBX bắt đầu bằng A_ dùng chung skeleton. [GLB](../../assets/models/player.glb) gói mesh, atlas, skin và tất cả clip vào một file.

## Skeleton

Rig có 46 xương biến dạng. Chọn **Hông** để xoay thắt lưng và hai chân bằng `hips_lower`. Chọn **Thân trên** để xoay lưng, tay và đầu bằng `spine_01`. Vòng dưới chân điều khiển toàn nhân vật. Trong tab **Wayfarer**, chọn **Nữ** để hiện hai thanh kích thước trái/phải cùng tùy chọn lò xo khi phát hoạt ảnh. Hai xương `breast.L` và `breast.R` cùng điều khiển phần trước của dải vải ôm thân. Trong game, chọn **Nữ** khi tạo nhân vật rồi vào **Trang phục → Áo** để chỉnh và lưu hai kích thước với ngoại hình.

## Animation

Các clip phát ở 30 fps. Số khung bên dưới tính cả hai đầu của khoảng xuất. Đi và chạy là chu kỳ tại chỗ để hệ di chuyển có thể quyết định tốc độ ngang sau này. Nhảy và nhào lộn tự mang chuyển động theo chiều cao. Clip Roll quay trọn vòng quanh hông.

| Clip | Khung | Cách phát trong mục Nhân vật |
| --- | ---: | --- |
| Idle | 73 | Lặp nhịp thở và chuyển trọng tâm |
| Sit | 85 | Ngồi lệch trọng tâm, tay trái chống đất, tay phải đặt lên đùi |
| Fly | 61 | Bay lơ lửng, thân nghiêng, hai tay vươn tới, chân dao động |
| FlyIdle / FlyLeft / FlyRight | 73 / 49 / 49 | Lơ lửng thẳng người, nghiêng và dịch sang từng bên |
| Crouch / CrouchWalk | 85 / 49 | Hạ hông, nghiêng thân về trước, hai đế chân tựa sàn khi đứng. Khi đi, bàn chân trụ giữ phẳng và chân kia bước tới. |
| LieBack / Prone / Crawl | 91 / 91 / 55 | Nằm ngửa, nằm sấp, trườn với hai khuỷu tay luân phiên |
| TreadWater / SwimSlow / SwimFast / DiveDown | 59 / 53 / 33 / 43 | Đạp nước, bơi ếch, bơi sải luân phiên và chúi đầu lặn. |
| BreakBlock / PlaceBlock | 16 / 12 | Hai động tác một lượt. Trong gameplay, chỉ chuỗi xương tay phải nhận động tác này. |
| WalkForward | 33 | Bước tới, chân trụ dịch về phía sau so với thân |
| WalkBackward | 33 | Bước lùi, giữ nguyên chu kỳ Walk ban đầu |
| RunForward | 23 | Chạy tới, nâng gối và đánh tay |
| RunBackward | 23 | Chạy lùi, giữ nguyên chu kỳ Run ban đầu |
| Jump | 37 | Gameplay và màn hình xem dùng tư thế ở 45% clip. Va chạm quyết định lúc chuyển sang tư thế trên không và lúc trở về dáng đi. |
| Roll | 37 | Thu người, lộn trước, duỗi chân và lặp lại khi xem |

Hai clip tiến đảo thời gian của clip lùi tương ứng, gồm cả chuyển động hông, tay và nhịp đặt chân. Cả bốn clip giữ một hướng mặt. Trong Character, tên hiển thị có khoảng trắng, ví dụ **Walk backward**.

## Tiếp xúc và nét mặt

Trên model, khung vuông ở cổ tay hoặc cổ chân là điểm để di chuyển bằng **G**. Chọn vòng tròn ở lòng bàn tay hoặc bàn chân rồi nhấn **R** để xoay riêng bộ phận đó. Tab **Wayfarer** cũng có nút **Xoay bàn tay** và **Xoay bàn chân** để chỉnh góc theo từng trục. Khi nâng bàn chân bằng IK, đầu gối gập về phía trước và bàn chân giữ hướng. Kéo điểm hình thoi **Hướng gập** để chủ động đổi hướng đầu gối. **Alt+R** trên vòng tròn đưa góc xoay về ban đầu.

Mở **Wayfarer.blend** hoặc **Wayfarer-Parts.blend**. Cả hai mở ở Pose Mode với bảng **WAYFARER** ngay bên phải model. Bấm một điểm tròn trên bảng rồi nhấn **G** và kéo chuột. **HAND / FOOT** điều khiển tay chân, **GAZE** điều khiển hướng nhìn, **BROW** chỉnh mày, **BLINK** khép từng mắt và **JAW** mở miệng. Kéo điểm BLINK hoặc JAW xuống dưới. **L / R** tính theo bên trái và bên phải của nhân vật. Nhấn **Alt+G** để đưa một điểm về giữa. Với chi đã ghim qua tab Wayfarer, dùng **Trả chi về clip** để nhả ghim. Các vòng vàng trên người cho phép chọn và xoay đầu, ngực, hông.

Trong 3D Viewport, nhấn **N → Wayfarer** và chọn **Tay trái**, **Tay phải**, **Chân trái** hoặc **Chân phải**. Panel chuyển sang Pose Mode và đặt bộ điều khiển đúng tư thế ở khung hình hiện tại. Chỉnh X/Y/Z ở **Điểm đích**, hoặc kéo khung vuông bằng **G** để đặt bàn tay hay bàn chân. Chọn **Hướng gập** để kéo hình thoi điều hướng khuỷu tay hoặc đầu gối. **Mức IK** điều chỉnh mức bám điểm, **Trả chi về clip** trả riêng chi đang chọn về chuyển động gốc. Các nút **Hông**, **Ngực**, **Đầu** mở phần chỉnh xoay tương ứng.

Bộ điều khiển nằm trong cả hai file Blender. Trên máy khác, cài [wayfarer_pose.py](wayfarer_pose.py) bằng **Edit → Preferences → Add-ons → Install from Disk** để hiện panel. Các điểm trong Pose Mode tự kích hoạt IK khi kéo.

Trong game, bộ giải hai khớp chạy sau khi lấy pose. Nó lấy mẫu vùng bàn tay, bàn chân và ngón theo bề mặt sân tại vị trí thế giới. Chân đang nhấc và các clip trên không giữ quỹ đạo riêng. Ở tư thế ngồi, tay phải hướng tới đùi phải, tay trái chống đất. Runtime giữ chiều dài xương và giới hạn điểm với theo tầm tay/chân. Mục Expression cho phép chọn Neutral, Smile, Focused, Surprised, Sleepy hoặc xem một nhịp Blink. Mắt có nhịp chớp tự động, liếc nhẹ và bám hướng chuột.

## Xuất lại sau khi chỉnh

Để chỉ cập nhật GLB runtime từ bản blend đã chỉnh, chạy Blender với `-b art/player/Wayfarer.blend --python-exit-code 1 -P art/player/export_native.py`. Bộ xuất đổi mesh, rest pose và các kênh tịnh tiến từ centimet sang mét trong cùng hệ tọa độ.

File blend là bản chỉnh trực tiếp. Nếu dùng lại script sinh toàn bộ bên dưới, Blender sẽ ghi lại blend, atlas, ảnh chân dung, GLB và FBX. Hãy lưu bản chỉnh tay dưới tên khác trước khi tái tạo. Chạy từ thư mục gốc của dự án.

~~~powershell
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' -b --factory-startup --python-exit-code 1 -P art/player/build_player.py
~~~

[build_player.py](build_player.py) dựng mesh, UV, armature và xuất file. [paint.py](paint.py) vẽ từng ô atlas. [motion.py](motion.py) đặt pose và hiệu chỉnh độ cao theo đỉnh thấp nhất của mesh đã biến dạng. Nếu xuất FBX bằng tay, dùng đơn vị centimet, tắt Add Leaf Bones, xuất mesh kèm armature một lần và xuất từng action chỉ với armature. Quy trình nhập Unreal nằm trong [hướng dẫn UE5](../../unreal/README.md).

## Thư viện bộ phận

Mở [Wayfarer-Parts.blend](Wayfarer-Parts.blend) để chỉnh các bộ phận hình thể và trang phục. Mesh nhân vật runtime dùng bàn tay mitten và bàn chân boot không ngón; các xương digit rỗng vẫn có trong rig để giữ tương thích animation. Trong Outliner, mở **Wardrobe styles**. Các collection `Hair1…Hair13` chứa tóc, `Shirt1…Shirt3` chứa áo, `Trousers1…Trousers2` chứa quần và `Boots1…Boots2` chứa giày. Kính nằm trong `Glasses1…Glasses3`, áo choàng trong `Cape1…Cape3`. Bật biểu tượng màn hình của collection muốn chỉnh. Game nạp [wardrobe.glb](../../assets/models/wardrobe/wardrobe.glb) cho trang phục và [player.glb](../../assets/models/player.glb) cho cơ thể cùng bộ xương. Các mục tai, mắt, chân mày và miệng được chọn trong Appearance; tai có biến thể nhỏ, elf và quỷ. Hiện một collection theo kiểu khi chỉnh, chọn **Pose Position** trên Armature để xem bằng rig. Mỗi bộ áo choàng có lưới nghỉ với UV và nhóm đỉnh ghim vai. File chứa texture đã pack. Sau khi lưu thay đổi tóc, áo, quần, giày hoặc kính, chạy lệnh sau ở gốc dự án hoặc thư mục game đã giải nén. Lệnh xuất toàn bộ các kiểu ở tư thế nghỉ vào `assets/models/wardrobe/wardrobe.glb`. Giữ tên object và thuộc tính `attachment_bone` để game nhận đúng khớp và màu. Lưới vải rủ trong bộ sưu tập áo choàng là mẫu tham khảo cho bộ giải vải native.

~~~powershell
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' -b art/player/Wayfarer-Parts.blend --python-exit-code 1 -P art/player/export_wardrobe.py
~~~

 Dựng lại thư viện bằng `blender -b --python-exit-code 1 -P art/player/build_parts_template.py`.
