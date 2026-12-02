# Sinh và lưu thế giới theo chunk

Thế giới mới dùng bộ sinh Overworld của Minecraft Java 26.3. Trong **Tạo thế giới → Tùy chỉnh nâng cao → Địa hình**, chọn **Mặc định**, **Siêu phẳng**, **Quần xã lớn** hoặc **Khuếch đại**. Cả bốn kiểu nhận seed nguyên có dấu 64 bit. Chunk có kích thước 16 × 16, từ Y = −64 đến 319. Kiểu Siêu phẳng có đá nền ở −64, hai lớp đất ở −63 và −62, rồi cỏ ở −61. Ba kiểu còn lại dùng đồ thị mật độ, quy tắc bề mặt, hang, hẻm vực và tầng nước ngầm của phiên bản 26.3. Thế giới đã lưu bằng định dạng 1–4 dùng lại bộ sinh ban đầu của chúng. Định dạng 5 lưu cả seed và kiểu địa hình.

Engine chuyển vật liệu địa hình sang bảng khối của The Ashen Wilds. Thực vật, đền, vật phẩm và dòng nước khi người chơi thay đổi địa hình dùng hệ thống gameplay của dự án. Cấu hình 26.3 nằm trong `assets/worldgen/26.3`. Bộ tính mật độ C++ dùng mã MIT của [minecraft-terrain-cuda, phiên bản bde7134](https://github.com/bonquifo/minecraft-terrain-cuda/tree/bde7134d2883b4ff482c9a6019ca74408c26dea0). Đường chạy trong game sử dụng CPU.

Cây thân gỗ, lá rộng và lá kim chiếm voxel riêng, có thể phá. Tán dựng từ các mặt lá cắt alpha đan nhau. Cỏ đồng, hoa dại, dương xỉ, sậy và rong có ID riêng, mô hình GLB và tile pixel 128 × 128. Renderer gom các cây cùng loài ở những chunk nằm trong frustum để vẽ theo cụm. Chúng cho người chơi và nước đi qua. Đuốc là block không cản va chạm, có thể đặt trên mặt trên hoặc bốn mặt bên; mặt bên có móc. Mỗi block giữ hướng trong ID lưu thế giới, rơi thành vật phẩm đuốc khi phá, và tám đuốc gần nhất chiếu sáng màu hổ phách. Atlas dùng nguyên các tile pixel 128 × 128 của title cho mặt cỏ, mép cỏ, đá, vỏ cây, lá và khối xây. Đất mùn, cát sông, tuyết, mặt nước và quặng có texture riêng. Chạy `python art/world/paint_realm.py` với Pillow để dựng lại atlas.

## Nước

Mỗi ô trống chứa tối đa 16 đơn vị. Mỗi bước 1/8 giây, nước lấp khoảng trống phía dưới rồi cân bằng với bốn ô ngang. Mỗi lần chuyển trừ và cộng cùng một lượng. Biên bản đồ và khối rắn chặn dòng. Đào bờ đánh thức các ô lân cận. Khi đặt vật rắn vào nước, game tìm chỗ trống thông với khối đó để dồn đủ thể tích. Trong bể kín đã đầy, thao tác đặt khối bị chặn. Nguồn từ thao tác đặt nước ở Sáng tạo bổ sung tối đa một khối mỗi lần. Bề mặt mesh theo mức nước thực của từng ô. Mặt nước lộ thiên trong một ô đầy nằm ở 8/9 chiều cao khối. Phần vẽ nước và phép thử ngập dùng chung cao độ này. Người chơi chìm dần khi thả phím, có thể bơi lên bằng Space hoặc lặn bằng Shift.

## Rừng và chặt cây

Thông cao mọc thành nhiều tầng lá kim. Đại thụ có gốc rộng, rễ nổi và tán lớn. Anh đào có tán hồng trải ngang. Mỗi loài có block thân, cành, rễ và tán trong kho Sáng tạo. Texture vỏ, mặt cắt và tán nằm trong thư mục `assets/textures/world/tiles`, theo tiền tố `fir_`, `elder_` và `cherry_`.

Khi chặt thân, phần cây phía trên đổ theo hướng nhìn ở nhát chặt cuối cùng. Khi chặt cành, phần nhánh phụ thuộc vào cành đó có thể rơi riêng. Cây giữ các model và hướng ban đầu trong suốt cú đổ. Sau khi chạm bề mặt, từng block thu nhỏ rồi rơi ra một vật phẩm tại vị trí của nó. Trong Sinh tồn, phần cây đổ cao từ 10 block tính từ vết cắt hoặc chứa ít nhất 22 block gỗ và cành có thể đè chết người chơi ngay. Cây nhỏ gây sát thương một lần. Tệp lưu giữ tư thế cây và số block đã rơi.

## Nhân vật và thời gian

Các cụm cỏ tự nhiên dùng seed của thế giới và mẫu phân bố theo vùng. Cỏ khô và cỏ ưa ẩm mọc ven sông, cỏ rừng xen dương xỉ ở vùng cây rậm, cỏ đá trên sườn cao, còn cỏ tuyết và cỏ mùa đông mọc ở tầng núi lạnh. Mẫu cỏ cao cần thêm một ô trống phía trên. Ô khối người chơi đã chỉnh sửa được ưu tiên khi mở lại thế giới.

## Trang bị và chế tạo

Trong Sáng tạo, nhấn **E** để mở kho, chọn một danh mục rồi cuộn lưới hoặc tìm theo tên tiếng Anh hay tiếng Việt. Nhấp để lấy một vật phẩm, giữ Shift khi nhấp để lấy đủ một chồng. Nút **Túi đồ** mở các ô của nhân vật. Trong Sinh tồn và Phiêu lưu, E mở trực tiếp túi này. Kéo trang bị sang ô phù hợp hoặc Shift + nhấp để đeo. Nút hình đá quý ở góc bảng nhân vật mở các ô cổ vật.

Bàn chế tạo cá nhân có hai ô đầu vào. Có thể chế ba lô thợ thủ công từ một gỗ và một cỏ đồng, hoặc nhận ba lô khi tương tác với ngôi đền. Đeo ba lô ở ô **Lưng** để mở thêm hai ô. Hai mũi tên ở bảng bên phải cho xem nguyên liệu và thời gian từng công thức. Kéo nguyên liệu vào ô theo thứ tự bất kỳ, bấm **Chế tạo**, chờ hoàn tất rồi kéo thành phẩm vào túi. Khi tháo ba lô, lấy nguyên liệu khỏi hai ô mở rộng trước. Thế giới lưu cả trang bị, nguyên liệu, thành phẩm và thời gian chế tạo còn lại.

`PlayerMotion` cập nhật va chạm hộp theo bước 1/120 giây. Hitbox rộng 0,6 khối, cao 1,8 khi đứng, 1,5 khi khom và 0,6 khi bơi nhanh. Khi di chuyển sát bờ, bộ điều khiển kiểm tra độ cao mép bờ và khoảng trống phía trên trước khi đẩy người chơi lên. Khí dự trữ đủ cho 15 giây dưới nước. Khi hết khí, nhân vật mất máu cho đến khi ngoi lên.

Đồng hồ thế giới đi hết một vòng sau 1.200 giây gameplay. Ánh sáng trực tiếp, màu sương, hai tầng bóng, mặt nước và bầu trời lấy chung hướng mặt trời hoặc mặt trăng. Mở túi hay tạm dừng cũng dừng đồng hồ.

Ánh sáng trời đi vào hang từ các ô thông với bầu trời và các cửa trên sườn dốc. Ánh sáng gián tiếp từ đuốc và ánh sáng trời lan qua sáu mặt giữa các ô không rắn. Các đỉnh trên mặt đá nội suy trường sáng này. Phần sáng trực tiếp của đuốc lấy khoảng cách tới ngọn lửa, góc mặt đá và đường nhìn bị chắn. Sát đuốc, mỗi mặt có thêm điểm lấy mẫu. Ambient occlusion dùng hai ô cạnh và một ô chéo để làm tối các góc khuất. Hang kín giữ mức sáng nền 2%.

Trong lúc block rung, model động dùng cùng ánh sáng với mặt đá tại vị trí ban đầu. Khi block vỡ, mọi chunk trong phạm vi 16 block quanh ô thay đổi được đánh dấu để tính lại ánh sáng. Kết quả dựng nền mang phiên bản ánh sáng của chunk để các lần dựng cũ hoàn tất muộn không thể phục hồi quầng sáng đã tắt.

## Sinh cảnh và xương rồng

Mỗi thế giới lưu đồng hồ thời tiết độc lập với chu kỳ mặt trời. Tâm các vùng mây di chuyển theo seed và đồng hồ này. Mưa, giông và lốc mạnh nhất gần tâm vùng. Ở độ cao lớn, mưa chuyển dần thành tuyết. Ngưỡng tuyết thấp hơn trong rừng thông và vùng núi lạnh. Màu trời và sương hòa qua ranh giới quần xã.

Mặt đón mưa là bề mặt cao nhất của mỗi cột, gồm cả mái người chơi xây, tán cây, phiến nửa block và mặt nước. Giọt bám trên màn hình tiếp tục trượt khi người chơi trú mưa. Vũng nước lấy lượng mưa gần đây tại vị trí đó và phản chiếu môi trường qua bộ dựng nước. Mực tích nước cắt qua một trường nhiễu nhiều tỉ lệ trên mặt đất, tạo các vũng nhỏ và những vũng nối qua nhiều block cùng cao độ. Khi trời tạnh, vũng cạn dần. Lốc có năm cấp với bán kính, sức hút và vận tốc hất văng khác nhau. Phễu hạ từ chân mây, cuốn bụi trên đất và tạo màn nước bắn khi vượt mặt nước. Trong vùng mô phỏng, lốc bóc block dọc đường đi. Mảnh vỡ có thể rơi thành vật phẩm hoặc đặt lại đúng loại block khi chạm một mặt đỡ trống. Save giữ cả vệt địa hình bị phá và những mảnh còn đang bay. Tia sét chiếu sáng trắng từ kênh sét lên địa hình, nước, trang bị và nhân vật. Khi bật bóng, bộ dựng lấy mẫu sáu mặt của shadow map tại nguồn sét. Sấm đến sau chớp theo khoảng cách tới điểm sét đánh.

Địa hình 26.3 cung cấp quần xã cho từng cột. Bộ sinh chọn loài theo quần xã, kiểm tra khối ngay dưới rễ và kiểm tra nước tại ô cây. Khi trồng bằng tay, game vẫn kiểm tra khối đỡ, nước và khoảng trống bên trên. Siêu phẳng dành phần trồng cây cho người chơi.

| Nhóm cây | Nơi mọc tự nhiên | Khối đỡ |
| --- | --- | --- |
| Cỏ đồng, hoa, cỏ cao | Đồng bằng, đồng cỏ hoa, rừng hoặc savanna tùy loài | Khối cỏ, đất |
| Dương xỉ và cỏ ưa ẩm | Rừng, rừng nhiệt đới, đầm lầy, ven sông tùy loài | Khối cỏ, đất hoặc bùn |
| Cỏ núi đá, cỏ mùa đông | Đồi đá hoặc vùng lạnh tùy loài | Cỏ đá chấp nhận đá và sỏi. Cỏ mùa đông chấp nhận tuyết |
| Cây thân gỗ | Các quần xã có cây, trên mặt đất khô | Khối cỏ, đất hoặc bùn đầm lầy |
| Sậy | Nước nông hoặc bùn đầm lầy | Đất, cát, bùn hoặc sỏi dưới nước. Trên cạn cần bùn |
| Rong nước | Đáy sông, hồ và vùng biển đủ nông | Trầm tích ngập nước, gồm đất, bùn, cát và sỏi |
| Xương rồng phân nhánh | Sa mạc và vùng đất xói mòn có cát khô | Thân gốc bám cát, nhánh bám ngang thân |
| Cỏ khô và cỏ đá | Từng cụm thưa trên cát sa mạc | Cát khô |

Trên bề mặt, tại mép bậc chênh nhau một block, bộ sinh thêm một phiến cao nửa block ở phía thấp. Phiến dùng vật liệu của mặt đất bên dưới và giữ texture riêng của từng mặt. Các loại phiến xuất hiện trong kho Sáng tạo. Cây gỗ, rễ, lá và xương rồng dùng model thực vật.

Hoa và quả có thể xuất hiện trên ngọn thân chính và đầu nhánh xương rồng. Một số hoa gần người chơi sẽ kết quả. Nhấn chuột phải vào quả chín để thu hoạch. Bụi cây khô lăn theo gió trên cát và rơi ra một cành cây khi bị phá. Model Blender của hoa, quả, bụi cây, cành cây và phiến nằm trong `art/world/blend/desert`.

Ba file trong `art/world/blend/cactus` dùng ảnh `assets/textures/world/foliage/Plants/Cactus1_Texture.png`. Hướng gắn của mỗi đoạn xương rồng xác định đoạn con sẽ rơi khi đào. Trên minimap, tên vùng lấy theo vị trí X/Y/Z của người chơi và giờ trong ngày dùng cùng đồng hồ với mặt trời.

## Lưu và tải

Vật phẩm rơi bắt đầu bay về phía người chơi trong phạm vi 2 block và được nhặt khi chạm thân. Vật vừa ném bằng Q có 1,6 giây trước khi có thể nhặt lại. Các vật phẩm cùng ID tìm nhau trong vùng 3 × 3 × 3 ô và gộp thành chồng tối đa 64. Số lượng hiện trên chồng đồ và trong bảng thông tin khi ngắm. Nếu túi chỉ còn một phần chỗ trống, số dư vẫn nằm trong thế giới và được ghi vào tệp lưu.

Mỗi thế giới có một tệp `.realm` với ID riêng trong `%LOCALAPPDATA%/AshenWilds/worlds`. Định dạng v4 bổ sung sỏi và bùn ven sông, giữ ID vật liệu cũ và đọc các bản v1–v3. Tệp lưu toàn bộ 36 ô, ô đang chọn, tư thế, trạng thái bay, lượng khí và đồng hồ ngày đêm. Khi mở tệp v1, khối đã thu thập được khôi phục thành đá. Tệp v2 giữ các chồng trong hotbar. Ở chế độ Sáng tạo, vật phẩm cũ được giữ trong túi bên cạnh bộ khối xây có sẵn. Tệp UTF-8 lưu công thức địa hình, vị trí, hướng nhìn, máu, số khối, trạng thái đền, chỉnh sửa voxel và lượng nước. Tệp tạm được đổi tên khi đã ghi xong. Game lưu sau khi tạo bản đồ, mỗi 30 giây chơi, khi rời thế giới và khi đóng cửa sổ trong gameplay. Thế giới trùng tên có thể tồn tại độc lập.

## Kiểm thử

Build target `check_world` rồi chạy `check_world.exe <thư-mục-test>`. Bài kiểm tra dựng lại cùng seed, so với seed khác, kiểm tra năm vùng sinh thái và biên đứng, đổ nước vào bể kín, tháo một ô đáy, đối chiếu thể tích theo từng nhịp và mở lại tệp đã ghi.

Chạy `python tests/check_world_flow.py <AshenWilds.exe> <thư-mục-QA-mới>` để kiểm thử qua cửa sổ game và chụp các giai đoạn tạo thế giới. Bản replay dùng hồ sơ riêng trong thư mục QA.

`check_world` còn đo vận tốc di chuyển, độ cao nhảy, giữ mép khối, bơi lên bờ một khối, bay Sáng tạo và bảo toàn số lượng trong túi. Chạy `python tests/check_inventory.py <AshenWilds.exe> <hồ-sơ-replay-có-world> <thư-mục-QA>` để kiểm tra kéo thả, bàn tay, menu tạm dừng, thừa kế world v2 và ánh sáng trưa / nửa đêm trong bản chạy thật.

`check_voxel_lighting.exe` đối chiếu max và giảm bão hòa song song theo từng nibble với phép tính tham chiếu trên 250.000 từ 32-bit, rồi xác nhận ánh sáng không vượt tường kín và vẫn lan qua một cửa hầm. Chạy `blender -b --python-exit-code 1 -P tests/check_hair_crown.py` để kiểm tra mọi kiểu tóc có mặt đỉnh hướng ra ngoài và che kín tâm da đầu.

`tests/check_cave_mining.py` mở lại khoang sâu đã lưu, phá một voxel tường trong replay đồ họa, rồi kiểm tra ảnh sau khi mesh dựng lại không bị bật sáng. Nó nhận file EXE, một hồ sơ chứa các tệp nhân vật, `underground.realm` và thư mục kết quả.

`python tests/check_cave_light_seam.py <AshenWilds.exe> <thư-mục-hồ-sơ> <thư-mục-QA>` dựng phòng đá ở độ cao −84, đo quầng đuốc dọc sàn và độ sáng hai phía ranh giới chunk sau khi phá đuốc. Lượt thứ hai dùng giếng trời ở cùng vị trí để kiểm tra ánh sáng từ bề mặt.

Chunk rộng 16 block. Khi người chơi đến gần mép vùng đang tải, game tái sử dụng các ô mesh phía sau để dựng địa hình phía trước. Khóa vị trí 64 bit hỗ trợ cả tọa độ âm. Tệp lưu ghi vùng đã khám phá, chỉnh sửa khối và thể tích nước. Các tọa độ thế giới cũ trong vùng xuất phát giữ cùng cách mã hóa. Dòng sông sinh sẵn có vận tốc dọc lòng sông, phụ thuộc độ sâu, độ dốc đáy và khoảng cách đến bờ. Ở đoạn kín hoặc khi người chơi đổ nước, mô phỏng dùng các lượt chuyển nước giữa các ô. Mỗi bước cập nhật nước ghi nhận lượng nước đã truyền theo ba trục. Nhân vật nhận lực theo dòng, và các cây thủy sinh lấy hướng nghiêng từ trường vận tốc gần người chơi.

## Cành và rễ

`TreeLink` mã hóa loại gỗ, độ thuôn, độ rẽ, độ dốc và hướng vào trong ID khối. Ba đoạn liên tiếp thu nhỏ về đầu cành hoặc đầu rễ. Một chạc lớn có thể sinh tiếp chạc nhỏ với hai ngọn riêng. Hướng ra và độ cao cuối của đoạn trước định vị đầu vào đoạn tiếp theo. Vật phẩm rơi và save giữ ID này. Các ID cành, rễ của bản cũ tiếp tục đọc được.

## Hang động

Đuốc ở ô hotbar đang chọn chiếu sáng theo vị trí ngọn lửa. Khi đặt lên sàn, đuốc dùng mẫu đứng. Khi gắn lên một trong bốn mặt bên, bản mã của mẫu treo áp vào mặt đó. Nước đi vào ô đuốc sẽ dập lửa và tạo một vật phẩm nhặt được. Dòng nước đi tiếp qua ô vừa giải phóng.

Mỗi mục trong `Attachments` của `VoxelWorld.h` khai báo ID đã đặt, ID vật phẩm rơi và hướng từ vật tới khối đỡ. Khi khối đỡ mất đi, thế giới kiểm tra sáu ô kề và thả từng vật đang bám vào đúng khối đó. Quy tắc áp dụng qua ranh giới chunk. Khi đọc save cũ, thế giới kiểm tra lại điểm bám sau khi đã khôi phục địa hình.

Vật phẩm mang tag `LightSource` kích hoạt tư thế giơ tay phải. Nhân vật hòa sang tư thế này trong 0,16 giây khi chọn hoặc bỏ vật phẩm. Chuyển động thân và chân vẫn lấy từ clip đi, chạy, nhảy hay bơi. Tay và ngọn lửa ở góc nhìn thứ nhất được vẽ vào ảnh HDR của cảnh trước bước bloom. Tùy chọn Bloom trong Cài đặt điều khiển cả đuốc cầm tay và đuốc đã đặt. Khi tính bóng trên mặt đất, game dùng tư thế xương hiện tại để xác định phần ánh sáng bị thân, đầu, tay và chân che khuất.

Đuốc cầm tay và tám đuốc đặt gần nhất dùng shadow map sáu hướng. Mỗi hướng ghi độ sâu của địa hình, nhân vật, trang phục và các vật thể bằng shader độ sâu của thế giới. Bóng đuốc và bóng mặt trời dùng chung bộ lọc PCF cùng thiết lập chất lượng bóng. Màu mặt đá nhận ánh sáng từ các nguồn còn chiếu tới và ánh sáng gián tiếp lan qua các ô hang thông nhau. Khi vượt ngân sách tám đuốc đặt, vùng hang xa các đuốc đang vẽ dùng ánh sáng đã tính lúc dựng chunk.

Với địa hình 26.3, `Overworld263.cpp` lấy hang từ trường mật độ và `Carvers263.cpp` khoét thêm đường hầm, hẻm vực theo seed. Thế giới Siêu phẳng giữ nguyên các lớp đất nền. Khi mở thế giới cũ ở định dạng 1–4, `Caves.cpp` vẫn sinh mạng hang hai tầng và các cửa trên sườn dốc. Va chạm, raycast, nước và mesh dùng cùng dữ liệu voxel. Các chỉnh sửa block đã lưu được ưu tiên khi đọc lại thế giới.

## Chỉ số nhân vật và item rơi

Mana, độ no và thể lực có thang 100 điểm. Trong Sinh tồn và Phiêu lưu, chạy nhanh và nhảy tiêu hao thể lực, nghỉ giúp hồi sức. Quả xương rồng hồi 24 điểm no khi dùng. Bốn ô giáp đang mặc cho tối đa 20 điểm giáp. Mỗi 100 EXP tăng một cấp. Phá khối trong Sinh tồn cho 1 EXP, riêng quặng cho 8 EXP.

Save giữ các chỉ số và thời gian tồn tại của từng chồng item. Item biến mất sau 300 giây mô phỏng thế giới, kể cả khi người chơi đã đi xa. Khi các chồng nhập lại, chồng gộp lấy tuổi của chồng cũ nhất. Các save tạo trước khi có chỉ số sẽ bắt đầu với đầy mana, độ no, thể lực và 0 EXP.

## Cầu thang và cành đặt bằng tay

Mỗi vật liệu có một item cầu thang trong kho Sáng tạo. Khi đặt, hướng nhìn chọn phía bậc cao. Mặt trên hoặc nửa dưới của mặt bên tạo bậc thường. Mặt dưới hoặc nửa trên của mặt bên tạo bậc ngược. Hai bậc cùng nửa có thể nối thành góc trong hoặc góc ngoài. Phá bậc bên cạnh sẽ cập nhật lại góc nối. Hai khối nguyên liệu chế được hai bậc trong túi đồ. Đá nền chỉ có trong Sáng tạo.

Danh mục cây có một ô cành và một ô rễ. Khi đặt tiếp, mặt được chọn xác định hướng nối. Cành rơi giữ model của đoạn vừa phá. Khi nhặt, các hướng của cùng loại được xếp chung thành một item.
