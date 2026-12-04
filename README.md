# The Ashen Wilds

Game sandbox fantasy viết bằng C++20 với raylib 5.5. Bản Windows dùng Direct3D 12, với phần vẽ raster chạy qua D3D11On12. Từ title có thể tạo nhân vật, tạo thế giới và chơi ở góc nhìn thứ nhất hoặc thứ ba.

Trong **Survival**, giữ chuột trái để phá khối. Thả chuột hoặc chuyển mục tiêu sẽ ngắt động tác. Khối rơi xuống đất và giữ nguyên loại cùng hướng của model. Ngắm vào vật phẩm để xem tên, hình quay và thời gian phá. Đi lại gần để nhặt. Khi ngắm cỏ hoặc hoa, chuột phải đặt vật liệu vào chính ô đó.

**Cài đặt → Đồ họa → Chất lượng → Tầm nhìn** có 10 mức từ 2 tới 32 chunk (32–512 block). Trong bán kính 24 chunk, địa hình và cây dùng hình học từng block. Ở mức 32, các chunk xa hơn có thể chuyển sang những bậc vuông ít chi tiết hơn. Bản đồ **M** và minimap nhìn từ trên xuống, dùng cùng cột block, độ cao, lớp nước và tán cây với chunk trong thế giới. Độ dốc và chênh cao tạo sáng tối trên địa hình. Rìa vùng đã khám phá mờ dần vào lớp nền lấy từ cảnh gameplay. Kéo để di chuyển, cuộn để zoom theo con trỏ và dùng **Home** để trở về nhân vật.

Trong lòng đất có cửa hang tự nhiên, đường hầm phân nhánh, khoang đá và các lối nối xuống tầng sâu. Cành lớn có thể tách hai lần thành các nhánh block nhỏ hơn.

Để chỉnh player trong Blender, mở [Wayfarer.blend](art/player/Wayfarer.blend) cho thân, mặt, xương và animation. Mở [Wayfarer-Parts.blend](art/player/Wayfarer-Parts.blend) cho tóc, quần áo, giày và phụ kiện. [Hướng dẫn xuất model](art/player/README.md).

## Tạo thế giới

Chọn **Create world** và một trong ba chế độ. Di chuột lên biểu tượng **i** hoặc nhấn Tab để xem luật chơi. Nhập tên rồi chọn **Create world**. Nút ổ khóa mở phần nhập seed, độ cao núi và mật độ thực vật. Ở chế độ Sáng tạo, tranh phong cảnh voxel và thanh tiến độ hiện trong lúc dựng địa hình. Ở Sinh tồn và Phiêu lưu, một vụ nổ siêu tân tinh mở đầu cảnh khởi nguyên. Hố đen bẻ cong nền sao, thiên hà Decrus-024 hình thành, rồi ánh sáng hé lộ sáu hành tinh quay quanh hai mặt trời. Camera theo ngôi sao của người chơi vào Eaturm-12. Người giữ chuông kể bằng giọng nam tiếng Anh. Phụ đề theo ngôn ngữ đã chọn và giữ đủ thời gian cho từng câu cùng đuôi vang. Thế giới hiện dần qua vòng sáng có viền mềm.

**Load world** hiển thị sáu ô mỗi trang. Mỗi ảnh được chụp từ camera trong chính thế giới đó. Bấm ô để chơi, hoặc dùng thùng rác trên ô và xác nhận để xóa. Save và ảnh đã xóa có thể tìm lại trong thư mục con `.trash` của thư mục world.

| Chế độ | Cách chơi |
| --- | --- |
| Sinh tồn | Thu thập khối, dùng số khối đã nhặt để xây, tránh ngã cao và tìm đền Tàn Lửa. |
| Sáng tạo | Bay, phá khối và đặt đá, gỗ hoặc nước với số lượng tùy ý. |
| Phiêu lưu | Khám phá địa hình được bảo hộ, tìm ngôi đền và nhấn R ở gần để thắp lại ngọn lửa. |

WASD di chuyển. Giữ Ctrl và tiến để chạy, hoặc nhấn W hai lần. Giữ Space để nhảy liên tục hoặc bơi lên. Shift giúp đi khom ở mép khối và lặn xuống trong nước. Khi lặn, chạy về phía trước để bơi nhanh theo hướng nhìn. Để lên bờ cao một khối, tiến sát bờ rồi giữ Space. Trong Sáng tạo, nhấn Space hai lần để bật hoặc tắt bay, sau đó dùng Space và Shift để đổi độ cao.

Nhấn **F5** để đổi góc nhìn với chuyển động camera mượt. Ở góc ba, giữ **V** và di chuột để xoay quanh nhân vật. Thả V để trở lại hướng nhìn. Khi đứng yên, đầu xoay trước, thân bắt đầu xoay khi đầu chạm giới hạn ngang 62°. Khi bước ngang, thân xoay dần tới **65°** về phía bước. Đi chéo tới xoay **45°**. Phím **B** chuyển vật liệu. Bóng nhân vật hiện ở cả hai góc nhìn khi bật bóng đổ. Giày để lại dấu trên cát, sỏi và bùn, và chạy nhanh trên mặt đất khô sẽ hất bụi lên.

Nhấn **E** để mở túi gồm 27 ô và thanh vật phẩm 9 ô. Kéo thả để di chuyển, gộp hoặc đổi chỗ hai chồng. Shift + nhấp chuyển nhanh sang ngăn còn lại. Phím 1–9 và con lăn chọn vật cầm trên tay. Chuột trái phá, chuột phải đặt. **Esc → Cài đặt** mở phần tùy chỉnh ngay trong world. Một ngày trong game dài 20 phút chơi. Tải lại world sẽ khôi phục thời điểm trong ngày, vật phẩm và vị trí. [Địa hình, nước và định dạng lưu](src/world/README.md)

## Chạy và điều khiển

Giải nén toàn bộ bản Windows rồi mở `AshenWilds.exe`. Lần đầu, nhập tên trong hộp thoại giữa màn hình rồi chọn ngoại hình cho Wayfarer. Mỗi mục có kiểu dáng, bảng màu và ô nhập HEX riêng. Trong Accessories → Cloak → Cape artwork, có thể nhập nhiều ảnh, xếp lớp và đặt hình lên áo. Tóc và vải phản ứng với thao tác xoay model. Khi muốn sửa lại, vào **Character → Edit appearance** hoặc nhấn E trong Character. Tên được lưu trên máy, hiện trên đầu nhân vật và cạnh avatar ở góc trên bên phải. Bấm avatar hoặc nhấn P trên title để mở Player profile. **Update info** cho phép sửa tên, tuổi và giới tính. **Create skin** tạo một mẫu mới. Bấm ô model trong **Saved skins** để áp dụng, hoặc chọn **Edit active skin** để sửa mẫu đang dùng. Mỗi kiểu tóc, gương mặt và trang phục đều có ô xem trước dựng từ model 3D. F2 vẫn mở hộp đổi tên nhanh trên title. Phiên bản nằm ở góc dưới bên phải title. Dùng chuột hoặc ↑ ↓ và Enter để chọn. Trong Settings, dùng Tab đổi nhóm, ← → đổi tab con và Esc để quay về. F9 chụp màn hình vào thư mục game. [Dựng từ mã nguồn và chạy lại bài test](docs/build.md)

## Ngôn ngữ và điều khiển

Trong **Settings → Preferences → Language**, mở danh sách dưới biểu tượng quả địa cầu để chọn English hoặc Tiếng Việt. Trong **Keyboard** hoặc **Controller**, chọn thao tác rồi nhấn phím hoặc nút mới. Nếu nút đã dùng, hai thao tác đổi nút cho nhau. Trên tay cầm, D-pad hoặc cần trái duyệt menu. Có thể chỉnh vùng chết của cần trái và khôi phục sơ đồ mặc định riêng từng thiết bị. Các lựa chọn lưu trong `%LOCALAPPDATA%/AshenWilds/preferences.cfg`.

Khi đặt tên, người chơi có thể chọn giới tính qua hai nút có biểu tượng. Màn ngoại hình có mười kiểu tóc và lựa chọn cạo đầu. Nhấn mũi tên bên dưới lưới để chuyển trang. Phần tóc và vải dùng khối va chạm gắn theo xương trong cả màn xem trước lẫn title.

## Cảnh title

Sân đá và vòm đổ nhìn ra rừng khối, núi bậc thang và các mái tháp xếp tầng. Mesh địa hình chỉ chứa mặt trên và các vách lộ ra giữa những cột khác độ cao. Tán cây ghép từ các block lá vuông. Mỗi block có hai lớp mặt đan dấu + và X, dùng texture lá khoét góc và dao động theo gió. Cây, đá và địa hình cùng dùng một lưới tọa độ để đặt chân vật thể trên mặt đất. Ánh sáng gồm ánh sáng trời, đèn lửa, bóng đổ gần/xa và bóng tiếp xúc SSAO. Sân, kiến trúc, rừng và địa hình dùng chung thư viện 22 model GLB có thể đặt lại theo ID. Bộ texture pixel 128 × 128 gồm ba mẫu lát sân, phù điêu trụ, mép cỏ, lá kim, vòng gỗ và vật liệu cho bệ lửa. [Danh mục khối](assets/models/blocks/README.md) Bệ lửa có lõi pixel phát sáng HDR và quầng bloom lan ra ngoài ngọn lửa. Chỉnh cường độ quầng sáng ở Settings → Graphics → Effects → Bloom. Mây và trăng nằm trên vòm trời. [Kiến trúc renderer](docs/architecture.md)

## Nhân vật và mod

Wayfarer có atlas pixel tự vẽ, bàn tay mitten và bàn chân boot không ngón, 42 xương biến dạng và 23 clip. Trong nước, nhân vật đạp nước tại chỗ, bơi ếch khi di chuyển chậm, bơi sải khi tăng tốc và chúi người khi lặn. Các tư thế gameplay hòa qua nhau trong 0,24 giây. Tay phải đánh xuống khi phá khối và đưa vật ra trước khi đặt. Trong Character → Motion có các kiểu đi/chạy tiến lùi, ngồi chống tay, đứng khom, đi khom luân phiên bằng hai bàn chân, nằm ngửa, nằm sấp, trườn, bay tới, lơ lửng, bay trái/phải, nhảy và lộn. Dùng ↑ ↓ hoặc lăn chuột để duyệt. Tab chuyển sang Expression để thử năm nét mặt và chớp mắt. Mắt tự liếc và chớp khi xem các clip. IK hai khớp đặt tay và chân lên bề mặt sân. Các chu kỳ bước chạy tại chỗ để có thể ghép với hệ di chuyển sau này. Có thể thay nhân vật bằng gói model cục bộ. [Nguồn Blender và FBX](art/player/README.md) · [Xem chuyển động](art/player/Wayfarer_Motion.gif) · [Tạo gói mod](docs/modding.md)

[Trang phục, bảng màu và mô phỏng áo choàng](assets/models/wardrobe/README.md)

## Tùy chỉnh hình ảnh

| Tab | Các điều chỉnh chạy trực tiếp |
| --- | --- |
| Display | Cửa sổ hoặc borderless, kích thước cửa sổ, Auto / 16:9 / 16:10 / 21:9 / 4:3, VSync, giới hạn 30–144 FPS hoặc bỏ giới hạn, bộ đếm FPS, camera và đầu nhìn theo chuột |
| Graphics | Low / Medium / High / Ultra, chất lượng texture, render scale 60–150%, độ phân giải bóng, SSGI, SSAO, sương, bloom, god rays và exposure |
| Advanced | Lọc cạnh, độ sắc nét, lọc texture, bộ lọc bóng PCF, bán kính SSAO và trạng thái tính năng phần cứng |

Chọn một dòng rồi nhấn Enter để sang mức kế tiếp hoặc Shift + Enter để lùi. Texture Quality giữ nguyên tile 128 × 128 và tỷ lệ vân trên vật thể. Low (original) dùng màu gốc, ba mức cao hơn làm nét dần các đường vân. Khi chỉnh riêng một thông số của preset, mục Quality hiển thị Custom nếu tổ hợp mới khác cả bốn preset. UI được vẽ ở độ phân giải đầu ra khi thay đổi render scale.

## Thành phần

| Thành phần | Tài liệu |
| --- | --- |
| Vòng đời cửa sổ, input, UI, model và tài nguyên GPU | [Mã C++](src/README.md) |
| Các pass bóng, ánh sáng, mây, lửa và hậu kỳ | [Shader](shaders/README.md) |
| GLB, atlas, font và icon | [Asset runtime](assets/README.md) · [Pipeline art](docs/art-pipeline.md) |
| Biểu tượng game và cách xuất ICO | [Branding](art/branding/README.md) |
| Khối, chunk, nước và lưu thế giới | [Dữ liệu thế giới](src/world/README.md) |

Trong **Settings → Advanced → Hardware**, GPU tương thích có thể bật **NVIDIA DLSS Super Resolution** (Quality, Balanced, Performance) và **Ray-traced contact shadows**. Hai tùy chọn dùng chung trong title và gameplay. Bóng tiếp xúc dùng DXR cho địa hình và kiến trúc. Ánh sáng gián tiếp dùng SSGI. [Cách build với NGX và DXR](docs/build.md)

Khi tạo world, cảnh khởi nguyên đưa người chơi từ vụ nổ siêu tân tinh đến hệ sao đôi của Decrus-024. Ngôi sao của người chơi bay từ ngoài quỹ đạo thứ sáu đến Eaturm-12. Ba lời kể tự chạy trên nền đen. Khung hình mở từ tâm vào world đang render, vòng sáng hiện dưới chân rồi nhân vật nhận điều khiển. Khi bị thương, viền đỏ lóe lên và đập theo nhịp nếu máu dưới 40. Khi hết máu, nhân vật ngã theo vật lý, camera bay vào ngôi sao và nhân vật xuất hiện lại ở điểm hồi sinh với túi đồ hiện có.

**M** mở bản đồ và **M / Esc** quay lại chơi. Trên bản đồ lớn, kéo chuột hoặc dùng phím mũi tên để di chuyển, cuộn hoặc nhấn +/− để thu phóng và nhấn Home để tìm lại nhân vật. Minimap luôn hướng Bắc, dùng màu lấy từ atlas khối và hiển thị vị trí nhân vật. World sinh chunk quanh người chơi khi đi qua rìa vùng đã tải. Trong **Settings → Display → Camera**, chọn toàn thân hoặc tay cầm vật phẩm. Cỏ đồng, hoa dại, dương xỉ, sậy và rong là các khối có thể thu thập. Nước chảy đẩy nhân vật theo lượng nước thực sự chuyển sang ô bên cạnh. [Nguồn nhạc và hiệu ứng](assets/audio/README.md)

Trong gameplay, **Q** thả một vật phẩm từ ô hotbar đang chọn. Trong túi đồ (**E**), kéo một chồng ra ngoài các ô rồi thả chuột, hoặc nhấp chọn chồng rồi nhấp ra ngoài để thả cả chồng. Vật phẩm rơi theo hướng nhìn và có thể nhặt lại sau 1,6 giây. Phím thả có thể đổi trong cài đặt điều khiển.

Trong kho Sáng tạo, nhấp vào một mẫu để lấy một món lên con trỏ hoặc giữ **Shift** khi nhấp để lấy 64 món. Có thể giữ chồng đang cầm khi chuyển giữa kho Sáng tạo và túi cá nhân. Trong túi và hotbar, chuột trái lấy cả chồng, chuột phải lấy nửa chồng (làm tròn lên). Khi đang cầm, nhấp phải đặt một món. Giữ chuột trái và kéo qua nhiều ô để chia đều, hoặc kéo bằng chuột phải để đặt mỗi ô một món. Số dư ở lại trên con trỏ.

Nhấn **T** để trò chuyện hoặc **/** để nhập lệnh. Khi nhập, HUD ẩn và lịch sử nằm phía trên thanh nhập. Lệnh **/clear** xóa vật phẩm trong hotbar, túi, trang bị và các ô chế tạo của người chơi.
