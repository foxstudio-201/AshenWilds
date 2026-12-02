# Thực vật và nước

Bộ cỏ dùng các file Blender trong [blend/grass](blend/grass). Hoa dại gồm thân, lá, năm cánh mỗi bông và cụm nhị. Dương xỉ có chín tàu lá với các lá chét mọc hai bên. Mỗi loài dùng một PNG RGBA riêng 128 × 128. Chạy `python art/world/build_flora.py` để dựng lại hoa, dương xỉ, sậy và rong.

Tán cây lấy trực tiếp [leaf_block.glb](../../assets/models/blocks/leaf_block.glb). Các điểm đặt trong model sồi và thông quyết định vị trí từng ô lá. Game dùng cùng mesh cho cây ở title, cây trong world và khối lá trên tay. Cỏ uốn từ gốc, hoa lắc theo thân, dương xỉ đung đưa chậm hơn và lá tán có nhịp rung riêng. [Model và vật liệu](../../assets/models/blocks/README.md)

Normal map của nước được xuất từ plugin Water trong Unreal Engine 5.8, asset `/Water/Textures/Normals/T_Water_TilingNormal_Waves_02`. Bản native lấy mẫu xuống 128 × 128, lưu X và Y đảo hướng thành `river_waves.rg8`. Hai lớp sóng dùng chung texture với hướng, tỷ lệ và tốc độ khác nhau. Màu nước phụ thuộc độ sâu, ánh sáng và cảnh phản chiếu. [Single Layer Water](https://dev.epicgames.com/documentation/en-us/unreal-engine/single-layer-water-shading-model-in-unreal-engine)

`paint_tracks.py` vẽ vết giày cho cát, sỏi và bùn, hạt bụi cùng các tile bờ sông. Chạy trình vẽ trước khi dựng lại atlas.

Mở `Oak and block impact.blend` để xem model cành, rễ bạnh và action `Block impact`. Script `build_oak_and_impact.py` dựng hai GLB và lấy mẫu action thành 25 khung ở 60 Hz. Gameplay quay cùng model cành hoặc rễ theo bốn hướng khi sinh cây, khi khối rơi và trong khung xem trước.

`paint_aquatic.py` tạo hai texture pixel 128 × 128 cho sậy ven nước và rong. `build_flora.py` xuất mesh glTF cho hoa dại, dương xỉ, sậy và rong. Sau khi sửa texture, chạy `paint_realm.py` để cập nhật atlas trong gameplay. Model tán cây do người chơi chỉnh sử dụng tệp riêng.

<details><summary>Nguồn tranh thực vật</summary>

Texture gốc do ImageGen tạo ở chế độ sinh ảnh mới có nền trong. Ba cây được cắt theo alpha và đặt vào từng tile 128 × 128. Prompt:

Use case: stylized-concept. Production game asset: one horizontal foliage texture atlas, THREE equal square cells side by side on true transparency, for 128-pixel voxel-game plant cards in The Ashen Wilds. No text, grid, dividers, shadows on ground or background. Each of the three isolated plants has its own grounded base at the bottom center of its cell. All depicted straight-on as crisp lovingly hand-pixelled late-1990s fantasy RPG sprites, strong coordinated colour ramps, chunky intentional pixel clusters, intermediate midtones and limited golden edge glints, readable at small sizes. LEFT: a windswept asymmetrical tuft of blue-green meadow grass, distinct tapering folded blades of varied widths and heights bending outward, sage olive lit tips, dark petrol bases, gaps between blades. CENTER: woodland wildflowers with three branching stems, a few dusky salmon pink and warm ivory star-shaped blossoms with amber centers, a handful of larger paired leaves, distinct silhouette. RIGHT: a squat lush woodland fern bush, arching stems and orderly offset serrated compound leaflets, layered emerald and olive fronds, warm bronze young central fiddlehead. Matte diffuse albedo only. All plants fill about 85 percent width and 88 percent height of their respective cells, same shared baseline. Flat orthographic botanical side profiles, organic pixel silhouettes and clear negative spaces, transparent background.

</details>

## Model khớp nối và bản thu lời kể

Chạy `python art/world/build_tree_links.py` để xuất 59 model cành và rễ. Các mặt phẳng nằm trên lưới 1/16 block. Chạc ở cuối dãy giữ hai đầu ra vuông khớp với hai ngọn nhỏ. `python tests/check_tree_links.py` đọc lại GLB và kiểm tra toàn bộ tiết diện của từng đầu nối.

`genesis_audio.py --models <thư-mục>` dựng ba câu tiếng Anh và bảng thời lượng phụ đề dùng chung cho hai ngôn ngữ. Thư mục cần có `kokoro-v1.0.onnx` và `voices-v1.0.bin`. Công cụ dựng dùng kokoro-onnx, NumPy, SciPy, praat-parselmouth và soundfile. Sắc giọng, nhịp ngắt, tiếng phản xạ sớm và đuôi vang stereo có thể chỉnh theo từng câu. Dùng `--effects` để dựng bốn hiệu ứng vũ trụ. Bản game đọc trực tiếp các WAV trong `assets/audio/genesis`. [Nguồn giọng](../../assets/audio/genesis/CREDITS.txt)

## Đuốc

Mở [torch_standing.blend](torch_standing.blend) để chỉnh đuốc cầm tay, vật phẩm rơi và đuốc đặt sàn. [torch_wall.blend](torch_wall.blend) chứa bản mã, đinh tán, tay đỡ và vòng kẹp. Đế của mẫu đứng nằm ở Z = 0 trong Blender. Lưng bản mã của mẫu treo áp vào mặt Y = 0,5. Game xoay mẫu treo theo mặt được chọn. Cả hai dùng một texture pixel [128 × 128](../../assets/textures/world/tiles/torch.png).

Sau khi chỉnh tay, xuất mẫu sang GLB có trục Y hướng lên, giữ nguyên gốc tọa độ và ghi vào thư mục `assets/models/blocks` với cùng tên. Lệnh `blender -b --python-exit-code 1 -P art/world/build_torches.py` tạo lại cả hai file nguồn, GLB và texture từ script, ghi đè các thay đổi thủ công ở những file này.

## Gói texture và âm thanh cục bộ

Texture thế giới dùng thư mục [assets/textures/world](../../assets/textures/world), âm thanh dùng [assets/audio](../../assets/audio). Để dựng lại các tile từ thư viện đã có trong dự án, chạy `python art/world/sync_world_textures.py`. Công cụ `import_hytale_media.py` và gói đã lưu trong thư mục người dùng dành cho việc chuẩn bị resource pack về sau. Game hiện chỉ nạp tài nguyên cơ sở đi kèm bản build.

## Decrus-024

Mở [Decrus-024.blend](Decrus-024.blend) để chỉnh hai mặt trời, sáu hành tinh và ba mẫu tiểu vệ tinh. Eaturm-12 có địa hình và vỏ mây riêng. Vesper có hai đĩa nghiêng. Mỗi vật liệu dùng ảnh màu pixel 256 × 128 và ảnh chứa roughness ở kênh G, metallic ở kênh B. Các ảnh đã được đóng gói trong file Blender và GLB, bản PNG nằm trong `assets/textures/decrus`.

Để tái tạo bộ tài sản từ công thức, chạy `blender --background --python-exit-code 1 --python art/world/build_decrus.py` từ gốc dự án. Lệnh ghi lại file Blender, texture và GLB. Để đưa chỉnh sửa thủ công vào game, xuất riêng các mesh của từng thiên thể thành GLB cùng tên trong `assets/models/decrus`, với tâm thiên thể ở gốc tọa độ.

## Model cỏ

Mở thư mục [blend/grass](blend/grass). Mỗi loài có một file Blender riêng với texture pixel 128 × 128 đã đóng gói. Bản Meadow Grass trong thư mục này giữ sáu tấm lá của tác giả. Mười một mẫu ban đầu dùng chung cách xếp tấm và UV của Meadow. Bạn có thể thêm tấm, xoay hoặc sửa UV trực tiếp trong từng file.

Một đơn vị Blender bằng một block. Gốc cây ở Z = 0. Wild Sharp cao 2 block, Dry và Wet cao 1,5 block, Winter cao 1,25 block. Danh sách texture nguồn và chiều cao nằm trong [grass_species.json](grass_species.json).

Sau khi lưu, chạy lệnh sau từ gốc dự án để cập nhật model của loài vừa chỉnh. Bỏ phần `-- --only wild_sharp_grass` để xuất cả bộ.

```powershell
blender -b --python-exit-code 1 -P art/world/export_grasses.py -- --only wild_sharp_grass
```

Các model xuất ra nằm trong `assets/models/blocks`. Texture PNG dùng trong gameplay được đồng bộ từ ảnh đã đóng gói trong GLB vào `assets/textures/world/tiles`. Trong thế giới Creative mới, mở túi đồ bằng E và kéo loài cỏ muốn thử xuống hotbar.

## Model cầu thang

Thư mục `blend/stairs/` chứa ba file Blender có UV và texture ván gỗ đã đóng gói. Chỉnh `stair_straight.blend` cho bậc thẳng, `stair_inner.blend` cho góc trong và `stair_outer.blend` cho góc ngoài. Mỗi khối rộng một mét, cao một mét, mặt bậc đầu cao nửa mét. Các vật liệu khác dùng chung ba hình này. Sau khi sửa, chạy Blender ở chế độ nền với `--python art/world/build_stairs.py` từ thư mục dự án để xuất lại GLB trong `assets/models/blocks/`.
