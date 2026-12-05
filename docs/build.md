# Dựng bản native trên Windows

Chạy các bài kiểm tra native bằng `python tools/run_windows_check.py check_ik assets/models/player.glb` hoặc `python tools/run_windows_check.py check_world out/qa-realm-unit`. Lệnh tự dọn tệp EXE kiểm thử sau khi chạy. Các replay giao diện dùng trực tiếp `Release/AshenWilds.exe`.

## Tùy chọn GPU cho bản x64

Bản Windows dùng một thiết bị Direct3D 12 cho cửa sổ, địa hình, giao diện, DLSS và DXR. Phần vẽ raster dùng D3D11On12 trên hàng đợi đồ họa của thiết bị này. Khi build, CMake dùng Python 3, glslang, SPIRV-Cross và FXC trong Windows SDK để tạo bytecode ở `shaders/direct/`. CMake tải hai công cụ Khronos khi chưa tìm thấy chúng. Bản phân phối chỉ cần bytecode.

CMake dò `dxc.exe` trong Windows SDK để biên dịch `shaders/contact.hlsl` thành compute shader SM 6.5. Có thể chọn trình biên dịch qua `ASHEN_DXC`. Biến `ASHEN_NGX_ROOT` trỏ tới thư mục chứa `Include/nvsdk_ngx.h`, `Lib/x64/nvsdk_ngx_s.lib` và `LICENSE.txt`. Biến `ASHEN_DLSS_DLL` trỏ tới DLL Super Resolution sản xuất. Giá trị mặc định dùng bộ NGX có sẵn trong dự án. Khi đóng gói bản DLSS, giữ `nvngx_dlss.dll` và `NVIDIA-NGX-LICENSE.txt` cạnh EXE. [NVIDIA DLSS SDK](https://github.com/NVIDIA/DLSS)

Sau khi chạy `tests/check_world_flow.py`, dùng thư mục `voyage` của replay làm hồ sơ mẫu. Chạy `python tests/check_hardware_passage.py hardware EXE PROFILE OUTPUT` trên GPU hỗ trợ cả hai tính năng để kiểm tra ba mức DLSS và bóng DXR trong title và world. Thay `hardware` bằng `wounds` hoặc `passage` để kiểm tra nhịp viền đỏ, ngã ragdoll, hồi sinh và túi đồ. Mỗi bài dùng bản lưu riêng trong thư mục OUTPUT.

Chạy `python tests/check_fieldplay.py EXE PROFILE OUTPUT` để kiểm tra việc ngắm và thu hoạch hoa, hai chế độ góc nhìn thứ nhất, thao tác trên bản đồ và việc nạp các luồng âm thanh.

`python tests/check_mining.py EXE PROFILE OUTPUT` chạy chuỗi ngắt đập, phá đá, lưu và mở lại vật phẩm, ngắm để xem hình quay, nhặt bằng cách bước tới rồi đặt gỗ thay hoa. `python tests/check_cartography.py EXE PROFILE OUTPUT` so sánh vùng render ở hai tầm nhìn và kích thước khung bản đồ qua nhiều mức zoom. Cả hai dùng world và nhân vật thử trong OUTPUT.

## Biên dịch

Cần MSVC với workload **Desktop development with C++**, Windows SDK và CMake 3.21 trở lên. Mở Developer PowerShell của Visual Studio để dùng CMake đi kèm. Lần cấu hình đầu sẽ tải mã nguồn raylib 5.5 và kiểm tra SHA-256. Dự án đã build bằng Visual Studio 2026 Community, Windows SDK 10.0.26100 và cấu hình Release x64.

~~~powershell
cmake -S . -B out/win64-058 -A x64
cmake --build out/win64-058 --config Release --parallel
.\out\win64-058\Release\AshenWilds.exe
~~~

Trên máy phát triển ngoại tuyến, truyền thêm `"-DFETCHCONTENT_SOURCE_DIR_RAYLIB=D:/deps/raylib-5.5"` vào bước cấu hình, dùng đường dẫn đến mã nguồn raylib đã giải nén. CMake cập nhật assets, shaders, mods và giấy phép cạnh file chạy. Bộ cài Unreal, Blender và Python chỉ phục vụ các quy trình tác giả tương ứng. Bản game đóng gói dùng thư viện C/C++ runtime tĩnh.

## Kiểm thử bằng cửa sổ game thật

Từ thư mục dự án, chạy lệnh sau. Bài test dùng cùng luồng input, animation, vẽ GPU và nút Quit như khi chơi. Các sự kiện bàn phím có số khung cố định, F9 đọc framebuffer thành PNG.

~~~powershell
$p = Start-Process -Wait -PassThru -FilePath .\out\win64-058\Release\AshenWilds.exe -ArgumentList '--replay tests/title.rae out/qa'
$p.ExitCode
~~~

Mã thoát 0 báo replay đã tới cuối và ghi được ảnh. Fixture ở `tests/title.rae` kiểm tra splash, nhập tên tiếng Việt, 17 clip, năm biểu cảm, chớp mắt, hướng nhìn, Mods, Settings và nút Quit. Có 54 ảnh, thứ tự ghi ở dòng đầu của fixture. Frame-02 là hộp đặt tên, frame-05 là title, frame-16 là nằm sấp và frame-20 là ngồi. Để kiểm tra lần mở lại, chép `character.name` và `appearance.cfg` từ thư mục ảnh sang thư mục kiểm tra khác và chạy `--resume-replay tests/profile-resume.rae <thư-mục-đó>`. Fixture đổi tên qua F2 rồi lưu lại. Replay sử dụng hồ sơ riêng với tên UTF-8. Bản Windows bình thường lưu tên trong `%LOCALAPPDATA%/AshenWilds/character.name`.

Kiểm tra rig, tiếp xúc của các clip, vòng lặp và bốn đích IK bằng `blender -b art/player/Wayfarer.blend --python-exit-code 1 -P tests/check_player.py`.

Bài test IK của bản C++ dùng cùng GLB và bộ giải tiếp xúc với game. Chạy `cmake --build out/win64-058 --config Release --target check_ik`, rồi chạy `.\\out\\win64-058\\tests\\Release\\check_ik.exe assets/models/player.glb`. Test đặt một chân trên bậc 4 cm, kiểm tra độ dài xương, lòng bàn tay khi ngồi/nằm sấp và tư thế trên không.

Khi chạy thường, game đọc và ghi `graphics.cfg` cạnh executable cho màn hình, hiệu năng, hiệu ứng và camera. Bộ đọc chuyển sáu giá trị từ bản cấu hình cũ sang các tùy chọn tương ứng. Replay dùng mặc định riêng.

Với Python có Pillow, chạy `python tests/check_bloom.py out/win64-058/Release/AshenWilds.exe out/qa-bloom` để so sánh bốn mức bloom. Bài thử dùng menu thật và chụp bệ lửa ở cùng khung hình. Phép đo lấy vùng cách mép nguồn sáng 10–22 pixel ở 1280 × 720.

Chạy `python tests/check_texture_quality.py out/win64-058/Release/AshenWilds.exe out/qa-textures` để so sánh bốn mức trên cùng một mảng sân đá. Bài test đo độ tương phản và độ trùng khớp của các cạnh hoa văn. `check_ik` đo tiếp xúc đế chân và khoảng cách từ khớp gối đến sàn ở mọi khung hình của Crouch và CrouchWalk.

Kiểm tra toàn bộ model khối bằng `blender -b --python-exit-code 1 -P tests/check_block_models.py`. Có thể thêm `-- <thư-mục-assets-đã-giải-nén>` để kiểm tra bản phân phối. Bài test mở từng GLB trong Blender, kiểm tra điểm đặt đáy, diện tích mặt, UV0 và kích thước từng PNG vật liệu.

Chạy thêm `--replay tests/appearance.rae <thư-mục-ảnh>` để thử tạo nhân vật, đổi kiểu, nhuộm và xem vải khi chạy. Sau đó chép hai file hồ sơ vừa tạo vào một thư mục trống và chạy `--resume-replay tests/appearance-resume.rae <thư-mục-đó>` để thử mở lại, chỉnh bằng chuột, hủy và lưu. [Trang phục và rig](../assets/models/wardrobe/README.md)

Chạy `python tests/check_cape_art.py out/win64-058/Release/AshenWilds.exe out/qa-cape-art` để thử màu HEX, nhập ảnh PNG và TIFF, xếp lớp, kéo hình và mở lại hồ sơ sau khi gỡ ảnh nguồn thử nghiệm. Bài test tạo ảnh riêng trong thư mục đầu ra.

Dùng `cmake --build out/win64-058 --config Release --target check_turn_physics` rồi chạy `out/win64-058/tests/Release/check_turn_physics.exe` từ gốc dự án. Bài thử giữ camera và pose cố định, so sánh ảnh của bốn kiểu tóc và ba kiểu áo choàng khi đổi hướng và khi đã ổn định.

Chạy `python tests/check_skin_library.py out/win64-058/Release/AshenWilds.exe out/qa-library` để kiểm tra ô chọn model, đổi thông tin nhân vật, nhiều skin, mở lại hồ sơ và các nút về title.

Chạy `python tests/check_preferences.py out/win64-058/Release/AshenWilds.exe out/qa-preferences` để thử chọn giới tính, tóc, đổi ngôn ngữ, vùng chết và gán lại điều khiển bằng sự kiện raylib. Bài test dùng sự kiện tay cầm mô phỏng. `check_turn_physics` còn lấy mẫu đỉnh tóc thực tế trên GPU, đỉnh và tâm tam giác vải trong 17 clip.

## Kiểm thử thế giới

Build thêm target `check_world` và chạy `out/win64-058/tests/Release/check_world.exe out/qa-realm-unit`. Bài thử kiểm tra seed, vùng sinh thái, tầng địa chất, biên ±300, nước chảy và bảo toàn thể tích khi phá/đặt khối.

Để tái hiện ánh sáng hang sau khi phá block, dùng tệp `underground.realm` do `check_world.exe` tạo: `python tests/check_cave_mining.py <AshenWilds.exe> <hồ-sơ-có-character.name-appearance.cfg-character-library.cfg> out/qa-realm-unit/underground.realm out/qa-cave-mining`. Replay đào block thật trong khoang sâu, lưu ảnh trước/sau và xác nhận mặt vừa lộ vẫn tối khi không có nguồn sáng.

Dùng `python tests/check_world_flow.py out/win64-058/Release/AshenWilds.exe out/qa-world` để chạy luồng từ title qua cảnh khởi nguyên đến lúc lưu và mở lại thế giới. Sau đó chạy `python tests/check_world_modes.py out/win64-058/Release/AshenWilds.exe out/qa-world/voyage out/qa-world-modes 0` và lặp với đối số cuối 1, 2 để kiểm tra thu thập khối bằng tay cầm mô phỏng, thêm nước và hoàn thành nhiệm vụ tiếng Việt. Các replay chẩn đoán nhận một thư mục hồ sơ thử nghiệm riêng.

Chạy `python tests/check_world_graphics.py <AshenWilds.exe> out/qa-world/voyage out/qa-world-bloom` sau bài kiểm tra tạo thế giới. Bài thử bật/tắt bloom bằng menu, so sánh hai ảnh cùng camera trong gameplay, mở save cũ và kiểm tra ô vật phẩm đã chọn sau khi lưu.

Dùng `python tests/capture_gameplay.py` để thử lại toàn bộ luồng tạo world, túi, camera, dấu chân, nước và ánh sáng. Các hồ sơ thử nằm trong thư mục tạm. Khi các bài kiểm tra qua hết, ảnh trong `out/screenshots/` được thay theo tên tính năng.

## Đóng gói

Chạy `python tools/package_windows.py out/AshenWilds-0.5.7-Windows-x64` để tạo ZIP từ thư mục phát hành đã chuẩn bị. Script bỏ qua các tệp có tên bắt đầu bằng `README` ở mọi cấp thư mục, kể cả khi viết thường, và các tài liệu Markdown ở gốc. Giấy phép và tệp ghi công đi kèm bản phân phối.

Giữ `AshenWilds.exe`, `assets/`, `mods/`, `shaders/` và `raylib-LICENSE.txt` trong cùng thư mục khi phân phối. Icon đa cỡ nằm trong tài nguyên Windows của executable. Bản chạy yêu cầu driver hỗ trợ Direct3D 12 ở feature level 11.0 trở lên. Nếu game thiếu model hoặc shader, kiểm tra cấu trúc thư mục sau khi giải nén.

Chạy `check_traveler_animation.exe assets/models/player.glb` để kiểm tra khoảng cách cổ tay–khuỷu, chuyển clip giữa chừng và lớp động tác tay. `tests/capture_gameplay.py` cũng chạy cảnh bơi và thử nhấp trái/phải trong game, đối chiếu khối đã đặt và số vật phẩm với tệp lưu.

## Kiểm tra bản 0.5.3

Chạy `python tests/check_tree_links.py` để kiểm tra tiết diện vuông của từng đầu nối trên GLB. `check_world.exe <thư-mục-tạm>` kiểm tra bộ sinh cây và việc đọc lại save. `check_traveler_animation.exe assets/models/player.glb` kiểm tra tư thế trên không và khung đầu tiên khi tiếp đất.

Sau khi chạy `tests/check_world_flow.py`, dùng thư mục hồ sơ `voyage` mà bài thử đã tạo. Ba bài `tests/check_world_gallery.py`, `tests/check_cartography.py` và `tests/check_timber_scene.py` cùng nhận ba đối số lần lượt là file EXE, hồ sơ mẫu và thư mục kết quả tạm. Chúng chạy game để kiểm tra ảnh của từng world, thao tác xóa, zoom, kéo và đưa bản đồ về tâm, tầm nhìn 32 chunk và các đoạn cành, rễ đã đặt.

`tests/check_view_streaming.py` nhận cùng ba đối số. Replay đi qua biên chunk ở các mức 8, 24 và 32, kiểm tra số chunk đưa lên GPU và thời gian tải mesh. Bài đối chiếu trong `check_world` so từng block giữa dữ liệu dựng cảnh và vùng mô phỏng.

## Discord Rich Presence trên Windows x64

Giải nén Discord Social SDK cho C++ và truyền đường dẫn thư mục chứa include, lib và bin cho CMake qua -DASHEN_DISCORD_SDK_ROOT="đường/dẫn/discord_social_sdk". Bản đã kiểm thử dùng SDK 1.11.24259. Khi liên kết game, CMake chép discord_partner_sdk.dll và Discord-License-Notices.txt cạnh AshenWilds.exe. Bản build có SDK sẽ hiện công tắc chia sẻ hoạt động trong Cài đặt → Chung.
