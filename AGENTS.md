# Ashen Wilds

## Quy tắc luôn áp dụng

Áp dụng cho mọi việc trong repo game này, trừ khi người dùng bỏ qua rõ ràng cho một yêu cầu cụ thể.

### 1. Không viết comment trong mã

Không viết comment trong mã nguồn C++, header, shader GLSL/HLSL, Python, Java, CMake, script PowerShell, file cấu hình hay bất kỳ định dạng nào có hỗ trợ comment.

Cấm tuyệt đối:
- Comment một dòng và comment khối (`//`, `/* ... */`, `#`, `--`, `;`, `<!-- ... -->`).
- Docstring và khối tài liệu (Doxygen, Python docstring, Javadoc).
- Dòng phân đoạn, ghi chú TODO/FIXME và mã bị comment lại.
- Chỉ thị tắt cảnh báo như `#pragma warning(disable…)`, `// NOLINT`, `noqa`, `type: ignore`. Sửa nguyên nhân gốc của cảnh báo thay vì tắt nó.

Dựa vào tên rõ ràng, hàm nhỏ tập trung và kiểu dữ liệu tường minh để mã tự giải thích. Trước khi kết thúc mỗi lần sửa hoặc sinh mã, kiểm tra lại để chắc không có comment mới.

### 2. Tự động humanizer cho chữ trong game và tài liệu

Khi viết, sửa hoặc xem lại bất kỳ chữ nào người đọc sẽ thấy, gồm chữ trong game (menu, nút, gợi ý, phụ đề, lời kể, thông báo chết, mô tả vật phẩm, thông báo lỗi), bản dịch English và Tiếng Việt, README, tài liệu trong `docs/`, changelog và mục trong tệp này, hãy đọc và áp dụng `.agents/skills/humanizer/SKILL.md` trước khi chốt nội dung. Nếu tệp đó chưa có, áp dụng trực tiếp các tiêu chí bên dưới.

Không chờ người dùng yêu cầu. Coi đây là lượt kiểm tra chất lượng tự động cho mọi nội dung viết trong repo.

Loại bỏ dấu hiệu văn AI: đối lập kiểu "không phải X mà là Y", câu chốt một dòng gây ấn tượng, câu mở dàn dựng, bộ ba ép buộc, lạm dụng gạch ngang dài, lời lẽ quảng cáo thổi phồng, từ vựng AI rập khuôn, nhãn in đậm trang trí và câu đệm kiểu chatbot. Giữ nguyên mọi dữ kiện và khớp giọng văn của game.

Đọc mục liên quan đến yêu cầu hiện tại, rồi mở các hàm được chỉ ra. Dùng `rg -n <tên hàm> src` để tìm nơi gọi. Thư mục `out/` chứa bản build và kết quả kiểm tra, còn `src/third_party/` chứa thư viện ngoài.

## Tìm mã theo công việc

| Công việc | Điểm bắt đầu |
| --- | --- |
| Sinh địa hình và nạp chunk khi di chuyển | `src/world/Overworld263.cpp` quản lý cache địa hình theo seed. `VoxelWorld::StreamAround` cập nhật vùng mô phỏng. `CaptureScenery` sao chụp dữ liệu thay đổi, worker gọi `Materialize` để dựng chỉ mục và mesh. |
| Sông, cao nguyên và đảo bay của world mới | `StreamPlanner.cpp` gọi StreamsReflowing. `Landscape.cpp` áp lòng sông và mặt nước vào voxel trong `Overworld263::State::generate`. `SkyIslands.cpp` quản lý đảo trên lục địa. |
| Dựng hình địa hình | Trong `src/render/RealmView.cpp`, `StreamMeshes` xử lý chunk gần khi chơi, `UpdateDistance` xử lý vùng nhìn xa. `landGeometry` và `waterGeometry` tạo mesh. `RealmGameplay.cpp` gọi chúng qua vòng cập nhật của game. |
| Bản đồ và dữ liệu khám phá | `src/render/WorldMap.cpp` xử lý tile và hiển thị. `VoxelWorld::Save` và `Restore` nằm trong `src/world/VoxelWorld.cpp`. |
| Rồng | `DragonBreeds` trong `src/world/VoxelWorld.h` là danh sách trong game. `src/world/Dragons.cpp` xử lý hành vi và đọc save. `src/render/DragonRenderer.cpp` dùng rig và skin trong `assets/models/mobs/dragon/`. |
| Player, vật phẩm và trạm chế tạo | `src/world/PlayerMotion.cpp`, `src/render/TravelerAnimator.cpp`, `src/render/HeldItemPose.h`, `src/ui/Workbench.cpp`. Nguồn Blender của người dùng nằm ở `D:\model characted`. |
| Chỉnh tư thế Player mới trong Blender | `D:\model characted\Player\blend\Player_Nam.blend` và `Player_Nu.blend` dùng chung rig từ `male\Male1.blend`. Bảng tư thế dùng add-on Wayfarer đã cài, mũi chỉnh bằng tay nắm NOSE trên bảng 3D. Đã mở cả hai file bằng Blender 5.3 với `--disable-autoexec`, kiểm tra bảng tư thế, IK tay chân, mắt, mí, mày, mũi, miệng và đổi dáng nam/nữ. |
| Vẽ da Player trong Blockbench | `D:\model characted\Player\blend\Player_Painted.bbmodel` dùng `Player_Skin_512.png` ở 512×512 trên lưới UV 128×128. Đã đối chiếu 102 mặt và alpha với nguồn. Trên atlas mới, hai hốc mắt nằm ở x=45–57 và 66–78, y=59–72 (tính từ 0 ở góc trên trái). Kiểm tra trên cả hai bản Blender cho thấy lòng trắng phủ đủ 174 pixel mỗi hốc. Mesh và xương mũi đã hạ 2 pixel, miệng 3 pixel theo ô mặt trước. |
| Tô viền và đối xứng hai bàn tay | Trên atlas Player, lật ngang mặt `south` của `BànTayTPhai` sang mặt `north` của `BànTayTrái`. Dùng viền mép trên tay phải cho bốn cạnh mỗi mặt ở đầu, cổ, thân và bàn tay. Cánh tay và chân (gồm bàn chân) chỉ có viền trên, dưới. Đã kiểm tra 288 cạnh trên 102 mặt UV, đối chiếu 297 pixel người dùng tô và xem render cả hai dáng. |
| Menu, setting và replay | `src/ui/TitleScreen.cpp`, `src/render/GraphicsSettings.h` và `.cpp`. `src/main.cpp` xử lý `--resume-replay`, `--time-replay` và ghi `frame-times.csv`. |
| Thanh kéo và nhận diện GPU | `src/ui/Preferences.cpp` tạo tab World settings. `HardwareFX` kiểm tra DXR 1.1 và NGX riêng trên adapter đang dùng. Mục thiếu hỗ trợ có `Option::disabled`. |
| Goblin và ragdoll | `src/world/Goblins.cpp` xử lý hành vi. `src/render/GoblinRenderer.cpp` và `GoblinRagdoll.cpp` xử lý render và vật lý khi chết. |
| Cá | `src/world/Fish.cpp` xử lý spawn và hành vi. `src/render/FishRenderer.cpp` xử lý render. Assets ở `assets/models/mobs/fish/`. |
| Âm thanh | `src/core/GameAudio.cpp` xử lý âm thanh chung. `src/core/SpatialAudio.cpp` và `SurroundDevice.cpp` xử lý âm thanh không gian 3D. |
| Hiệu ứng thời tiết và môi trường | `src/world/Weather.cpp`, `src/render/WeatherEffects.cpp`. Shader liên quan: `shaders/cloud.glsl`, `shaders/cloud_density.glsl`, `shaders/sky.fs`. |
| Hiệu ứng plasma rồng | `src/render/PlasmaEffects.cpp`. Shader: `shaders/composite.fs`. |
| Trạm rèn và lò nung | `src/render/ForgeEffects.cpp`, `src/world/KilnRecipes.h`, `src/ui/Workbench.cpp`. Assets ở `assets/models/items/workshop/`. |
| UI nhân vật và trang phục | `src/ui/DressingRoom.cpp`, `src/ui/SkinLibrary.cpp`, `src/ui/AppearanceEditors.cpp`. Core logic ở `src/core/Appearance.cpp`, `src/core/CharacterLibrary.cpp`. |
| Guild và chat | `src/ui/GuildUI.cpp`, `src/world/RealmChat.cpp`, `src/ui/ChatOverlay.cpp`. |
| Companion rồng (UI) | `src/ui/DragonCompanions.cpp`. |
| Bầu trời và hành tinh | `src/render/StarSystem.cpp`, `src/world/LunarOrbits.h`, `src/world/Atmosphere.h`. Shader: `shaders/sky.fs`. |
| Va chạm model | `src/world/ModelCollision.cpp`, `src/world/ModelCollisionData.inc`. Tool bake: `art/world/bake_collision.py`. |
| Discord Rich Presence | `src/core/DiscordPresence.cpp`. |
| Mod support | `src/core/ModRegistry.cpp`, `src/ui/ModScreen.cpp`. |
| Performance stats | `src/core/PerformanceStats.cpp`, `src/render/ReadingTimes.h`. |

## Quyết định cần giữ

- `RealmView::Landscape` lấy bán kính ngang từ player bằng số chunk đã chọn nhân 16. Replay trên world phẳng tăng từ 16 lên 1024 chunk rồi quay 180° tại chỗ. Giới hạn giữ ở 16.384 block trong khi các mesh tiếp tục nạp.
- Replay Sinh tồn đã kiểm tra cảnh ngã chết, chờ bấm Hồi sinh, hành trình trên ảnh `soul_descent.png` và lúc player lấy lại điều khiển ở điểm spawn.

- `BlockCarry` lấy tư thế đã lưu ở frame 1 của `Player_Nam - Copy.blend` để ghép thân trên khi cầm block. Đã đối chiếu vị trí và góc của tám khớp hai tay trong hai GLB với Blender; bài kiểm tra năm clip di chuyển xác nhận hông và chân vẫn theo dáng gốc.
- `TravelerAnimator` ghép tay cầm item và động tác đỡ lên chuyển động chân. `check_traveler_animation` đã đối chiếu hông, hai chân qua 5 clip trên cả hai GLB. Replay xác nhận hai tay cầm block và tâm khiên 16×16 xuất hiện khi giữ đỡ, biến mất khi nhả.
- Exporter ghi độ dịch chuyển mí khi nhắm từ Blender vào UV thứ hai và gắn toàn bộ mesh ngực nam vào `spine_02`. Replay Release đã chụp được mí đóng rồi mở và mặt ngực phẳng ở menu; trong world, cape bám ngang lưng trên theo atlas 512×512.
- Hai GLB Player dùng 26 clip chuyển động và tư thế BlockCarry xuất bằng `art/player/export_player_clips.py`. Replay Release xác nhận kiếm hiện thấp ở góc nhìn thứ nhất và tay ẩn khi chọn ô trống.
- Va chạm kiếm được kiểm tra tại `RealmView::ItemTouchesMob`. Trong replay 49 goblin, hai con giảm từ 32 còn 25 và 18 máu sau các nhát chém.

- SwordSlash1/2 trong thư mục One-Handed Sword dài 16 frame ở 24 fps. Ở cả hai clip, mũi kiếm hạ liên tục từ 1,442 m đến 0,979 m trong frame 1–5. Đã đo trên mesh mỗi 1/40 frame và đối chiếu chuyển động hai kiếm từ frame 5 đến 16 với bản trước. Kiếm trái quét gần ngang về sau đến frame 11 rồi tay co lên cao ở 16; dáng cuối dùng để mở cú kế tiếp. Đã đo cổ tay, chuôi và mũi kiếm mỗi ¼ frame. Đã chỉnh đoạn quét 6–11 và đối chiếu cả hai điểm nối sau khi cân lại hai bên.

- Trong nimation/controll/One-Handed Sword, UnarmedGuardLeft và UnarmedGuardRight là hai tư thế đỡ tay không cố định. Bản phải đối xứng theo tư thế người dùng lưu trong UnarmedGuardLeft.blend. Đã mở lại và đối chiếu vị trí, góc xoay của 23 xương thân, đầu và tay chân. Đã mở lại hai file và kiểm tra tay không xuyên đầu. Tay còn lại hạ thấp, khuỷu hơi gập. Xem bốn góc trong UnarmedGuard_Views.png.

- `SwordGuardLeft` lấy đối xứng từ tư thế người dùng lưu trong `SwordGuardRight`. Đã mở lại bản trái, đối chiếu vị trí hai cổ tay, vai, ngực và hướng kiếm với bản phải; ảnh bốn góc ở `Guard_Views.png`.

- `SwordGuardDual`, `SwordGuardLeft`, `SwordGuardRight` là ba tư thế đỡ giữ cố định bằng một key. Đã mở lại, xem chính diện, hai bên và từ trên. Ở thế đôi, hai mesh kiếm cách nhau khoảng 7,7 cm và bàn tay trái cách đầu ít nhất 22,8 cm; ở hai thế đơn, tay đối diện để trống.

- `One-Handed Sword/SwordCrouchWalk.blend` ghép bước khom với dáng cầm kiếm của `SwordCrouch.blend`, dài 32 frame ở 24 fps. Đã kiểm tra hai tay đánh ngược nhịp chân, cổ tay di chuyển trước–sau khoảng 4,8–6,6 cm, hai mũi kiếm chúc xuống và vòng bước khớp ở điểm nối.

- `SwordIdle` và `SwordCrouch` dùng frame 1 người dùng đã chỉnh làm gốc cho vòng thở. Idle cập nhật cánh tay và bàn tay hai bên, khom cập nhật cánh tay và cẳng tay hai bên. Đã mở lại từng file, đối chiếu tư thế và hai kiếm ở frame 1 và tại điểm nối frame 61 với mẫu đã lưu.

- Trong `Player_Sword.blend` và `SwordSlash1/2.blend`, `forearm.L/R` gập duỗi theo X local, khóa Y/Z bằng khóa kênh và Limit Rotation. Đã mở lại cả ba file, thử xoay lệch trục và quá giới hạn ở hai khuỷu, rồi đối chiếu hai kiếm với bản trước tại từng frame.

- Trong `One-Handed Sword`, giữ hai file nguồn Player và hai clip chém. `SwordIdle` và `SwordCrouch` dựng lại từ `Player_Sword.blend`, mỗi vòng thở 60 frame ở 24 fps. Đã mở lại kiểm tra khóa khuỷu và điểm nối của hai kiếm; hông ở tư thế khom thấp hơn idle khoảng 16,6 cm. Các file Blender đỡ đòn, chạy và Sword_Strike cũ đã được chuyển vào Thùng rác.
- `SwordSlash1/2` dài 16 frame ở 24 fps. Từ frame 11 đến 16, bàn tay trước và kiếm giữ vị trí, hướng của frame 11 trong khi tay sau thu về. Đã kiểm tra mỗi ¼ frame và đối chiếu hai kiếm ở hai điểm đổi tay; GIF chung bỏ frame trùng tại các điểm nối.

- Trong `animation/controll/One-Handed Sword/Player_Sword.blend`, hai cube riêng `trai` và `phai` gắn với `hand.L/R`, tâm xoay ở giữa cube và +Y dọc lưỡi kiếm. Hai kiếm có mesh riêng và dùng texture nhúng cùng UV từ FBX. Đã mở lại ở Object Mode, chọn từng vật và thử xoay từng cube để kiểm tra kiếm bên kia đứng yên.

- Animation Blender của Player nằm ở `D:\model characted\Player\blend\animation`. Idle, Walk và Run chạy tại chỗ ở 24 fps, dài 96, 28 và 18 frame. Walk lấy dáng mẫu từ bản nam, Run từ bản nữ và tắt `chest_spring` trong file clip. Đã đối chiếu góc thân, cả tay và chân ở bước mẫu và bước đối xứng; hai clip chỉ chỉnh độ cao gốc và góc chân quanh lúc tiếp đất. Hông frame 7 ngang frame 3 (Walk 81,90 cm, Run 80,62 cm), khoảng lên xuống toàn vòng lần lượt là 1,95 và 2,06 cm.

- Trong thư mục animation, RunJump1/2 dùng hai dáng chạy nhảy đối xứng ở frame 17. CrouchIdle và CrouchWalk có nhịp thở. Break1/2 và Place1/2 chỉ key từ `spine_01` trở lên. Ở frame 13, Break1 khớp dáng trong `Player_Nam - break block.blend` với tay trái đấm, Break2 đối xứng với tay phải đấm. Đã kiểm tra tay còn lại giữ nguyên góc gập suốt cú đấm và hai chân đứng yên.
- Ba vòng bơi mới trên rig nam chạy ở 24 fps. SwimFreestyle dài 32 frame, SwimBreaststroke 56 và SwimIdle 72. Đã mở lại từng file, kiểm tra vị trí khớp ở điểm nối vòng, hai tay luân phiên khi bơi sải và đồng thời khi bơi ếch.
- `animation/Jump.blend` gộp bật lên, dáng trên không và tiếp đất trong một action 37 frame. Đã đối chiếu dáng ở frame 19 với `Player_Nam - nhay.blend` và kiểm tra mỗi ¼ frame: xương gốc giữ thẳng, chỉ dịch theo trục Z, bàn chân chạm sàn trở lại ở frame 30.
- Trong `SwimBreaststroke.blend`, chân thu sát rồi mở theo dáng người dùng lưu ở frame 43 trước khi đạp và khép lại. Đã đối chiếu các xương chân với mẫu tại frame 43 và kiểm tra giao nhau giữa mesh đùi, cẳng chân và bàn chân hai bên mỗi ¼ frame qua cả vòng, kể cả điểm nối.

- Hai FBX Player mới có 20 cube cho nam, 22 cho nữ. Trong Blender, `Tai.L/R` gắn vào `head`; đã thử xoay đầu và đối chiếu từng góc UV với FBX. Mỗi atlas thêm 1.216 pixel ở hai tai. Khối `Tóc` dùng chung UV với mặt và được ẩn trong bản Blender và Blockbench đã tô.

- `Player_Nu.blend` dùng `Player_Female_Skin_512.png`. Hông, bụng và ngực lấy trực tiếp từ `Player_female.fbx`, lần lượt gắn với `hips_lower`, `spine_01` và `spine_02`; hai cube ngực riêng dùng chung sáu ô UV 16×16 và gắn với `breast.L/R`. Đã đối chiếu hình học sau rig và UV của đủ 22 phần với FBX ở tư thế nghỉ, hông rộng 0,463125 m.

- Trong hai file Blender Player, `Mí mắt.L/R` dùng màu da ngay trên hốc, đặt cách mặt da 0,05 mm về phía trước. Viền mí nhắm có RGB trung vị (62, 50, 52) trên render của cả hai dáng, mẫu người dùng là (63, 50, 52). Đã thử chớp tay và tự động, đủ 174 pixel mỗi hốc khi nhắm kín. Ảnh đối chiếu ở `D:\model characted\Player\blend\Player_Blink_Preview.png`.

- Khi tạo hoặc tải world, `WorldScreens.cpp` vẽ chung `assets/ui/creative_landscape.png`. World Sinh tồn và Phiêu lưu mới phát ba đoạn lời kể kèm phụ đề sau khi dựng xong địa hình. Đã kiểm tra bằng replay cả ba chế độ và tải thành công bản sao save Sinh tồn `gsd`.

- `Batch::FoliageCard` trong `RealmView.cpp` chia thêm tam giác cho cỏ và lá. `plant_wind.glsl` tăng độ uốn từ mép bám ra ngọn, dùng cùng phép biến dạng cho địa hình và bóng. Replay 1280×720 đã chạy qua luống cỏ, hoa và dương xỉ.
- World settings lưu `treeFelling` (0 từng block, mặc định; 1 cây đổ; 2 rơi vật phẩm dần). Có thể chặt ở bất kỳ độ cao nào trên thân cây còn tán. `RealmGameplay.cpp` chọn hướng đổ ngẫu nhiên quanh cây. `TreeFelling.cpp` đánh dấu thân còn lại trong `stumpCells` để lần sau phá từng block. Bài `check_world <thư-mục-tạm> trees` đã qua với vết chặt ở ngọn, gốc cao còn nhánh lá sau mở save, vật phẩm và va chạm trên dốc.
- `GameAudio.cpp` dùng lại `assets/audio/weather/rain.wav`. Replay Release ghi nhận nạp thành công và nội dung tệp khớp bản Git `7f2ed84`.

- `TitleScreen::DrawPage` vẽ lớp fade sau giao diện Cài đặt. Replay từ menu chính đã xác nhận màn Cài đặt sáng dần khi mở và menu chính sáng dần khi quay lại bằng Esc.

- Menu chính vẽ khung Early Access phía trên phiên bản trong `TitleScreen::DrawPage`. Replay menu 1280×720 chụp cách nhau 300 frame đã xác nhận ảnh `creative_landscape.png`, ba nền trong `assets/ui/ally_access/` và vòng lặp trở về ảnh đầu.
- Màn title dùng `assets/ui/ally_access/ally_access_02.png`; player đổ bóng mềm theo hướng mặt trăng qua shadow mask riêng, ghép lên ảnh nền trong `TitleScene.cpp`, `terrain.fs` và `composite.fs`. Ánh sáng player phối hướng trăng với bốn đèn cảnh; shader da giảm ám xám trong `terrain.fs`.
- Đã build 34 shader Direct3D stage và ứng dụng Release thành công. Replay 1280×720 với shadows 3, bloom 2 chụp được title có bóng; lượt replay thử kết thúc mã 4 vì kịch bản dừng sau ảnh chụp mà chưa gửi lệnh thoát.
- Ảnh trong khung Early Access được nạp kèm mipmap và `TEXTURE_FILTER_TRILINEAR` để thu nhỏ vẫn giữ chi tiết.

- Có 14 mục trong danh sách rồng đang dùng. Hotburple, Rumblehorn, Changewing và Thunderdrum đã rút theo yêu cầu của người dùng. File Blender ở `D:\model characted\mob\dragon` dành cho người dùng tự làm model và texture. Khi đọc save cũ, bỏ mã loài 14–17, mã tổ 17–20 và mã vật phẩm 1293–1300. Giữ mã tổ 14–16 cho Speed Stinger. Đã kiểm tra bằng cách mở và lưu lại một world thử có cả mã cũ và mã còn dùng.
- Âm thanh surround dùng `SurroundDevice` wrap trên thiết bị thật. `SpatialAudio` tính vị trí 3D rồi feed vào `GameAudio`. Assets mới: `assets/audio/forge_hammer.wav`, `kiln_fire.wav`, `kiln_ignite.wav`.
- Fish là mob mới, chưa có trong save cũ. Spawn logic nằm hoàn toàn trong `Fish.cpp`.
- Shader mới thêm: `cloud_density.glsl`, `plant_wind.glsl`, `smoke_layer.fs`, `ui_blur.fs` — chưa được test đầy đủ trên hardware cũ.
- Dự án launcher riêng ở `D:\dev\AshenWildLauncherPad` đã tạm dừng.
- Khi di chuyển, worker dựng mesh từ bản chụp chunk. Luồng render nhận kết quả còn đúng vị trí và đưa mesh lên GPU. `TerrainDetail` trong `RealmView.h` điều khiển chi tiết hang, mặt đất và tán cây theo khoảng cách. Việc đào, đặt block và chặt cây vẫn cần cập nhật hình ngay.
- Bản chạy chính là `out/win64-058/Release/AshenWilds.exe`. Đặt build thử và replay vào thư mục tạm riêng. Dọn các bản exe thử do mình tạo sau khi kiểm tra.
- Từ 06/12/2026, `viewDistance` trong mã là số chunk thật. Save ghi `viewDistanceChunks`, còn khóa `viewDistance` cũ được đổi từ chỉ số qua `LegacyViewChunks`. Thanh kéo ở World settings, mặc định tối đa 1024. Giới hạn tăng lên 2048 với GPU từ 12 GiB VRAM riêng, 4096 từ 20 GiB. Đây là quy tắc cấp giới hạn theo VRAM.
- `RealmView::UpdateDistance` ưu tiên các chunk trước camera. Khi thả thanh View distance, `RestartViewDistance` giữ mesh và công việc còn nằm trong cả hai bán kính. `UpdateHorizon` phụ trách vùng ngoài 40 chunk.
- Preset đảo bay riêng dùng đáy khối thật khi dựng horizon, không kéo thành cột xuống đáy world.
- `bakeColumnHorizon` dựng cột LOD nhiều lớp và AO ở góc mặt. Trong ảnh kiểm tra GPU 48 chunk, vùng ngoài 640 block có 7.295 điểm ảnh nhận bóng địa hình và 6.768 điểm ảnh có AO. Khi mở lại cùng save ở 48 chunk, log `HORIZON CACHE` ghi nhận đọc 12 section từ đĩa.
- `TitleScene::RenderView` tính khoảng sương ngoài trời theo khoảng cách ngang, bán kính chunk, thời tiết và độ cao. Khi tắt fog, thời tiết vẫn giữ dải chuyển tiếp ở mép vùng đã tải.
- `Overworld263::State::biomesAt` dùng lại dữ liệu biome 3×3 giữa các worker. So với bản cũ trên 144 chunk seed 95431, checksum toàn bộ block và tên biome trùng nhau. `PrepareNeighborhood` ưu tiên chunk trung tâm.
- Người dùng cho biết đã được tác giả cấp phép sử dụng ba mod trong Downloads. `StreamPlanner` gọi `RiverEngine` của StreamsReflowing qua thư viện native. `tools/streams/AshenStreams.java` cấu hình preset MEDIUM với vùng 768 block cho world mới.
- `VoxelWorld::Flow` xét tối đa 512 ô nước mỗi nhịp. `SetWater` chỉ yêu cầu dựng lại mesh đất khi nước làm đổi loại block hiển thị. Trong save thử có kênh qua x=31→32, ô bên kia nhận 8 đơn vị nước ngay nhịp đầu sau khi mở lại. Mesh nước ở ranh giới được đánh dấu cập nhật.
- World mới ghi `ASHEN_WORLD_10` với `Recipe::landscape=5`. `Overworld263::State::streamSurvey` lấy cao độ địa hình thực từ `solidHeight` cho bộ lập mạng sông. `FitStreamToSurface` và `RasterStreams` áp mặt nước, lòng sông và bờ vào voxel. World phiên bản 1–9 tiếp tục dùng bộ sinh tương ứng.
- Kiểm tra seed 49507949309300, vùng 640×640 block từ (−1216, −784), có 22.362 cột nước do bộ lập mạng tạo. Cả 22.362 cột đều có block nước tại mặt nước dự kiến. Các kiểm tra 12 cửa ra biển của seed 95431 trước đây dùng bộ lưu vực `RiverBasin` của world phiên bản 6.
- Kiểm tra 06/12/2026 đã qua chuyển cấu hình cũ, lưu/đọc các mốc 2–4096, replay kéo đến 1024 và bật DLSS Quality trên RTX 2060. Replay 1024 với `--settled --frames 240 --world-time 194` đã nạp xong vùng ban đầu, bay 74 block và thoát bình thường, đạt 47,4 FPS trung bình, khung lâu nhất 168 ms. Phần nạp đầu ở khoảng nhìn lớn cần thời gian.

## Build và đo

`check_world <thư-mục-tạm> water-seam` kiểm tra dòng nước qua ranh giới chunk. Sau khi phá vách tại x=32, hai ô trong máng kín nhận mỗi ô một nửa lượng nước ban đầu. Trong `RealmView.cpp`, hai ô nước hở dùng chung cao độ ở cạnh tiếp giáp khi dựng mesh.

Từ PowerShell ở gốc dự án, bản Release dùng cấu hình Visual Studio hiện có trên máy này.

```powershell
$msbuild = 'C:/Program Files/Microsoft Visual Studio/18/Community/MSBuild/Current/Bin/MSBuild.exe'
foreach ($target in 'overworld_263', 'ashen_direct_renderer', 'ashen_direct_shaders', 'AshenWilds') {
    & $msbuild "out/win64-058/$target.vcxproj" /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m:6
    if ($LASTEXITCODE) { break }
}
Copy-Item out/win64-058/direct-shaders/*.cso -Destination out/win64-058/Release/shaders/direct -Force
python tools/benchmark_chunk_travel.py out/win64-058/Release/AshenWilds.exe --landscape streams --chunks 32 --output "$env:TEMP/ashen-chunk-bench"
```

Bài đo tạo save riêng, bay bằng input thật và kiểm tra quãng đường từ save cuối. Dùng `--settled` để chờ tải đủ, `--chunks 40` để đo xa hơn, `--diagonal` để bay chéo hoặc `--terrain flat` để đối chứng. Đặt ngưỡng bằng `--max-p95-ms` và `--max-p99-ms`. Khi so sánh, giữ cùng seed, giờ bắt đầu (`--world-time`), quãng đường và preset. Log và CSV nằm trong thư mục kết quả của từng lượt.

Dùng `--landscape streams` cho world phiên bản 10, `--landscape highlands` cho phiên bản 6 và `--landscape classic` cho phiên bản 5. `--terrain sky` kiểm tra preset đảo bay riêng. `--seed`, `--position X Y Z`, `--yaw`, `--pitch` chọn cảnh. `--clear-view` tắt sương và mây để kiểm tra hình học. `--snapshot-start` chụp đầu lượt và có thể làm tăng thời gian khung hình.

Mốc 05/12/2026, i3-13100F và RTX 2060, 1280×720, seed 95431. Mỗi lượt bay thẳng 188 block trong 600 khung hình.

| Lượt bay | FPS trung bình | P95 (ms) | Khung trên 33,33 ms |
| --- | ---: | ---: | ---: |
| 32 chunk, đang nạp, trước tối ưu | 30,0 | 89,8 | 188 |
| 32 chunk, đang nạp, sau tối ưu | 59,1 | 31,2 | 15 |
| 40 chunk, đang nạp, sau tối ưu | 57,2 | 31,4 | 22 |
| 32 chunk, đã nạp đủ vùng ban đầu | 48,2 | 34,2 | 37 |
| 40 chunk, đã nạp đủ vùng ban đầu | 41,8 | 38,3 | 85 |

Lượt đang nạp dùng `--world-time 110`. Lượt đã nạp đủ dùng `--settled --world-time 194` để bắt đầu bay khi trời quang. So sánh các lượt có cùng điều kiện.

Mốc địa hình mới 06/12/2026, `--landscape highlands --chunks 32 --frames 600 --world-time 110` bay 188,2 block khi đang tải, đạt 58,2 FPS, P95 34,04 ms, P99 40,90 ms, khung lâu nhất 57,45 ms, upload lâu nhất 13,03 ms. Lượt 64 chunk đã tải đủ và tắt sương/mây đạt 56,8 FPS, preset đảo bay riêng đạt 64,8 FPS. Hai lượt 64 có chụp đầu lượt nên đỉnh thời gian khung gồm chi phí chụp ảnh. Đã xem ảnh thác nước, đảo bay và địa hình xa. Save thử cũ vẫn ghi phiên bản 5, save mới ghi phiên bản 6.

Sau thử nghiệm hàng đợi nước giới hạn, cùng replay 32 chunk đạt 60,6 FPS, P95 29,63 ms, P99 34,85 ms, tối đa 55,23 ms. Replay chỉ xác nhận game chạy và đo hiệu năng, chưa xác nhận trực quan nước tự chảy ở vị trí lỗi.

Replay 06/12 với `--turn-test` kiểm tra quay 180° đứng yên và đếm cột đã lên GPU trong góc nhìn. `--reload-from 12 --chunks 32` và 64→16 đều khởi tạo lại một lượt, rìa không co. Với 32 chunk, highlands seed 95431, warmup 1800 frame, vùng 8/16/32 chunk đủ sau 0,02/0,32/18,20 giây. Lượt bay 600 frame ở thời điểm 110 đạt 51,2 FPS, P95 34,58 ms.

## Cập nhật tệp này

Sau một thay đổi đã kiểm tra, cập nhật mục liên quan bằng một đến ba dòng về hành vi mới, vị trí mã và cách kiểm tra lại. Thay nội dung đã lỗi thời tại chỗ. Chỉ ghi kết quả đã quan sát, phân biệt với phần còn chờ kiểm tra.
