# Renderer của cảnh title

`TitleScene` dùng chung pose nhân vật cho pass chính và hai cascade của mặt trăng. God rays lấy mẫu bóng từ các điểm trong sương nằm trước bề mặt gần nhất. Bóng bề mặt dùng độ phân giải ở Graphics → Lighting. Khi chỉ bật tia trăng và sương, renderer vẫn tạo shadow map 512² cho thể tích. Hai bệ lửa có lớp than và vạch đá phát xạ, đèn điểm làm sáng mặt đá lân cận. Texture radiance thu nhỏ phục vụ SSGI. Bloom lấy riêng các vùng HDR sáng.

Map lấy ảnh nền ngay từ world đang chạy, thu nhỏ ít hơn và chỉ phủ Gaussian nhẹ để giữ được hình khối địa hình phía sau lớp giao diện. Bề mặt hang truyền ánh sáng voxel từ các ô hang thông với không khí ngoài trời; mỗi bước qua ô không khí làm giảm mức sáng. Ánh sáng được ghi vào alpha vertex của các mặt hang nên vách đá kín không nhận ambient fill giả từ bầu trời. Khi phá/đặt block, mesh những chunk liền kề được dựng lại và truyền sáng theo lối vừa mở hoặc đóng.

`PlayerRig` nhận pose toàn cục từ clip GLB, áp IK hai khớp rồi điều khiển tròng mắt, mí, chân mày và môi. Chuyển động con trỏ tác động lên toàn nhánh đầu sau lớp nét mặt. Vị trí vertex và pháp tuyến đã skin được đưa lên GPU một lần cho mỗi khung hình. Với model mod thiếu khớp tương ứng, các lớp pose sử dụng những khớp có sẵn. Tọa độ bảng tên được tính từ đỉnh đầu đã hoạt họa. Avatar dùng camera chân dung trực giao trên model đã nạp.

[Luồng vẽ](../../docs/architecture.md) · [Rig và các clip](../../art/player/README.md)

`BlockLibrary` nạp các GLB trong catalog theo ID. `BlockMeshBuilder` lấy UV và vật liệu đã gán trên từng mặt, loại mặt bị che của khối địa hình rồi ghép toàn cảnh tĩnh thành batch cho pass màu và bóng. [Model khối](../../assets/models/blocks/README.md)

`Wardrobe` gắn các mesh theo ma trận skin hiện tại, nhuộm atlas và cập nhật chân dung khi đổi diện mạo. `Cloak` chạy ở bước vật lý cố định. Các mặt lá dùng alpha mask trong pass màu và cả hai pass bóng, cuống giữ nguyên và biên lá dao động. [Cấu trúc trang phục](../../assets/models/wardrobe/README.md)

`LookThumbnails` dựng model Wayfarer thứ hai trong pose Idle cho các ô ở trình tạo và thư viện skin. Bộ render lấy cùng atlas, module trang phục và lớp ảnh cape như nhân vật chính. Ống kính trực giao đổi theo bộ phận, nhìn từ sau cho áo choàng và lấy toàn thân trong thư viện. Texture xem trước được tái sử dụng đến khi ngoại hình hoặc vùng cần xem thay đổi.

## Gameplay và cảnh khởi nguyên

Title và gameplay gọi chung `TitleScene::RenderView` với camera và hàm vẽ hình học của mỗi cảnh. Cả hai dùng shader terrain, hai cascade bóng trăng, sky dome, ánh sáng điểm, texture HDR kèm depth, SSAO, SSGI, raymarch sương, bloom và cùng bước tone mapping. Chunk cung cấp pháp tuyến theo mặt và địa chỉ tile pixel. Mặt nước dùng cùng ánh sáng, gợn sóng và hướng phản chiếu mặt trăng. Hotbar được vẽ sau bước composite ở độ phân giải màn hình.

Cảnh Genesis dùng `StarSystem.cpp` để đặt sáu hành tinh trên quỹ đạo quanh khối tâm của hai mặt trời. Vệ tinh dùng tọa độ tương đối với hành tinh mẹ. Hai mặt trời cấp ánh sáng cho vật liệu PBR. Mô hình Eaturm-12 có vỏ địa hình voxel và một lớp mây riêng. Đường bay sao của người chơi kết thúc tại vị trí bề mặt đang chuyển động.

Shader `decrus.fs` bẻ tọa độ lấy mẫu của trường sao và tàn dư siêu tân tinh quanh hố đen. Đĩa bồi tụ, vòng photon và các nhánh bụi sao của Decrus-024 dùng chung đồng hồ với mốc chuyển sang hệ sao đôi trong `Genesis.h`.

Trong gameplay, đồng hồ world điều khiển quỹ đạo mặt trời và mặt trăng, độ sáng sao, màu sương, ánh sáng nước và hướng hai cascade bóng. Camera lấy độ cao mắt từ tư thế hiện tại của người chơi. Bàn tay góc nhìn thứ nhất dùng các tam giác thuộc xương `forearm.R` và các xương con của model nhân vật với atlas da hiện tại. Vật cầm lấy cùng mặt khối và tile đang dùng trên địa hình. Lượt vẽ góc nhìn thứ nhất có depth riêng với cảnh, trước khi vẽ hotbar.

## Ánh sáng và camera gameplay

Mặt nước chính phản chiếu địa hình và nhân vật qua camera đối xứng, phối với khúc xạ và suy giảm ánh sáng theo quãng đường đi trong nước. Nước đổ ở cao độ khác dùng phản chiếu trong không gian màn hình. Khi mắt chìm dưới nước, màu phụ thuộc cả khoảng nhìn lẫn độ sâu. Vân nắng di chuyển trên đáy nhận ánh sáng ban ngày. Godray tích phân theo hướng nguồn sáng, dùng hai bản đồ bóng và dừng ở hình học chắn trước mắt. [Pipeline thực vật và ảnh sóng](../../art/world/README.md)

Trong pass bóng, renderer vẽ nhân vật đã skin và trang phục hiện tại ở cả hai góc nhìn. Camera góc ba giới hạn khoảng lùi khi đến gần tường. FootEffects đặt dấu giày theo bước tiếp đất và vật liệu, lưu trong bộ đệm vòng, rồi làm mờ dần trong 9 giây.

`TravelerAnimator` nội suy giữa hai mẫu GLB kề nhau theo hệ tọa độ của xương cha, rồi hòa clip cũ và mới trong 0,24 giây. Nếu đổi hướng giữa chừng, lần chuyển tiếp bắt đầu từ tư thế đang hiển thị. Cổ tay, vật cầm, trang phục và bóng sử dụng cùng tư thế cuối. Giữ Shift để lặn, hoặc bơi nhanh và nhìn xuống. Đi ngang bằng A/D xoay thân tới 65°, đi chéo tiến tới 45° trong khi hướng ngắm vẫn theo chuột.

`kWaterPlayback` nhân thời gian hiển thị gợn sóng và vân nắng dưới đáy với 2. Hướng gió, đồng hồ ngày đêm và bước vật lý nước có đồng hồ riêng.

## DLSS và bóng tiếp xúc DXR

`HardwareFX` chọn adapter Direct3D 12 của cửa sổ OpenGL, kiểm tra NGX Super Resolution và DXR 1.1 độc lập. Trên NVIDIA, `GLExchange` khóa texture OpenGL qua WGL, chuyển texture HDR, depth và vector chuyển động qua D3D11 rồi đồng bộ với hàng đợi D3D12 bằng fence. Có đường truyền qua staging cho driver không nhận texture dùng chung. `MotionVectors` lưu buffer vị trí của khung hình trước cho thân, tóc, trang phục và áo choàng. Vector của phần cảnh tĩnh được dựng từ depth và hai ma trận camera. HUD được vẽ ở độ phân giải màn hình sau tái tạo.

`contact.hlsl` bắn tia về phía nguồn sáng chính và làm tối vùng tiếp xúc trong phạm vi 36 đơn vị. BLAS/TLAS chứa mặt địa hình, thân cây và kiến trúc đặc. Khi chỉnh block, hình học DXR được cập nhật ở lượt vẽ sau. Lá xuyên sáng, nước và nhân vật dùng các pass bóng raster. `Genesis.h` giữ mốc thời gian khởi nguyên và hồi sinh. `Ragdoll.cpp` giải ràng buộc độ dài các đoạn xương với bước 1/120 giây và xử lý va chạm khối trong world.

## Địa hình xa và bản đồ

Từ 2 đến 24 chunk, địa hình vẽ từng block với mặt trên ngang và vách đứng. Các chunk hiển thị ngoài vùng mô phỏng lấy bản sao dữ liệu sửa khối, nước và cây. Nhóm luồng nền chạy cùng bộ sinh địa hình và gửi mesh hoàn chỉnh về luồng đồ họa. Khi tầm nhìn đặt 32 chunk, vùng ngoài bán kính 24 được phép gộp ô 2 × 2 hoặc 4 × 4 thành bậc vuông. Một vùng đệm ở ranh giới chuẩn bị bản chi tiết trước khi người chơi tiến đến. Phạm vi mô phỏng vật lý vẫn tập trung quanh nhân vật.

Bản đồ mở trên ảnh chụp mờ của cảnh đang chơi. Mỗi block chiếm một texel ở mức chi tiết gốc. Một trang atlas 128 × 128 giữ 8 × 8 chunk, với mipmap để các tán cây vẫn góp màu khi thu nhỏ. Cao độ, loại block trên cùng và chênh cao với các cột lân cận quyết định màu và bóng. Chunk mới hoặc sửa đổi cập nhật từng ô 16 × 16. Kéo chuột và di chuyển minimap chỉ đổi tọa độ lấy mẫu của các trang đã có. Độ trong suốt tăng dần ở rìa tiếp giáp vùng chưa dựng.

Các GLB trong `assets/models/decrus` nhúng bản màu và bản roughness/metallic. Hai shader `planet.vs` và `planet.fs` đọc UV và vật liệu từ Blender. `Genesis.h` dùng thời lượng bản đọc tiếng Anh từ `ReadingTimes.h` cho cả hai ngôn ngữ phụ đề.

## Mây và ánh sáng thời tiết

Trong phần đồ họa có ba lựa chọn mây gồm Tắt, Mây cổ điển và Mây thể tích. Mây thể tích lấy mẫu một trường mật độ 3D theo tọa độ thế giới. Độ sâu cảnh giới hạn đoạn tia đi trong mây, kể cả khi camera bay vào giữa lớp mây. Cùng trường mật độ này tạo hình mây phản chiếu trên nước. Khi bão tăng cường độ, đáy mây hạ thấp, lớp mây dày hơn, ánh sáng mặt trời và ánh sáng tán xạ trên địa hình, mặt nước và nhân vật giảm dần.
