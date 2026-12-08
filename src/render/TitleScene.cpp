#include "render/TitleScene.h"
#include "render/CutoutTexture.h"
#include "world/Atmosphere.h"
#include "world/LunarOrbits.h"

#include "raymath.h"
#include "rlgl.h"
#include "render/GraphicsCommands.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <cmath>
#include <filesystem>
#include <string>
#include <set>
#include <fstream>
#include <iterator>

Shader TitleScene::LoadWorldShader(const char* vertexPath,const char* fragmentPath){
#ifdef ASHEN_DIRECT_RENDERER
    return LoadShader(vertexPath,fragmentPath);
#else
    auto read=[](const char* path){
        std::ifstream file(path,std::ios::binary);
        if(!file)throw std::runtime_error(std::string("Missing shader ")+path);
        return std::string(std::istreambuf_iterator<char>(file),{});
    };
    auto fragment=read(fragmentPath);
    for(std::string name:{"shadow.glsl","cutout.glsl","cloud.glsl","cloud_density.glsl","minerals.glsl","caustics.glsl","orbit.glsl","beam_visibility.glsl"}){
        auto token="#include \""+name+"\"";auto at=fragment.find(token);
        if(at!=std::string::npos)fragment.replace(at,token.size(),read(("shaders/"+name).c_str()));
    }
    auto vertex=vertexPath?read(vertexPath):std::string{};
    for(std::string name:{"plant_wind.glsl","perspective_depth.glsl"}){
        auto token="#include \""+name+"\"";auto at=vertex.find(token);
        if(at!=std::string::npos)vertex.replace(at,token.size(),read(("shaders/"+name).c_str()));
    }
    return LoadShaderFromMemory(vertexPath?vertex.c_str():nullptr,fragment.c_str());
#endif
}

namespace {
constexpr float kPlayerYaw = -17.f;
constexpr int kMaterialMapCount = 12;
constexpr float kBlockSize = 2.5f;
constexpr float kWaterPlayback = 2.f;
constexpr std::array<float,2> kBrazierOffsets{-3.4f,1.43f};
constexpr Vector3 kLightDirection = { .49f, -.278f, 1.f };

unsigned int MakeCloudVolume(){
    constexpr int dim=64;
    std::vector<unsigned char> density(dim*dim*dim);
    auto sample=[](int x,int y,int z,int frequency){
        auto hash=[frequency](int a,int b,int c){
            unsigned n=unsigned(a%frequency)*1597334677u^unsigned(b%frequency)*3812015801u^unsigned(c%frequency)*2798796415u;
            n^=n>>16;n*=2246822519u;n^=n>>13;
            return float(n&65535)/65535.f;
        };
        int cell[3];float t[3];int pos[]{x,y,z};
        for(int axis=0;axis<3;++axis){
            float k=pos[axis]*frequency/64.f;cell[axis]=int(k);k-=cell[axis];t[axis]=k*k*(3-2*k);
        }
        float slice[2];
        for(int dz=0;dz<2;++dz){
            float row[2];
            for(int dy=0;dy<2;++dy)
                row[dy]=std::lerp(hash(cell[0],cell[1]+dy,cell[2]+dz),hash(cell[0]+1,cell[1]+dy,cell[2]+dz),t[0]);
            slice[dz]=std::lerp(row[0],row[1],t[1]);
        }
        return std::lerp(slice[0],slice[1],t[2]);
    };
    for(int z=0;z<dim;++z)for(int y=0;y<dim;++y)for(int x=0;x<dim;++x)
        density[x+dim*(y+dim*z)]=static_cast<unsigned char>(255*(.55f*sample(x,y,z,4)+.29f*sample(x,y,z,9)+.16f*sample(x,y,z,21)));
    return gfx::Volume(dim,density.data());
}

RenderTexture2D CreateDepthTarget(int width, int height) {
    RenderTexture2D target{};
    target.id = rlLoadFramebuffer();
    target.texture.width = width;
    target.texture.height = height;
    if (target.id == 0) return target;

    rlEnableFramebuffer(target.id);
    target.depth.id = rlLoadTextureDepth(width, height, false);
    target.depth.width = width;
    target.depth.height = height;
    target.depth.format = 19; // GL_DEPTH_COMPONENT24, matching raylib's shadow-map example.
    target.depth.mipmaps = 1;
    rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    rlDisableFramebuffer();
    return target;
}

RenderTexture2D CreateHdrTarget(int width, int height, bool* sampleDepth = nullptr) {
    if (sampleDepth) *sampleDepth = false;
    RenderTexture2D target{};
    target.id = rlLoadFramebuffer();
    if (target.id) {
        rlEnableFramebuffer(target.id);
        target.texture = {rlLoadTexture(nullptr, width, height, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1),
                          width, height, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
        target.depth.id = rlLoadTextureDepth(width, height, !sampleDepth);
        target.depth.width=width;target.depth.height=height;target.depth.mipmaps=1;
        rlFramebufferAttach(target.id, target.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, sampleDepth ? RL_ATTACHMENT_TEXTURE2D : RL_ATTACHMENT_RENDERBUFFER, 0);
        const bool complete = rlFramebufferComplete(target.id);
        rlDisableFramebuffer();
        if (complete) {
            if (sampleDepth) *sampleDepth = true;
            return target;
        }
        UnloadRenderTexture(target);
    }
    return LoadRenderTexture(width, height);
}

void DestroyDepthTarget(RenderTexture2D& target) {
    if (target.id > 0) rlUnloadFramebuffer(target.id);
    target = {};
}

void SetModelShader(Model& model, Shader shader) {
    for (int i = 0; i < model.materialCount; ++i) model.materials[i].shader = shader;
}

void DrawPlayerModel(Model& model,Shader shader,Vector3 feet,float turn,float scale){
    const int cutout=GetShaderLocation(shader,"playerCutout"),on=1,off=0;
    SetShaderValue(shader,cutout,&on,SHADER_UNIFORM_INT);
    DrawModelEx(model,feet,{0,1,0},turn,{scale,scale,scale},WHITE);
    SetShaderValue(shader,cutout,&off,SHADER_UNIFORM_INT);
}

void SetModelTexture(Model& model, Texture2D texture) {
    for (int i = 0; i < model.materialCount; ++i) {
        SetMaterialTexture(&model.materials[i], MATERIAL_MAP_ALBEDO, texture);
    }
}

void ReleaseGeneratedModel(Model& model) {
    for (int i = 0; i < model.materialCount; ++i) {
        model.materials[i].shader = {};
        if (model.materials[i].maps != nullptr) {
            for (int map = 0; map < kMaterialMapCount; ++map) model.materials[i].maps[map].texture = {};
        }
    }
    if (model.meshCount > 0) UnloadModel(model);
    model = {};
}

void DrawBlock(Model& model, Vector3 position, Vector3 scale, Color tint, float rotation = 0.0f) {
    DrawModelEx(model, position, { 0.0f, 1.0f, 0.0f }, rotation, scale, tint);
}

float SmoothNoise(float x, float z) {
    const float broad = std::sin(x * 0.011f + std::sin(z * 0.007f)) * 7.0f;
    const float rolling = std::sin(z * 0.019f + x * 0.004f) * 4.2f;
    const float ridgeWave = std::sin(z * 0.012f + x * 0.021f) * std::cos(x * 0.013f) * 6.0f;
    const float mesa = 18.0f * std::exp(-std::pow((x + 92.0f) / 110.0f, 2.0f))
                     * (0.48f + 0.52f * std::sin(z * 0.009f + 0.8f));
    const float farRidge = 24.0f * std::exp(-std::pow((x - 170.0f) / 175.0f, 2.0f))
                         * std::max(0.0f, std::sin(z * 0.005f + 1.1f));
    const float clearing = -5.0f * std::exp(-(x*x + (z - 7.0f)*(z - 7.0f)) / 7000.0f);
    return broad + rolling + ridgeWave + mesa + farRidge + clearing - 2.0f;
}
}

void TitleScene::Initialize(int width, int height, const ModRegistry& mods) {
    hardware_.Initialize();actorMotion_.Initialize();
    temporal_=LoadShader(nullptr,"shaders/temporal.fs");
    sceneShader_ = LoadWorldShader("shaders/terrain.vs", "shaders/terrain.fs");
    titleBackdropShader_=LoadWorldShader(nullptr,"shaders/title_backdrop.fs");
    depthShader_ = LoadWorldShader("shaders/depth.vs", "shaders/depth.fs");
    waterShader_=LoadWorldShader("shaders/river.vs","shaders/river.fs");
    std::array<unsigned char,128*128*2> slopes{};
    std::ifstream stream("assets/textures/world/effects/river_waves.rg8",std::ios::binary);
    if(!stream.read(reinterpret_cast<char*>(slopes.data()),slopes.size()))throw std::runtime_error("Missing river wave normal map");
    std::vector<Color> normals(128*128);
    for(size_t i=0;i<normals.size();++i)normals[i]={slopes[2*i],slopes[2*i+1],255,255};
    Image waves{normals.data(),128,128,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    waveNormals_=LoadTextureFromImage(waves);GenTextureMipmaps(&waveNormals_);
    SetTextureWrap(waveNormals_,TEXTURE_WRAP_REPEAT);SetTextureFilter(waveNormals_,TEXTURE_FILTER_TRILINEAR);
    skyShader_ = LoadWorldShader("shaders/sky.vs", "shaders/sky.fs");
    flameShader_ = LoadShader(nullptr, "shaders/fire.fs");
    shaftShader_=LoadWorldShader(nullptr,"shaders/shafts.fs");
    radianceShader_=LoadShader(nullptr,"shaders/radiance.fs");
    bloomShader_ = LoadShader(nullptr, "shaders/bloom.fs");
    compositeShader_ = LoadWorldShader(nullptr, "shaders/composite.fs");

    uniformLocations_[0] = GetShaderLocation(sceneShader_, "lightDir");
    uniformLocations_[1] = GetShaderLocation(sceneShader_, "viewPos");
    uniformLocations_[2] = GetShaderLocation(sceneShader_, "fogColor");
    uniformLocations_[3] = GetShaderLocation(sceneShader_, "fogNear");
    uniformLocations_[4] = GetShaderLocation(sceneShader_, "fogFar");
    uniformLocations_[5] = GetShaderLocation(sceneShader_, "lightVP0");
    uniformLocations_[6] = GetShaderLocation(sceneShader_, "lightVP1");
    uniformLocations_[7] = GetShaderLocation(sceneShader_, "shadowMap0");
    uniformLocations_[8] = GetShaderLocation(sceneShader_, "shadowMap1");
    worldSurfaceLocation_ = GetShaderLocation(sceneShader_, "worldSurface");

    camera_.position = { 0.0f, 31.0f, 58.0f };
    camera_.target = { 0.0f, 11.0f, -28.0f };
    camera_.up = { 0.0f, 1.0f, 0.0f };
    camera_.fovy = 43.0f;
    camera_.projection = CAMERA_PERSPECTIVE;

    shadowNearCamera_.position = Vector3Subtract(Vector3{ 0.0f, 8.0f, -18.0f }, Vector3Scale(Vector3Normalize(kLightDirection), 230.0f));
    shadowNearCamera_.target = { 0.0f, 8.0f, -18.0f };
    shadowNearCamera_.up = { 0.0f, 1.0f, 0.0f };
    shadowNearCamera_.fovy = 25.0f;
    shadowNearCamera_.projection = CAMERA_ORTHOGRAPHIC;

    shadowFarCamera_.position = Vector3Subtract(Vector3{ 0.0f, 8.0f, -40.0f }, Vector3Scale(Vector3Normalize(kLightDirection), 700.0f));
    shadowFarCamera_.target = { 0.0f, 8.0f, -40.0f };
    shadowFarCamera_.up = { 0.0f, 1.0f, 0.0f };
    shadowFarCamera_.fovy = 270.0f;
    shadowFarCamera_.projection = CAMERA_ORTHOGRAPHIC;

    cube_ = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    shadowReceiver_ = LoadModelFromMesh(GenMeshPlane(9.0f, 9.0f, 1, 1));
    sphere_ = LoadModelFromMesh(GenMeshSphere(1.0f, 12, 8));
    skyDome_ = LoadModelFromMesh(GenMeshSphere(850.0f, 32, 20));
    auto& cloudField=skyDome_.materials[0].maps[MATERIAL_MAP_ALBEDO].texture;
    cloudField=LoadTexture("assets/textures/world/effects/cloud_density.png");
    if(!cloudField.id)throw std::runtime_error("Cannot load cloud density texture");
    GenTextureMipmaps(&cloudField);SetTextureFilter(cloudField,TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(cloudField,TEXTURE_WRAP_REPEAT);
    auto skyMap=[&](int map,const char* uniform,const char* path){
        auto& tex=skyDome_.materials[0].maps[map].texture;
        tex=LoadTexture(path);
        if(!tex.id)throw std::runtime_error(std::string("Cannot load orbital surface ")+path);
        GenTextureMipmaps(&tex);SetTextureFilter(tex,TEXTURE_FILTER_TRILINEAR);
        skyShader_.locs[SHADER_LOC_MAP_ALBEDO+map]=GetShaderLocation(skyShader_,uniform);
    };
    skyMap(MATERIAL_MAP_METALNESS,"planetSurface","assets/textures/decrus/eaturm-12_base.png");
    skyMap(MATERIAL_MAP_ROUGHNESS,"moonSurface",wilds::eaturm::moons[0].texture);
    skyMap(MATERIAL_MAP_OCCLUSION,"outerMoonSurface",wilds::eaturm::moons[1].texture);

    // A single atlas keeps the five visiting planets within the sky pass sampler budget.
    constexpr int tile=128;
    Image atlas=GenImageColor(tile*int(wilds::eaturm::planets.size()),tile,BLACK);
    for(size_t i=0;i<wilds::eaturm::planets.size();++i){
        const auto& planet=wilds::eaturm::planets[i];
        Image surface=LoadImage(planet.texture);
        if(!surface.data)throw std::runtime_error(std::string("Missing planetary surface ")+planet.texture);
        ImageDraw(&atlas,surface,{0,0,float(surface.width),float(surface.height)},{float(i*tile),0,tile,tile},WHITE);
        UnloadImage(surface);
    }
    auto& atlasTexture=skyDome_.materials[0].maps[MATERIAL_MAP_NORMAL].texture;
    atlasTexture=LoadTextureFromImage(atlas);UnloadImage(atlas);
    SetTextureFilter(atlasTexture,TEXTURE_FILTER_BILINEAR);
    skyShader_.locs[SHADER_LOC_MAP_NORMAL]=GetShaderLocation(skyShader_,"systemSurface");

    BuildTerrain();
    playerOverride_=mods.GetPlayerModelOverride();
    BuildPlayer();
    ResizeTargets(width, height);

    for (int i = 0; i < 45; ++i) {
        const float t = i * 2.39996f;
        const float x = playerPosition_.x + 1.2f + std::sin(t) * (1.0f + i % 6);
        const float z = playerPosition_.z - 2.3f - (i % 10) * .6f;
        embers_.push_back({{x, playerPosition_.y + .4f + (i % 11) * .22f, z}, t, .004f + (i % 3)*.0025f});
    }
    initialized_ = true;
}

void TitleScene::LoadWorldTiles(const std::vector<BlockMaterial>& materials) {
    std::map<std::filesystem::path,Texture2D> loaded;
    for(const auto& material:materials) {
        if(loaded.contains(material.albedo)) continue;
        const auto file=material.albedo.string();
        Image tile=LoadImage(file.c_str());
        if(IsImageValid(tile)&&material.albedo.filename()=="Cactus1_Texture.png")ImageResizeNN(&tile,128,128);
        if(!IsImageValid(tile) || tile.width!=128 || tile.height!=128) {
            UnloadImage(tile);
            throw std::runtime_error("Expected a native 128 x 128 block tile: "+file);
        }
        Texture2D texture=material.foliage?LoadBlockMipmaps(tile,128):LoadTextureFromImage(tile);
        UnloadImage(tile);
        if(!IsTextureValid(texture)) throw std::runtime_error("Cannot upload block tile: "+file);
        SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);
        if(!material.foliage)GenTextureMipmaps(&texture);
        loaded.emplace(material.albedo,texture);
        worldTiles_.push_back(texture);
    }
    for(auto& batch:world_)
        SetModelTexture(batch.model,loaded.at(materials[batch.material].albedo));
    SetModelTexture(cube_,loaded.at("assets/textures/world/tiles/masonry.png"));
    SetModelTexture(sphere_,loaded.at("assets/textures/world/tiles/bronze.png"));
    TraceLog(LOG_INFO,"RENDER: loaded %d native world tiles at 128 x 128",static_cast<int>(loaded.size()));
}

float TitleScene::HeightAt(float x, float z) const {
    x = (std::floor(x/kBlockSize)+.5f)*kBlockSize;
    z = (std::floor(z/kBlockSize)+.5f)*kBlockSize;
    const float distance = std::hypot(x - 4.0f, z - 12.0f);
    const float blend = std::clamp((distance - 10.0f) / 18.0f, 0.0f, 1.0f);
    const float ridge = std::max(0.0f, 1.0f - std::abs(z + 114.0f) / 46.0f);
    const float peaks = 9.0f + 14.0f * std::abs(std::sin(x * .061f + z * .031f))
                       + 11.0f * std::abs(std::cos(x * .097f - z * .027f));
    const float raw = std::lerp(SmoothNoise(4, 12), SmoothNoise(x, z), blend) + ridge * ridge * peaks;
    return std::round(raw / kBlockSize)*kBlockSize;
}

void TitleScene::BuildTerrain() {
    constexpr int nx=164, nz=104;
    constexpr float x0=-205, z0=-205;
    const BlockLibrary library("assets/models/blocks");
    leafBlock_=library.Get("leaf_block");
    desert_={library.Get("desert_blossom"),library.Get("prickly_pear"),library.Get("foraged_stick"),library.Get("tumbleweed"),library.Get("dune_slab"),
        {library.Get("stair_straight"),library.Get("stair_inner"),library.Get("stair_outer")}};
    cacti_={library.Get("cactus_stem"),library.Get("cactus_crown"),library.Get("cactus_arm")};
    torches_={library.Get("torch_standing"),library.Get("torch_wall")};
    treeParts_={library.Get("oak_bough"),library.Get("buttress_root"),library.Get("log")};
    for(int i=0;i<wilds::TreeLinkCount;++i)treeParts_[3+i]=library.Get(TextFormat("tree_link_%02d",i));
    for(int i=0;i<wilds::PlantCount;++i)plants_[i]=library.Get(wilds::PlantModels[i].model);
    BlockMeshBuilder blocks(library);
    const auto& grass=library.Get("grass_block");
    const auto& cliff=library.Get("cliff_block");
    const Vector3 cell{kBlockSize,kBlockSize,kBlockSize};
    std::vector<float> heights(nx*nz);
    for(int z=0;z<nz;++z) for(int x=0;x<nx;++x)
        heights[z*nx+x]=HeightAt(x0+(x+.5f)*kBlockSize,z0+(z+.5f)*kBlockSize);

    const auto level=[&](int x,int z){
        return x>=0 && x<nx && z>=0 && z<nz ? heights[z*nx+x] : -35.0f;
    };
    constexpr int dx[]={-1,1,0,0}, dz[]={0,0,-1,1};
    for(int z=0;z<nz;++z) for(int x=0;x<nx;++x) {
        const float y=level(x,z), wx=x0+x*kBlockSize, wz=z0+z*kBlockSize;
        const Vector3 base{wx+.5f*kBlockSize,y-kBlockSize,wz+.5f*kBlockSize};
        std::array<float,4> adjacent{};
        for(int side=0;side<4;++side) adjacent[side]=level(x+dx[side],z+dz[side]);
        const float bottom=*std::min_element(adjacent.begin(),adjacent.end());
        for(float cap=y; cap==y || cap>bottom; cap-=kBlockSize) {
            unsigned mask=cap==y ? Top : 0u;
            for(int side=0;side<4;++side) if(cap>adjacent[side]) mask|=1u<<side;
            blocks.Place(cap==y && y<=29.f ? grass : cliff,{base.x,cap-kBlockSize,base.z},cell,0,mask);
        }
    }

    // Build trees on the same sampled column used by the ground mesh.
    for (int z=-149;z<10;z+=8) for(int x=-125;x<114;x+=7) {
        unsigned seed=static_cast<unsigned>(x)*304219939u ^ static_cast<unsigned>(z)*1181783497u;
        seed^=seed>>16;
        // Two trees on the far bank are framed through the openings in the arcade.
        const bool nearGrove = z == -5 && (x == 8 || x == -20);
        if(seed%9==0 && !nearGrove) continue;
        const float tx = nearGrove ? (x == 8 ? 6.65f : -8.7f) : x+static_cast<float>(seed%5)-2.f;
        const float tz = nearGrove ? -7.5f : z+static_cast<float>((seed>>8)%5)-2.f;
        if (!nearGrove && std::abs(tx-playerPosition_.x)<25 && std::abs(tz-playerPosition_.z)<20) continue;
        if (tz>-60 && tz<-39 && std::abs(tx+15)<15) continue;
        const float y=HeightAt(tx,tz);
        const float u=nearGrove ? (x == 8 ? .87f : .68f) : .69f+.15f*((seed>>16)%5);
        const bool rock=!nearGrove && (seed%11==0 || y>36);
        const bool broadleaf=nearGrove ? x==-20 : seed%4==0;
        const unsigned char shade=static_cast<unsigned char>(218+seed%35);
        blocks.Place(library.Get(rock ? "boulder" : broadleaf ? "oak" : "pine"),
                     {tx,y,tz},{u,u,u},static_cast<int>((seed>>7)%4),AllFaces,
                     broadleaf ? Color{shade,shade,190,255} : Color{211,shade,230,255});
    }

    playerPosition_.y=HeightAt(playerPosition_.x,playerPosition_.z)+.47f;
    const float floor=playerPosition_.y, px=playerPosition_.x, pz=playerPosition_.z;
    for(int row=-11;row<=3;++row) for(int col=-5;col<=4;++col) {
        const bool inlaid=(row==-4 || row==1 || row==-9) && (col+6)%3==0;
        const auto shade=static_cast<unsigned char>(211+((row+12)*31+(col+6)*19)%42);
        const bool worn=((row+12)*7+(col+5)*11)%5<2;
        blocks.Place(library.Get(inlaid ? "wayfinder_slab" : worn ? "weathered_slab" : "terrace_slab"),
            {px+col*1.6f+.8f*(row&1),floor-.68f,pz+row*.96f},{1,1,1},((row+col)&1)*2,AllFaces,
            {shade,shade,shade,255});
    }
    const float archZ=pz-9.4f;
    const auto& wall=library.Get("wall_bay");
    for(int col=0;col<16;++col) {
        const float x=px-15.f+2*col;
        for(int row=0;row<3;++row) blocks.Place(wall,{x,floor-6.f+2*row,archZ});
        blocks.Place(library.Get("coping"),{x,floor,archZ});
    }
    for(int pier=-3;pier<=3;++pier) {
        const float x=px+.9f+4*pier;
        blocks.Place(library.Get("arcade_pier"),{x,floor,archZ});
        if(pier<3) blocks.Place(library.Get(pier==-2 ? "broken_arch" : "arcade_arch"),{x+2,floor+2.18f,archZ});
    }

    const float castleX=-15, castleZ=-48, base=HeightAt(castleX,castleZ);
    for(int col=-5;col<=5;++col) {
        for(float side:{-3.f,3.f}) {
            for(int row=0;row<5;++row) blocks.Place(wall,{castleX+2*col,base-1+2*row,castleZ+side});
            blocks.Place(library.Get("masonry_block"),{castleX+2*col,base+9,castleZ+side});
        }
        blocks.Place(library.Get("roof_block"),{castleX+2*col,base+8.8f,castleZ},{2,.35f,6.f});
    }
    for(int i=0;i<5;++i) {
        const float height=12+(i==2 ? 8.f : static_cast<float>(i%2)*3);
        blocks.Place(library.Get("watchtower"),{castleX-10+i*5.f,base,castleZ+(i%2)*4.f},{1,height/12.f,1});
    }
    for(int i=0;i<static_cast<int>(kBrazierOffsets.size());++i) {
        blocks.Place(library.Get("brazier"),{px+kBrazierOffsets[i],floor,pz-2.25f},{1,1,1},0,AllFaces,WHITE,i);
    }
    world_=blocks.Upload();
    worldMaterials_=library.Materials();
    LoadWorldTiles(worldMaterials_);
}

namespace {
// raylib's default Windows reader uses narrow fopen. Imported skins can live
// in a Unicode profile directory even when the game's working path is ASCII.
unsigned char* readSkinFile(const char* name,int* count) {
    *count=0;
    std::ifstream input(std::filesystem::path(reinterpret_cast<const char8_t*>(name)),std::ios::binary|std::ios::ate);
    if(!input)return nullptr;
    const auto size=input.tellg();
    if(size<=0 || size>128*1024*1024)return nullptr;
    auto* bytes=static_cast<unsigned char*>(MemAlloc(static_cast<unsigned>(size)));
    input.seekg(0);
    if(!bytes || !input.read(reinterpret_cast<char*>(bytes),size)){MemFree(bytes);return nullptr;}
    *count=static_cast<int>(size);
    return bytes;
}
}

void TitleScene::BuildPlayer() {
    ++playerRevision_;
    std::filesystem::path candidate = playerOverride_;
    if (candidate.empty()) {
        for (const char* ext : { ".glb", ".gltf", ".obj" }) {
            const auto file = std::filesystem::path("assets/models") / (std::string(appearance_.female?"player_female":"player") + ext);
            if (std::filesystem::is_regular_file(file)) { candidate = file; break; }
        }
    }
    if (!candidate.empty()) {
        auto file=candidate.u8string();
        auto name=reinterpret_cast<const char*>(file.c_str());
        const bool importedGlb=!playerOverride_.empty() && candidate.extension()==".glb";
        if(importedGlb)SetLoadFileDataCallback(readSkinFile);
        importedPlayer_ = LoadModel(name);
        if(importedGlb)SetLoadFileDataCallback(nullptr);
        hasImportedPlayer_ = importedPlayer_.meshCount > 0;
        if (hasImportedPlayer_) {
            const auto bounds = GetModelBoundingBox(importedPlayer_);
            playerScale_ = 1.83f / std::max(bounds.max.y - bounds.min.y, .001f);
            footOffset_ = -bounds.min.y * playerScale_;
            TraceLog(LOG_INFO, "PLAYER: height %.3f, %i bones", bounds.max.y - bounds.min.y, importedPlayer_.boneCount);
            if (importedPlayer_.boneCount > 0) {
                if(importedGlb)SetLoadFileDataCallback(readSkinFile);
                animations_=LoadModelAnimations(name,&animationCount_);
                if(importedGlb)SetLoadFileDataCallback(nullptr);
            }
            for (int i = 0; i < animationCount_; ++i) {
                if (animations_[i].frameCount < 1 || !IsModelAnimationValid(importedPlayer_, animations_[i])) continue;
                clipIndices_.push_back(i);
            }
            for(int i:clipIndices_)clipNames_.emplace_back(animations_[i].name);
            for(int i=0;i<importedPlayer_.boneCount;++i){
                if(std::strcmp(importedPlayer_.bones[i].name,"head")==0)headBone_=i;
                if(std::strcmp(importedPlayer_.bones[i].name,"hand.L")==0)leftHandBone_=i;
                if(std::strcmp(importedPlayer_.bones[i].name,"pelvis")==0)hipBone_=i;
                if(std::strcmp(importedPlayer_.bones[i].name,"hand.R")==0)rightHandBone_=i;
            }
            rig_.Bind(importedPlayer_);
            travelerAnimator_.Bind(importedPlayer_,animations_,clipIndices_);
            canDress_=playerOverride_.empty() && headBone_>=0;
            if(canDress_) wardrobe_.Bind(importedPlayer_);
            portrait_=LoadRenderTexture(144,144);
            portraitDirty_=true;
            if(portrait_.id) SetTextureFilter(portrait_.texture,TEXTURE_FILTER_BILINEAR);
            if(headBone_>=0) {
                pose_.assign(importedPlayer_.bindPose,importedPlayer_.bindPose+importedPlayer_.boneCount);
                for(int i=0;i<importedPlayer_.boneCount;++i) {
                    int parent=i;
                    for(int depth=0;parent>=0 && parent<importedPlayer_.boneCount && depth<importedPlayer_.boneCount;++depth) {
                        if(parent==headBone_) { headBranch_.push_back(i); break; }
                        parent=importedPlayer_.bones[parent].parent;
                    }
                }
            }
            // Keep first-person visibility attached to animated joints, including facial features.
            for(int m=0;m<importedPlayer_.meshCount&&!headBranch_.empty();++m){
                const Mesh& mesh=importedPlayer_.meshes[m];
                if(!mesh.vaoId||!mesh.boneIds||!mesh.boneWeights)continue;
                std::vector<float> weights(mesh.vertexCount);
                for(int v=0;v<mesh.vertexCount;++v)for(int j=0;j<4;++j){
                    int id=mesh.boneIds[v*4+j];
                    if(std::find(headBranch_.begin(),headBranch_.end(),id)!=headBranch_.end() ||
                       (id<importedPlayer_.boneCount && std::strcmp(importedPlayer_.bones[id].name,"neck")==0))
                        weights[v]+=mesh.boneWeights[v*4+j];
                }
                rlEnableVertexArray(mesh.vaoId);
                auto buffer=rlLoadVertexBuffer(weights.data(),int(weights.size()*sizeof(float)),false);
                rlSetVertexAttribute(12,1,RL_FLOAT,false,0,0);rlEnableVertexAttribute(12);
                rlDisableVertexArray();rlDisableVertexBuffer();headMaskBuffers_.push_back(buffer);
            }
            const auto idle = std::find(clipNames_.begin(), clipNames_.end(), "Idle");
            if (idle != clipNames_.end()) SelectClip(static_cast<int>(idle - clipNames_.begin()));
        }
    }
}

void TitleScene::SetPlayerSkin(const std::filesystem::path& model) {
    if(playerOverride_==model)return;
    auto prints=wardrobe_.print.Directory();
    ReleasePlayer();
    playerOverride_=model;
    BuildPlayer();
    wardrobe_.print.SetDirectory(prints);
    if(canDress_)wardrobe_.Apply(importedPlayer_,appearance_);
    hasHistory_=false;
}

void TitleScene::SetAppearance(const Appearance& look) {
    const bool changeBody=playerOverride_.empty() && appearance_.female!=look.female;
    appearance_=look;
    if(changeBody){
        auto directory=wardrobe_.print.Directory();
        ReleasePlayer();
        BuildPlayer();
        wardrobe_.print.SetDirectory(directory);
    }
    if(canDress_) wardrobe_.Apply(importedPlayer_,look);
    portraitDirty_=true;
}
void TitleScene::RefreshPortrait() {
    if(!portraitDirty_ || !portrait_.id || !hasImportedPlayer_) return;
    portraitDirty_=false;
    Vector3 center=canDress_ ? Vector3{0,1.65f,0} : Vector3Scale(Vector3Add(GetModelBoundingBox(importedPlayer_).min,
                                                           GetModelBoundingBox(importedPlayer_).max),.5f);
    if(canDress_ && !rig_.SkinMatrices().empty()) center=Vector3Transform(center,rig_.SkinMatrices()[headBone_]);
    const float extent=canDress_ ? .74f : 1.83f/playerScale_;
    Camera3D cam{Vector3Add(center,{extent*.23f,extent*.10f,extent*2.f}),center,{0,1,0},extent,CAMERA_ORTHOGRAPHIC};
    Shader unlit{rlGetShaderIdDefault(),rlGetShaderLocsDefault()};
    SetModelShader(importedPlayer_,unlit);
    BeginTextureMode(portrait_);ClearBackground({40,44,44,255});BeginMode3D(cam);
    DrawModel(importedPlayer_,{},1,WHITE);
    if(canDress_) wardrobe_.Draw(unlit,MatrixIdentity(),true);
    EndMode3D();EndTextureMode();
}
void TitleScene::SelectClip(int index) {
    if (index < 0 || index >= static_cast<int>(clipNames_.size())) return;
    clip_ = index;
    clipStart_ = -1.0;
    TraceLog(LOG_INFO, "PLAYER: playing %s", clipNames_[clip_].c_str());
}

void TitleScene::ResizeTargets(int width, int height) {
    width = std::max(width, 1);
    height = std::max(height, 1);
    if (targetWidth_ == width && targetHeight_ == height) return;
    if (sceneTarget_.id > 0) UnloadRenderTexture(sceneTarget_);
    if (titleShadowTarget_.id) UnloadRenderTexture(titleShadowTarget_);
    titleShadowTarget_={};
    for(auto& level:bloomLevels_) if(level.id) UnloadRenderTexture(level);
    if(radianceTarget_.id) UnloadRenderTexture(radianceTarget_);
    targetWidth_ = width;
    targetHeight_ = height;
    sceneTarget_ = CreateHdrTarget(width, height, &hasSceneDepth_);
    SetTextureWrap(sceneTarget_.texture,TEXTURE_WRAP_CLAMP);
    if(hasSceneDepth_)SetTextureWrap(sceneTarget_.depth,TEXTURE_WRAP_CLAMP);
    for(auto* target:{&opaqueCopy_,&waterMirrors_[0],&waterMirrors_[1],&smokeTarget_,&shaftTarget_,&cloudTarget_}){if(target->id)UnloadRenderTexture(*target);*target={};}
    const float bloomScale=std::min(.5f,360.f/height);
    int bw=std::max(1,static_cast<int>(std::round(width*bloomScale)));
    int bh=std::max(1,static_cast<int>(std::round(height*bloomScale)));
    for(auto& level:bloomLevels_) {
        level=CreateHdrTarget(bw,bh);
        SetTextureFilter(level.texture,TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(level.texture,TEXTURE_WRAP_CLAMP);
        bw=std::max(bw/2,1); bh=std::max(bh/2,1);
    }
    radianceTarget_=CreateHdrTarget(std::max(1,width/24),std::max(1,height/24));
    SetTextureFilter(radianceTarget_.texture,TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(radianceTarget_.texture,TEXTURE_WRAP_CLAMP);
    SetTextureFilter(sceneTarget_.texture, TEXTURE_FILTER_BILINEAR);
    TraceLog(LOG_INFO,"RENDER: scene %dx%d, sampled depth %s",width,height,hasSceneDepth_ ? "ready" : "unavailable");

}

void TitleScene::UpdateQuality(const GraphicsSettings& settings) {
    if(appliedFilter_!=settings.textureFilter) {
        static constexpr int filters[]={TEXTURE_FILTER_POINT,TEXTURE_FILTER_POINT,TEXTURE_FILTER_BILINEAR,TEXTURE_FILTER_TRILINEAR};
        const int filter=filters[settings.textureFilter];
        for(auto tile:worldTiles_) {
            if(!tile.id) continue;
            SetTextureFilter(tile,filter);
            if(settings.textureFilter==0)
                rlTextureParameters(tile.id,RL_TEXTURE_MIN_FILTER,RL_TEXTURE_FILTER_NEAREST_MIP_LINEAR);
        }
        for(int i=0;i<importedPlayer_.materialCount;++i) {
            auto& albedo=importedPlayer_.materials[i].maps[MATERIAL_MAP_ALBEDO].texture;
            if(!albedo.id || albedo.id==rlGetTextureIdDefault()) continue;
            if(wardrobe_.UsesPixelFace(albedo)) {SetTextureFilter(albedo,TEXTURE_FILTER_POINT);continue;}
            if(albedo.mipmaps<=1 && filter==TEXTURE_FILTER_TRILINEAR) GenTextureMipmaps(&albedo);
            SetTextureFilter(albedo,filter);
        }
        appliedFilter_=settings.textureFilter;
        TraceLog(LOG_INFO,"RENDER: surface filter %d",appliedFilter_);
    }
    const int resolution=std::max(GraphicsSettings::ShadowPixels[settings.shadows],settings.rays && settings.fog ? 512 : 0);
    if(shadowPixels_!=resolution) {
        DestroyDepthTarget(shadowNear_);
        DestroyDepthTarget(shadowFar_);
        DestroyDepthTarget(shadowLandscape_);
        landscapeShadowSpan_=0;cascadeFrames_={};
        shadowPixels_=resolution;
        TraceLog(LOG_INFO,"RENDER: shadow cascade resolution %d",resolution);
        if(resolution) {
            shadowNear_=CreateDepthTarget(resolution,resolution);
            shadowFar_=CreateDepthTarget(resolution,resolution);
            const int wide=std::clamp(resolution,512,2048);
            shadowLandscape_=CreateDepthTarget(wide,wide);
        }
    }
}

Vector3 TitleScene::PlayerToWorld(Vector3 point) const {
    Vector3 world=Vector3Add(playerPosition_,Vector3RotateByAxisAngle(Vector3Scale(point,playerScale_),{0,1,0},(kPlayerYaw+previewTurn_)*DEG2RAD));
    world.y+=footOffset_;
    return world;
}
float TitleScene::ContactHeight(Vector3 point) const {
    Vector3 world=PlayerToWorld(point);
    int row=static_cast<int>(std::round((world.z-playerPosition_.z)/.96f));
    float col=(world.x-playerPosition_.x-.80f*(row&1))/1.6f;
    float height=(row>=-11 && row<=3 && col>=-5.5f && col<=4.5f) ? playerPosition_.y : HeightAt(world.x,world.z);
    return (height-playerPosition_.y-footOffset_)/playerScale_;
}
void TitleScene::UpdatePose(float timeSeconds, Rectangle view, bool cursorLook) {
    auto project=[&](Vector3 pos){return GetWorldToScreenEx(pos,camera_,static_cast<int>(view.width),static_cast<int>(view.height));};
    labelPosition_=project(Vector3Add(playerPosition_,{0,1.89f,0}));
    if(clipIndices_.empty()) return;
    const auto& clip=animations_[clipIndices_[clip_]];
    if (clipStart_<0) clipStart_=timeSeconds;
    const int frame=static_cast<int>((timeSeconds-clipStart_)*(1000.0/17.0))%clip.frameCount;
    if(headBone_<0) { UpdateModelAnimation(importedPlayer_,clip,frame); return; }
    // raylib exposes accumulated model-space joint transforms. Rotate the head branch
    // about the animated joint without editing shared animation frames.
    std::copy_n(clip.framePoses[frame],clip.boneCount,pose_.begin());
    const Vector3 pivot=pose_[headBone_].translation;
    Vector3 head=Vector3RotateByAxisAngle(Vector3Scale(pivot,playerScale_),{0,1,0},kPlayerYaw*DEG2RAD);
    head=Vector3Add(head,playerPosition_);
    head.y+=footOffset_+.14f;
    const auto pixel=GetWorldToScreenEx(head,camera_,static_cast<int>(view.width),static_cast<int>(view.height));
    const auto mouse=GetMousePosition();
    Vector2 goal{};
    if(cursorLook && IsWindowFocused() && CheckCollisionPointRec(mouse,view)) {
        goal.x=std::clamp((mouse.x-view.x-pixel.x)/(view.height*.63f),-1.f,1.f)*37.f;
        goal.y=std::clamp((mouse.y-view.y-pixel.y)/(view.height*.51f),-1.f,1.f)*22.f;
    }
    const float dt=std::clamp(timeSeconds-lastPoseTime_,0.f,.1f);
    lastPoseTime_=timeSeconds;
    rig_.Contacts(pose_,clipNames_[clip_],[this](Vector3 p){return ContactHeight(p);});
    rig_.Face(pose_,timeSeconds,dt,{goal.x/37.f,goal.y/22.f});
    rig_.Body(pose_,appearance_.female,appearance_.chestSize,dt,(kPlayerYaw+previewTurn_)*DEG2RAD);
    if(canDress_) wardrobe_.SetMouthFrame(rig_.MouthFrame());
    lookAngles_=Vector2Lerp(lookAngles_,goal,1.f-std::exp(-10.f*dt));
    const Quaternion delta=QuaternionFromEuler(lookAngles_.y*DEG2RAD,lookAngles_.x*DEG2RAD,0);
    for(int i:headBranch_) {
        pose_[i].rotation=QuaternionMultiply(delta,pose_[i].rotation);
        pose_[i].translation=Vector3Add(pivot,Vector3RotateByQuaternion(Vector3Subtract(pose_[i].translation,pivot),delta));
    }
    labelPosition_=project(Vector3Add(PlayerToWorld(rig_.HeadTop(pose_)),{0,.045f+wardrobe_.HairClearance()*playerScale_,0}));
    rig_.Skin(importedPlayer_,pose_);
    wardrobe_.Update(rig_.SkinMatrices(),dt,timeSeconds,clipNames_[clip_],-footOffset_/playerScale_,kPlayerYaw+previewTurn_);
}

void TitleScene::PoseTraveler(const char* motion,BlockGesture gesture,float time,float dt,float yaw,float headYaw,float pitch,bool rightHeld,bool leftHeld,const wilds::VoxelWorld* ground,const Vector3* forgeHand,float attackRate,const char* upperPose){
    if(clipIndices_.empty())return;
    travelerAnimator_.Update(motion,gesture,dt,pose_,rightHeld,leftHeld,attackRate,upperPose);
    float floor=-footOffset_/playerScale_;
    if(ground){
        auto& p=ground->player;
        auto turn=MatrixRotateY(PI-yaw);
        rig_.GroundLegs(pose_,floor,dt,[&](Vector3 local){
            auto offset=Vector3Transform(Vector3Scale(local,playerScale_),turn);
            float x=p.x+offset.x,z=p.z+offset.z;
            if(auto support=ground->FootSupport(x,p.y,z))return floor+(*support-p.y)/playerScale_;
            return -std::numeric_limits<float>::infinity();
        });
    }else rig_.GroundLegs(pose_,floor,dt,{});
    rig_.Body(pose_,appearance_.female,appearance_.chestSize,dt,PI-yaw);
    if(forgeHand&&rightHandBone_>=0&&rightHandBone_<int(pose_.size())){
        auto local=Vector3Transform(Vector3Subtract(*forgeHand,{0,footOffset_,0}),MatrixRotateY(yaw-PI));
        auto rotation=QuaternionMultiply(pose_[rightHandBone_].rotation,QuaternionInvert(importedPlayer_.bindPose[rightHandBone_].rotation));
        auto palm=Vector3RotateByQuaternion({0,-.075f,.09f},rotation);
        rig_.PlaceRightHand(pose_,Vector3Scale(Vector3Subtract(local,palm),1/playerScale_));
    }
    if(headBone_<0){
        rig_.Skin(importedPlayer_,pose_);
        return;
    }
    rig_.Face(pose_,time,dt,{std::clamp(-headYaw/.75f,-1.f,1.f),std::clamp(-pitch/.72f,-1.f,1.f)});
    if(canDress_) wardrobe_.SetMouthFrame(rig_.MouthFrame());
    Vector3 pivot=pose_[headBone_].translation;
    // Let the gaze continue downward after the chin reaches the collar.
    // The eye socket stays above the shoulders even at the steepest camera pitch.
    const float headPitch=pitch<0 ? .53f*std::tanh(pitch*.68f/.53f) : pitch*.68f;
    auto rotation=QuaternionFromEuler(-headPitch,-headYaw,0);
    for(int i:headBranch_){
        pose_[i].rotation=QuaternionMultiply(rotation,pose_[i].rotation);
        pose_[i].translation=Vector3Add(pivot,Vector3RotateByQuaternion(Vector3Subtract(pose_[i].translation,pivot),rotation));
    }
    rig_.Skin(importedPlayer_,pose_);
    if(canDress_)wardrobe_.Update(rig_.SkinMatrices(),dt,time,motion,-footOffset_/playerScale_,180-yaw*RAD2DEG);
}

std::optional<Vector3> TitleScene::TravelerEyeOffset(float yaw) const{
    const auto eye=rig_.EyePosition(pose_);
    if(!eye)return {};
    const auto modelEye=Vector3Transform(*eye,importedPlayer_.transform);
    auto offset=Vector3RotateByAxisAngle(Vector3Scale(modelEye,playerScale_),{0,1,0},PI-yaw);
    offset.y+=footOffset_;
    return offset;
}
Vector3 TitleScene::RiderHipOffset() const{
    if(hipBone_<0||hipBone_>=int(pose_.size()))return {0,.78f,0};
    auto p=Vector3Scale(Vector3Transform(pose_[hipBone_].translation,importedPlayer_.transform),playerScale_);
    return {-p.x,p.y+footOffset_-.055f,-p.z};
}
Matrix TitleScene::SwordTransform(Vector3 feet,float yaw,bool left) const{
    const int joint=left?leftHandBone_:rightHandBone_;
    if(joint<0||joint>=int(pose_.size()))return MatrixIdentity();
    // Mesh-local to hand-bone matrices from the two sockets in Player_Sword.blend.
    const Matrix socket=left?Matrix{.9977f,-.0657f,.0175f,-.0058f,-.0206f,-.0473f,.9987f,.1047f,-.0648f,-.9967f,-.0485f,-.0019f,0,0,0,1}:
        Matrix{.9973f,.0561f,-.0479f,-.0030f,.0507f,-.0479f,.9976f,.1050f,.0537f,-.9973f,-.0506f,-.0002f,0,0,0,1};
    const auto& hand=pose_[joint];
    Matrix bone=QuaternionToMatrix(hand.rotation);
    bone.m12=hand.translation.x;bone.m13=hand.translation.y;bone.m14=hand.translation.z;
    auto model=MatrixMultiply(MatrixScale(playerScale_,playerScale_,playerScale_),MatrixRotateY(PI-yaw));
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(socket,bone),model),MatrixTranslate(feet.x,feet.y+footOffset_,feet.z));
}

bool TitleScene::TravelerGrip(Vector3 feet,float yaw,Matrix& grip,bool left) const{
    int joint=left?leftHandBone_:rightHandBone_;
    if(joint<0||joint>=int(pose_.size()))return false;
    const Transform& hand=pose_[joint];
    auto rotation=QuaternionMultiply(hand.rotation,QuaternionInvert(importedPlayer_.bindPose[joint].rotation));
    Vector3 center=Vector3Add(Vector3Scale(hand.translation,playerScale_),Vector3RotateByQuaternion({0,-.075f,.09f},rotation));
    auto turn=MatrixRotateY(PI-yaw);
    feet.y+=footOffset_;
    center=Vector3Add(feet,Vector3Transform(center,turn));
    grip=MatrixMultiply(MatrixMultiply(QuaternionToMatrix(rotation),turn),MatrixTranslate(center.x,center.y,center.z));
    return true;
}

std::array<SoleContact,2> TitleScene::FeetOnGround(Vector3 feet,float yaw) const{
    auto points=rig_.Soles(pose_);feet.y+=footOffset_;
    for(int side=0;side<2;++side){
        auto& sole=points[side];
        if(canDress_)sole.size=wardrobe_.SoleSize(side,sole.size);
        sole.point=Vector3Add(feet,Vector3RotateByAxisAngle(Vector3Scale(sole.point,playerScale_),{0,1,0},PI-yaw));
        sole.yaw=yaw-sole.yaw;sole.size=Vector2Scale(sole.size,playerScale_);
    }
    return points;
}
void TitleScene::CaptureBody(Matrix world){
    if(!capturingMotion_)return;
    auto transform=MatrixMultiply(importedPlayer_.transform,world);
    for(int i=0;i<importedPlayer_.meshCount;++i)moving_.push_back({&importedPlayer_.meshes[i],transform});
}
void TitleScene::DrawTraveler(Shader shader,Vector3 feet,float yaw,bool firstPerson,const Matrix* mount){
    if(!hasImportedPlayer_)return;
    feet.y+=footOffset_;const float turn=180-yaw*RAD2DEG;
    SetModelShader(importedPlayer_,shader);
    auto world=MatrixMultiply(MatrixMultiply(MatrixScale(playerScale_,playerScale_,playerScale_),MatrixRotateY(turn*DEG2RAD)),MatrixTranslate(feet.x,feet.y,feet.z));
    if(mount){
        world=MatrixMultiply(world,*mount);
        const int location=GetShaderLocation(shader,"playerCutout"),on=1,off=0;
        SetShaderValue(shader,location,&on,SHADER_UNIFORM_INT);
        auto transform=MatrixMultiply(importedPlayer_.transform,world);
        for(int i=0;i<importedPlayer_.meshCount;++i)
            DrawMesh(importedPlayer_.meshes[i],importedPlayer_.materials[importedPlayer_.meshMaterial[i]],transform);
        SetShaderValue(shader,location,&off,SHADER_UNIFORM_INT);
    }else DrawPlayerModel(importedPlayer_,shader,feet,turn,playerScale_);
    CaptureBody(world);
    if(canDress_)wardrobe_.Draw(shader,world,false,capturingMotion_?&moving_:nullptr,firstPerson);
}

void TitleScene::SetSceneUniforms(float timeSeconds, const GraphicsSettings& settings,Vector3 eye,Vector3 fireLeft,Vector3 fireRight,Vector3 direction,Vector3 sun,float daylight,bool cycle,bool submerged) {
    const int noTorch=0;const Vector4 unlit{};
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"carriedLight"),&unlit,SHADER_UNIFORM_VEC4);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"torchLightCount"),&noTorch,SHADER_UNIFORM_INT);
    static constexpr float detailGains[]{0.f,.40f,.85f,1.35f};
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"textureDetail"),&detailGains[settings.textures],SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_, GetShaderLocation(sceneShader_, "fireLeft"), &fireLeft, SHADER_UNIFORM_VEC3);
    SetShaderValue(sceneShader_, GetShaderLocation(sceneShader_, "fireRight"), &fireRight, SHADER_UNIFORM_VEC3);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"daylight"),&daylight,SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"solarElevation"),&sun.y,SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_, uniformLocations_[0], &direction, SHADER_UNIFORM_VEC3);
    SetShaderValue(sceneShader_, uniformLocations_[1], &eye, SHADER_UNIFORM_VEC3);
    Vector3 fogColor{.28f,.33f,.36f};
    if(cycle)fogColor=Vector3Lerp({.014f,.023f,.043f},{.54f,.68f,.83f},daylight);
    
    SetShaderValue(sceneShader_, uniformLocations_[2], &fogColor, SHADER_UNIFORM_VEC3);
    const float fogFar = submerged?1800.f:cycle?std::max(96.f,settings.viewDistance*16.f*.92f):settings.fog?248.f:1800.f;
    const float fogNear = submerged?1400.f:settings.fog ? 6.0f : fogFar*.9f;
    const int shadowsEnabled = settings.shadows;
    SetShaderValue(sceneShader_, GetShaderLocation(sceneShader_, "shadowsEnabled"), &shadowsEnabled, SHADER_UNIFORM_INT);
    SetShaderValue(sceneShader_, uniformLocations_[3], &fogNear, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_, uniformLocations_[4], &fogFar, SHADER_UNIFORM_FLOAT);

    for (int i = 0; i < 2; ++i) {
        SetShaderValueMatrix(sceneShader_, uniformLocations_[5 + i], lightMatrices_[i]);
        const int slot = 12 + i;
        SetShaderValue(sceneShader_, uniformLocations_[7 + i], &slot, SHADER_UNIFORM_INT);
        rlActiveTextureSlot(slot);
        rlEnableTexture(i == 0 ? shadowNear_.depth.id : shadowFar_.depth.id);
    }
    rlActiveTextureSlot(0);
    constexpr int landscapeSlot=6;
    SetShaderValueMatrix(sceneShader_,GetShaderLocation(sceneShader_,"landscapeVP"),lightMatrices_[2]);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"landscapeShadow"),&landscapeSlot,SHADER_UNIFORM_INT);
    rlActiveTextureSlot(landscapeSlot);rlEnableTexture(shadowLandscape_.depth.id);rlActiveTextureSlot(0);
    const int pointSlot=10,pointPixels=pointAtlas_.texture.width/6;
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"pointShadowAtlas"),&pointSlot,SHADER_UNIFORM_INT);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"pointShadowPixels"),&pointPixels,SHADER_UNIFORM_INT);
    rlActiveTextureSlot(pointSlot);rlEnableTexture(pointAtlas_.depth.id);rlActiveTextureSlot(0);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"pcfRadius"),&settings.shadowFilter,SHADER_UNIFORM_INT);
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"sunDir"),&sun,SHADER_UNIFORM_VEC3);
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"daylight"),&daylight,SHADER_UNIFORM_FLOAT);
    const int skyTime = GetShaderLocation(skyShader_, "time");
    SetShaderValue(skyShader_, skyTime, &timeSeconds, SHADER_UNIFORM_FLOAT);
}

void TitleScene::DrawWorld(bool depthOnly, float timeSeconds) {
    Shader active = depthOnly ? depthShader_ : sceneShader_;
    const Vector3 dark{};
    const int emission=GetShaderLocation(sceneShader_,"emission");
    if(!depthOnly) SetShaderValue(sceneShader_,emission,&dark,SHADER_UNIFORM_VEC3);
    const int worldSurface=1, modelSurface=0;
    if(!depthOnly) SetShaderValue(sceneShader_,worldSurfaceLocation_,&worldSurface,SHADER_UNIFORM_INT);
    SetModelShader(cube_, active);
    SetModelShader(sphere_, active);
    if (hasImportedPlayer_) SetModelShader(importedPlayer_, active);

    const int leafLocation=GetShaderLocation(active,"foliage");
    SetShaderValue(active,GetShaderLocation(active,"windTime"),&timeSeconds,SHADER_UNIFORM_FLOAT);
    if(!titleBackdrop_.id)for(auto& batch:world_) {
        const int leafy=worldMaterials_[batch.material].foliage;
        SetShaderValue(active,leafLocation,&leafy,SHADER_UNIFORM_INT);
        if(leafy) rlDisableBackfaceCulling();
        SetModelShader(batch.model,active);
        if(!depthOnly) {
            const auto& material=worldMaterials_[batch.material];
            SetShaderValue(active,GetShaderLocation(active,"surfaceRoughness"),&material.roughness,SHADER_UNIFORM_FLOAT);
            Vector3 glow=material.emission;
            if(batch.fireIndex>=0) {
                const float phase=kBrazierOffsets[batch.fireIndex];
                glow=Vector3Scale(glow,.92f+.08f*std::sin(timeSeconds*5.6f+phase));
            }
            SetShaderValue(sceneShader_,emission,&glow,SHADER_UNIFORM_VEC3);
        }
        DrawModel(batch.model,{},1.f,WHITE);
        if(leafy) rlEnableBackfaceCulling();
    }
    const int opaque=0;
    SetShaderValue(active,leafLocation,&opaque,SHADER_UNIFORM_INT);
    if(!depthOnly) {
        SetShaderValue(sceneShader_,emission,&dark,SHADER_UNIFORM_VEC3);
        SetShaderValue(sceneShader_,worldSurfaceLocation_,&modelSurface,SHADER_UNIFORM_INT);
    }
    const float floor=playerPosition_.y, px=playerPosition_.x, pz=playerPosition_.z;
    if (playerVisible_ && hasImportedPlayer_) {
        const int titleAvatarLighting=titleBackdrop_.id?1:0;
        const float titleActorRoughness=titleBackdrop_.id?.74f:0.f;
        if(!depthOnly){
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"travelerSkin"),&titleAvatarLighting,SHADER_UNIFORM_INT);
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"titleAvatarLighting"),&titleAvatarLighting,SHADER_UNIFORM_INT);
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"actorRoughness"),&titleActorRoughness,SHADER_UNIFORM_FLOAT);
        }
        DrawPlayerModel(importedPlayer_,active,{px,floor+footOffset_,pz},kPlayerYaw+previewTurn_,playerScale_);
        Matrix world=MatrixMultiply(MatrixMultiply(MatrixScale(playerScale_,playerScale_,playerScale_),
                        MatrixRotateY((kPlayerYaw+previewTurn_)*DEG2RAD)),MatrixTranslate(px,floor+footOffset_,pz));
        CaptureBody(world);wardrobe_.Draw(active,world,false,capturingMotion_?&moving_:nullptr);
        if(!depthOnly){
            const int off=0;const float defaultRoughness=0.f;
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"travelerSkin"),&off,SHADER_UNIFORM_INT);
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"titleAvatarLighting"),&off,SHADER_UNIFORM_INT);
            SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"actorRoughness"),&defaultRoughness,SHADER_UNIFORM_FLOAT);
        }
    } else if(playerVisible_) {
        DrawWarrior(timeSeconds);
    }

    if (!depthOnly && !titleBackdrop_.id) {
        for(float dx:kBrazierOffsets)DrawFire(camera_,{px+dx,floor+.95f,pz-2.25f},timeSeconds,1.f);
        SetModelShader(sphere_, sceneShader_);
        const Vector3 spark{1.8f,.58f,.105f};
        SetShaderValue(sceneShader_,emission,&spark,SHADER_UNIFORM_VEC3);
        for (const Ember& ember : embers_) {
            const float bob = std::sin(timeSeconds * 0.7f + ember.phase) * 0.55f;
            const float drift = std::sin(timeSeconds * 0.16f + ember.phase) * 0.7f;
            const float pulse = 0.75f + 0.25f * std::sin(timeSeconds * 2.0f + ember.phase);
            DrawModelEx(sphere_, { ember.position.x + drift, ember.position.y + bob, ember.position.z },
                        { 0.0f, 1.0f, 0.0f }, 0.0f,
                        { ember.size * pulse, ember.size * pulse, ember.size * pulse }, { 255, 150, 72, 255 });
        }
        SetShaderValue(sceneShader_,emission,&dark,SHADER_UNIFORM_VEC3);
    }
}

void TitleScene::DrawFire(const Camera3D& camera,Vector3 base,float time,float size) {
    SetShaderValue(flameShader_,GetShaderLocation(flameShader_,"time"),&time,SHADER_UNIFORM_FLOAT);
    const Texture2D white{rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    rlDisableDepthMask();BeginBlendMode(BLEND_ADDITIVE);BeginShaderMode(flameShader_);
    DrawBillboardPro(camera,white,{0,0,1,1},base,{0,1,0},{1.08f*size,.94f*size},{.54f*size,.10f*size},0,WHITE);
    EndShaderMode();EndBlendMode();rlEnableDepthMask();
}

void TitleScene::DrawWarrior(float timeSeconds) {
    const float x = playerPosition_.x;
    const float y = playerPosition_.y;
    const float z = playerPosition_.z;
    const float sway = std::sin(timeSeconds * 0.75f) * 2.5f;
    const Color cloak = { 73, 39, 48, 255 };
    const Color iron = { 119, 123, 128, 255 };
    const Color darkIron = { 54, 61, 70, 255 };
    const Color leather = { 95, 63, 45, 255 };

    DrawBlock(cube_, { x, y + 0.65f, z }, { 0.45f, 0.78f, 0.32f }, cloak, sway);
    DrawBlock(cube_, { x, y + 0.97f, z + 0.03f }, { 0.53f, 0.40f, 0.38f }, darkIron, sway);
    DrawBlock(cube_, { x, y + 1.20f, z - 0.03f }, { 0.34f, 0.16f, 0.35f }, iron, sway);
    DrawModelEx(sphere_, { x, y + 1.52f, z }, { 0.0f, 1.0f, 0.0f }, 0.0f, { 0.27f, 0.30f, 0.25f }, leather);
    DrawBlock(cube_, { x - 0.30f, y + 1.04f, z }, { 0.27f, 0.18f, 0.38f }, iron, -14.0f);
    DrawBlock(cube_, { x + 0.30f, y + 1.04f, z }, { 0.27f, 0.18f, 0.38f }, iron, 14.0f);
    DrawBlock(cube_, { x - 0.42f, y + 0.68f, z - 0.02f }, { 0.17f, 0.45f, 0.19f }, leather, -9.0f);
    DrawBlock(cube_, { x + 0.42f, y + 0.68f, z - 0.02f }, { 0.17f, 0.45f, 0.19f }, leather, 8.0f);
    DrawBlock(cube_, { x - 0.14f, y + 0.20f, z }, { 0.20f, 0.47f, 0.23f }, darkIron, 2.0f);
    DrawBlock(cube_, { x + 0.14f, y + 0.20f, z }, { 0.20f, 0.47f, 0.23f }, darkIron, -2.0f);
    DrawBlock(cube_, { x + 0.57f, y + 0.56f, z - 0.20f }, { 0.075f, 0.92f, 0.10f }, iron, 0.0f);
    DrawBlock(cube_, { x + 0.57f, y + 1.04f, z - 0.20f }, { 0.18f, 0.20f, 0.20f }, leather, 0.0f);
    DrawBlock(cube_, { x - 0.50f, y + 0.72f, z + 0.13f }, { 0.34f, 0.45f, 0.10f }, { 88, 57, 51, 255 }, -8.0f);
    DrawBlock(cube_, { x - 0.50f, y + 0.73f, z + 0.20f }, { 0.18f, 0.29f, 0.04f }, { 181, 139, 82, 255 }, -8.0f);
}

void TitleScene::DrawBloom() {
    const int texelLoc=GetShaderLocation(bloomShader_,"texelSize");
    const int stageLoc=GetShaderLocation(bloomShader_,"stage");
    auto pass=[&](Texture2D source,const RenderTexture2D& target,int stage) {
        BeginTextureMode(target);
        if(stage==2) BeginBlendMode(BLEND_ADDITIVE);
        BeginShaderMode(bloomShader_);
        const Vector2 texel{1.f/source.width,1.f/source.height};
        SetShaderValue(bloomShader_,texelLoc,&texel,SHADER_UNIFORM_VEC2);
        SetShaderValue(bloomShader_,stageLoc,&stage,SHADER_UNIFORM_INT);
        DrawTexturePro(source,{0,0,static_cast<float>(source.width),-static_cast<float>(source.height)},
                       {0,0,static_cast<float>(target.texture.width),static_cast<float>(target.texture.height)},{},0,WHITE);
        EndShaderMode();
        if(stage==2) EndBlendMode();
        EndTextureMode();
    };
    Texture2D source=sceneTarget_.texture;
    for(size_t i=0;i<bloomLevels_.size();++i) {
        pass(source,bloomLevels_[i],i==0 ? 0 : 1);
        source=bloomLevels_[i].texture;
    }
    for(size_t i=bloomLevels_.size()-1;i>0;--i)
        pass(bloomLevels_[i].texture,bloomLevels_[i-1],2);
}

void TitleScene::BeginFrame(float timeSeconds, const GraphicsSettings& settings,Texture2D titleBackdrop) {
    if (!initialized_) return;
    titleBackdrop_=titleBackdrop;
    titleShadowEnabled_=settings.shadows!=0;
    const Rectangle view=settings.Viewport();
    const float sway = settings.cameraMotion ? std::sin(timeSeconds * .12f) * .10f : 0.0f;
    camera_.position = Vector3Add(playerPosition_, { .60f + sway, 1.21f, 3.85f });
    camera_.target = Vector3Add(playerPosition_, { -1.10f, .95f, 0 });
    if(fitting_) {
        // Keep the figure on the right across wide and letterboxed viewports.
        const float offset=.40f*1.54f*view.width/view.height;
        camera_.position=Vector3Add(playerPosition_,{.17f,1.22f,3.86f});
        camera_.target=Vector3Add(playerPosition_,{-offset,.99f,0});
    }
    float rotationDt=std::clamp(timeSeconds-lastPoseTime_,0.f,.075f);
    previewTurn_+=std::remainder(turnGoal_-previewTurn_,360.f)*(1.f-std::exp(-16.f*rotationDt));
    UpdatePose(timeSeconds,view,settings.cursorLook!=0 && !fitting_);
    RefreshPortrait();
    if(!titleBackdrop_.id&&settings.rayShadows&&hardware_.NeedsGeometry(1)){
        std::vector<float> triangles;
        for(const auto& batch:world_){
            if(worldMaterials_[batch.material].foliage)continue;
            for(int m=0;m<batch.model.meshCount;++m){
                const Mesh& mesh=batch.model.meshes[m];
                for(int k=0;k<3*mesh.triangleCount;++k){const float* v=mesh.vertices+3*(mesh.indices?mesh.indices[k]:k);triangles.insert(triangles.end(),v,v+3);}
            }
        }
        hardware_.Geometry(1,triangles);
    }
    const Vector3 noFire{0,-5000,0};
    RenderView(timeSeconds,settings,camera_,playerPosition_,{0,16,-54},
        titleBackdrop_.id?noFire:Vector3Add(playerPosition_,{kBrazierOffsets[0],1.19f,-2.25f}),titleBackdrop_.id?noFire:Vector3Add(playerPosition_,{kBrazierOffsets[1],1.19f,-2.25f}),
        [this,timeSeconds](Shader,Pass pass){DrawWorld(pass==Pass::Shadow||pass==Pass::PointShadow,timeSeconds);});
}

void TitleScene::JitterProjection() const {
    if(!jitter_.x&&!jitter_.y)return;
    Matrix p=rlGetMatrixProjection();p.m8-=2*jitter_.x/targetWidth_;p.m9-=2*jitter_.y/targetHeight_;rlSetMatrixProjection(p);
}
void TitleScene::BindPointShadows(Shader shader,const GraphicsSettings& settings) const{
    const int slot=14,pixels=pointAtlas_.texture.width/6;
    SetShaderValue(shader,GetShaderLocation(shader,"localShadows"),&settings.localShadows,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"pointShadowAtlas"),&slot,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"pointShadowPixels"),&pixels,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"shadowsEnabled"),&settings.shadows,SHADER_UNIFORM_INT);
    SetShaderValue(shader,GetShaderLocation(shader,"pcfRadius"),&settings.shadowFilter,SHADER_UNIFORM_INT);
    rlActiveTextureSlot(slot);rlEnableTexture(pointAtlas_.depth.id);rlActiveTextureSlot(0);
}
void TitleScene::DrawPointShadows(const LocalLights& lights,Vector3 eye,int quality,float time,uint64_t revision,const GeometryPass& draw){
    constexpr int resolutions[]{0,96,192,320};
    const int pixels=resolutions[quality];
    if(pointAtlas_.texture.width!=6*pixels){
        DestroyDepthTarget(pointAtlas_);
        shadowRows_={};
        if(pixels)pointAtlas_=CreateDepthTarget(6*pixels,int(lights.size())*pixels);
    }
    if(!pointAtlas_.depth.id)return;
    constexpr Vector3 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    constexpr Vector3 ups[]={{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
    constexpr float nearPlane=.035f;
    const float edge=nearPlane*pixels/(pixels-8.f);
    for(int slot:{10,14}){rlActiveTextureSlot(slot);rlDisableTexture();}
    rlActiveTextureSlot(0);
    BeginTextureMode(pointAtlas_);
    const bool perRow=gfx::SupportsDepthRegionClear();
    if(!perRow)rlClearScreenBuffers();
    for(size_t i=0;i<lights.size();++i){
        const auto source=lights[i];
        auto& row=shadowRows_[i];
        if(source.w<=0){row={};continue;}
        Vector3 center{source.x,source.y,source.z};
        const bool distant=Vector3DistanceSqr(center,eye)>16.f*16.f;
        if(perRow&&distant&&Vector4Equals(row.light,source)&&row.revision==revision&&time>=row.time&&time-row.time<.18f)continue;
        shadowSource_=source;
        shadowSourceSlot_=int(i);
        row={source,time,revision};
        const int y=int(i)*pixels;
        if(perRow)gfx::ClearDepthRegion(0,y,6*pixels,pixels);
        Matrix projection=MatrixFrustum(-edge,edge,-edge,edge,nearPlane,source.w);
        for(int face=0;face<6;++face){
            Camera3D camera{center,Vector3Add(center,axes[face]),ups[face],90,CAMERA_PERSPECTIVE};
            rlViewport(face*pixels,y,pixels,pixels);
            BeginMode3D(camera);rlSetMatrixProjection(projection);
            draw(depthShader_,Pass::PointShadow);
            EndMode3D();
        }
    }
    EndTextureMode();
}
void TitleScene::RenderView(float timeSeconds,const GraphicsSettings& settings,const Camera3D& viewCamera,
                           Vector3 focusNear,Vector3 focusFar,Vector3 fireLeft,Vector3 fireRight,const GeometryPass& draw,double phase,float immersion,const WaterGeometry& water,const wilds::ReflectionAreas& reflectionWeights,LocalLights lights,uint64_t casterRevision,const wilds::WeatherLook& weather,const std::function<void(Texture2D)>& particles,const wilds::WeatherEffects* pools,bool inLava,const std::function<void()>& bloomOnly,const std::function<void(bool)>& kilnSmoke,float terrainReveal,Vector2 cameraFromPlayer) {
    const bool submerged=immersion>0||inLava;
    const bool cycle=phase>=0;
    const Rectangle view=settings.Viewport();
    Vector3 sun{1,0,0},moonlight=Vector3Negate(Vector3Normalize(kLightDirection));
    std::array<Vector3,4> titleLanternDirections{};
    const std::array<Vector3,4> titleLanternColors{{{.40f,.20f,.06f},{.22f,.11f,.035f},{.12f,.06f,.02f},{.16f,.075f,.022f}}};
    float lightVisibility=1.f,lunarFill=1.f;
    bool solarKey=false;
    if(cycle){
        using namespace wilds::eaturm;
        const auto sky=moonSky(viewCamera.position,phase);
        const Vector3 eye{0,radius+viewCamera.position.y,0};
        const auto primary=sky.stars[0];
        sun=Vector3Normalize(Vector3Subtract({primary.x,primary.y,primary.z},eye));
        moonlight=sky.toInner;
        const float horizon=-std::acos(radius/(radius+std::max(0.f,viewCamera.position.y)));
        const float solarAltitude=std::asin(std::clamp(sun.y,-1.f,1.f))-horizon;
        solarKey=solarAltitude>=0;
        const float dawn=std::clamp(solarAltitude/.045f,0.f,1.f);
        lightVisibility=solarKey?dawn*dawn*(3-2*dawn):
            std::min(1.f,sky.innerVisibility*sky.moonlight[0])*std::clamp(-solarAltitude/.035f,0.f,1.f);
        lunarFill=std::min(1.f,sky.aboveLimb[0]*sky.moonlight[0]+sky.aboveLimb[1]*sky.moonlight[1]);
        const float glow=std::min(1.f,sky.moonlight[0]);
        const float spin=float(spinAngle(phase));
        SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"siderealAngle"),&spin,SHADER_UNIFORM_FLOAT);
        SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"lunarGlow"),&glow,SHADER_UNIFORM_FLOAT);
        SetShaderValueV(skyShader_,GetShaderLocation(skyShader_,"moonBodies"),sky.bodies.data(),SHADER_UNIFORM_VEC4,int(sky.bodies.size()));
        SetShaderValueV(skyShader_,GetShaderLocation(skyShader_,"moonPoles"),sky.poles.data(),SHADER_UNIFORM_VEC4,2);
        SetShaderValueV(skyShader_,GetShaderLocation(skyShader_,"stellarBodies"),sky.stars.data(),SHADER_UNIFORM_VEC4,2);
        SetShaderValueV(skyShader_,GetShaderLocation(skyShader_,"systemPlanets"),sky.planetsFromEye.data(),SHADER_UNIFORM_VEC4,int(sky.planetsFromEye.size()));
    }
    if(!cycle&&titleBackdrop_.id&&view.width>0&&view.height>0){
        const float imageAspect=float(titleBackdrop_.width)/std::max(1,titleBackdrop_.height);
        const float viewAspect=view.width/view.height;
        float cropLeft=0,cropTop=0,cropWidth=1,cropHeight=1;
        if(imageAspect>viewAspect){cropWidth=viewAspect/imageAspect;cropLeft=(1.f-cropWidth)*.5f;}
        else {cropHeight=imageAspect/viewAspect;cropTop=(1.f-cropHeight)*.5f;}
        auto sourcePoint=[&](Vector2 uv){
            return Vector2{(uv.x-cropLeft)/cropWidth*view.width,(uv.y-cropTop)/cropHeight*view.height};
        };
        const Vector2 head=GetWorldToScreenEx(Vector3Add(focusNear,{0,1.62f,0}),viewCamera,int(view.width),int(view.height));
        const Vector2 moon=sourcePoint({.752f,.107f});
        const float horizontalOffset=(moon.x-head.x)/view.width;
        const float verticalOffset=(head.y-moon.y)/view.height;
        const Vector3 forward=Vector3Normalize(Vector3Subtract(viewCamera.target,viewCamera.position));
        const Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,viewCamera.up));
        const Vector3 worldUp{0,1,0};
        const Vector3 towardMoon=Vector3Normalize(Vector3Add(Vector3Scale(right,horizontalOffset>=0?1.f:-1.f),Vector3Scale(forward,.55f)));
        const float elevation=std::clamp(.53f+std::max(0.f,verticalOffset)*.75f,.53f,.68f);
        moonlight=Vector3Normalize(Vector3Add(Vector3Scale(towardMoon,std::sqrt(1.f-elevation*elevation)),Vector3Scale(worldUp,elevation)));
        auto lightDirection=[&](Vector2 uv,float sceneDepth){
            const Vector2 point=sourcePoint(uv);
            const float dx=std::clamp((point.x-head.x)/(view.width*.20f),-1.2f,1.2f);
            const float dy=(head.y-point.y)/view.height;
            const Vector3 side=Vector3Scale(right,dx);
            const Vector3 depth=Vector3Scale(forward,sceneDepth*.48f);
            const Vector3 above=Vector3{0,.22f+std::clamp(dy,-.2f,.2f)*.2f,0};
            return Vector3Normalize(Vector3Add(Vector3Add(side,depth),above));
        };
        titleLanternDirections={lightDirection({.871f,.520f},-1.f),lightDirection({.146f,.309f},1.f),
                                lightDirection({.249f,.238f},1.f),lightDirection({.639f,.211f},1.f)};
    }
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"lunarDir"),&moonlight,SHADER_UNIFORM_VEC3);
    const Vector3 toLight=solarKey?sun:moonlight;
    const Vector3 direction=Vector3Negate(toLight);
    directionalLight_=Vector3Scale(toLight,lightVisibility);
    const float blend=std::clamp((sun.y+.13f)/.36f,0.f,1.f);
    const float daylight=cycle?blend*blend*(3-2*blend):-1.f;
    sceneDaylight_=daylight;
    const float scale=GraphicsSettings::ScalePercent[settings.renderScale]*.01f;
    int mode=hardware_.Dlss()?settings.dlss:0;
    auto size=mode?hardware_.Resolution(mode,int(view.width),int(view.height)):
        std::array{int(std::round(view.width*scale)),int(std::round(view.height*scale))};
    bool resize=size[0]!=targetWidth_||size[1]!=targetHeight_;
    ResizeTargets(size[0],size[1]);
    const bool titlePhotoPass=!cycle&&titleBackdrop_.id&&hasSceneDepth_;
    if(titlePhotoPass&&settings.shadows&&!titleShadowTarget_.id){
        titleShadowTarget_=CreateHdrTarget(targetWidth_,targetHeight_);
        if(titleShadowTarget_.id){
            SetTextureFilter(titleShadowTarget_.texture,TEXTURE_FILTER_BILINEAR);
            SetTextureWrap(titleShadowTarget_.texture,TEXTURE_WRAP_CLAMP);
        }
    }
    const bool titleShadowMaskEnabled=titlePhotoPass&&settings.shadows&&titleShadowTarget_.id&&
        shadowReceiver_.meshCount&&playerVisible_&&hasImportedPlayer_;
    auto targets=hardware_.Prepare(targetWidth_,targetHeight_,int(view.width),int(view.height),mode,settings.rayShadows!=0);
    auto halton=[](int n,int base){float x=0,f=1.f/base;while(n){x+=f*(n%base);n/=base;f/=base;}return x-.5f;};
    int seq=(sample_++%16)+1;
    jitter_=targets.output?Vector2{halton(seq,2),halton(seq,3)}:Vector2{};
    UpdateQuality(settings);
    for(auto shader:{sceneShader_,depthShader_})
        SetShaderValue(shader,GetShaderLocation(shader,"stormWind"),&weather.wind,SHADER_UNIFORM_FLOAT);
    const float stormDark=weather.SolarDimming();
    const float mistStrength=cycle&&settings.floatingMist?settings.mistDensity*.01f*weather.mistExposure:0.f;
    const bool needsVolume=settings.clouds==2||mistStrength>.001f;
    if(needsVolume&&!cloudVolume_)cloudVolume_=MakeCloudVolume();
    const int cloudMode=settings.clouds==2&&weather.islandClouds?3:settings.clouds;
    const float altitude=viewCamera.position.y;
    const float air=cycle?1.f-wilds::atmosphere::spaceFraction(altitude):1.f;
    const Vector2 orbitalView{cycle?wilds::atmosphere::altitudeBlend(altitude,wilds::atmosphere::lower,wilds::atmosphere::vacuum):0.f,1.f-air*air};
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"orbitalView"),&orbitalView,SHADER_UNIFORM_VEC2);
    const int volumeSlot=15;
    const int skyOnlyClouds=!hasSceneDepth_;
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"mirrorClouds"),&skyOnlyClouds,SHADER_UNIFORM_INT);
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"mirrorEye"),&viewCamera.position,SHADER_UNIFORM_VEC3);
    for(auto shader:{skyShader_,compositeShader_,sceneShader_,waterShader_,shaftShader_}){
        SetShaderValue(shader,GetShaderLocation(shader,"cloudShadowQuality"),&settings.cloudShadowQuality,SHADER_UNIFORM_INT);
        SetShaderValue(shader,GetShaderLocation(shader,"cloudShadows"),&settings.cloudShadows,SHADER_UNIFORM_INT);
        SetShaderValue(shader,GetShaderLocation(shader,"cloudMode"),&cloudMode,SHADER_UNIFORM_INT);
        SetShaderValue(shader,GetShaderLocation(shader,"cloudVolume"),&volumeSlot,SHADER_UNIFORM_INT);
    }
    if(needsVolume){rlActiveTextureSlot(volumeSlot);gfx::UseVolume(cloudVolume_);rlActiveTextureSlot(0);}
    for(auto shader:{sceneShader_,skyShader_,waterShader_,compositeShader_}){
        SetShaderValue(shader,GetShaderLocation(shader,"lightVisibility"),&lightVisibility,SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader,GetShaderLocation(shader,"stormDark"),&stormDark,SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader,GetShaderLocation(shader,"skyPigment"),&weather.pigment,SHADER_UNIFORM_VEC3);
        SetShaderValue(shader,GetShaderLocation(shader,"overcast"),&weather.cloud,SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader,GetShaderLocation(shader,"lightning"),&weather.flash,SHADER_UNIFORM_FLOAT);
    }
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"lunarFill"),&lunarFill,SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"outdoorView"),&weather.outdoorView,SHADER_UNIFORM_FLOAT);
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"cloudBanks"),&weather.banks,SHADER_UNIFORM_VEC4);
    const int off=0;
    for(auto shader:{sceneShader_,depthShader_})
        SetShaderValue(shader,GetShaderLocation(shader,"tileAtlas"),&off,SHADER_UNIFORM_INT);
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"waterSurface"),&off,SHADER_UNIFORM_INT);
    shadowFarCamera_.fovy=cycle?175.f:250.f;
    const Vector3 shadowUp=std::abs(direction.y)>.999f?Vector3{0,0,1}:Vector3{0,1,0};
    shadowNearCamera_.up=shadowFarCamera_.up=shadowUp;
    auto snap=[&](Vector3 focus,float span){
        Vector3 right=Vector3Normalize(Vector3CrossProduct(direction,shadowUp));
        Vector3 up=Vector3CrossProduct(right,direction);
        float texel=span/std::max(1,shadowPixels_);
        for(Vector3 axis:{right,up}){
            float v=Vector3DotProduct(focus,axis);
            focus=Vector3Add(focus,Vector3Scale(axis,std::round(v/texel)*texel-v));
        }
        return focus;
    };
    focusNear=snap(focusNear,shadowNearCamera_.fovy);focusFar=snap(focusFar,shadowFarCamera_.fovy);
    shadowNearCamera_.target = focusNear;
    shadowNearCamera_.position = Vector3Subtract(focusNear, Vector3Scale(direction, 95.0f));
    shadowFarCamera_.target = focusFar;
    shadowFarCamera_.position = Vector3Subtract(focusFar, Vector3Scale(direction, 240.0f));

    // Two directional shadow cascades: crisp local detail and broad silhouettes across the valley.
    for (int cascade = 0; shadowPixels_>0 && cascade < 2; ++cascade) {
        const bool nearCascade = cascade == 0;
        auto& cached=cascadeFrames_[cascade];
        const double wall=GetTime();
        const auto center=nearCascade?focusNear:focusFar;
        const double interval=nearCascade?1./120.:.06;
        const float tolerance=nearCascade?.0625f:9.f;
        if(cycle&&cached.time>=0&&wall-cached.time<interval&&cached.revision==casterRevision&&
           Vector3DistanceSqr(center,cached.center)<tolerance&&Vector3DotProduct(direction,cached.direction)>.9999f)continue;
        cached={cycle?wall:-1.,center,direction,casterRevision};
        const Camera3D& lightCamera = nearCascade ? shadowNearCamera_ : shadowFarCamera_;
        RenderTexture2D& target = nearCascade ? shadowNear_ : shadowFar_;
        BeginTextureMode(target);
        ClearBackground(WHITE);
        rlSetClipPlanes(.05,nearCascade?190.:480.);
        BeginMode3D(lightCamera);
        lightMatrices_[cascade] = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
        draw(depthShader_,cycle&&!nearCascade?Pass::MidShadow:Pass::Shadow);
        EndMode3D();
        EndTextureMode();
    }

    const float reach=cycle?float(settings.viewDistance*wilds::Chunk+12):240.f;
    if(settings.shadows&&shadowPixels_>0){
        const float shadowReach=cycle?std::min(reach,4608.f):reach;
        const float halfWidth=std::hypot(shadowReach+24.f,cycle?384.f:96.f);
        const float span=halfWidth*2.15f;
        const Vector3 anchor=cycle?Vector3{viewCamera.position.x,std::clamp(viewCamera.position.y,-64.f,319.f),viewCamera.position.z}:focusFar;
        const double wall=GetTime(),age=wall-landscapeShadowTime_;
        const bool moved=Vector3DistanceSqr(anchor,landscapeShadowCenter_)>std::pow(std::max(4.f,.02f*shadowReach),2.f);
        if(span!=landscapeShadowSpan_||age>1.15||moved||Vector3DotProduct(direction,landscapeShadowDirection_)<.9997f){
            const float texel=span/std::max(1,shadowLandscape_.depth.width);
            auto center=anchor;
            auto right=Vector3Normalize(Vector3CrossProduct(direction,shadowUp));
            for(auto axis:{right,Vector3CrossProduct(right,direction)}){
                float u=Vector3DotProduct(center,axis);
                center=Vector3Add(center,Vector3Scale(axis,std::round(u/texel)*texel-u));
            }
            Camera3D light{Vector3Subtract(center,Vector3Scale(direction,span)),center,shadowUp,span,CAMERA_ORTHOGRAPHIC};
            rlActiveTextureSlot(6);rlDisableTexture();rlActiveTextureSlot(0);
            BeginTextureMode(shadowLandscape_);ClearBackground(WHITE);
            rlSetClipPlanes(.1,2.05*span);BeginMode3D(light);
            lightMatrices_[2]=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
            draw(depthShader_,cycle?Pass::LandscapeShadow:Pass::Shadow);
            EndMode3D();EndTextureMode();
            landscapeShadowTime_=wall;landscapeShadowSpan_=span;landscapeShadowCenter_=anchor;landscapeShadowDirection_=direction;
        }
    }
    for(int slot:{9,10}){
        auto& fire=slot==9?fireLeft:fireRight;
        if(Vector3DistanceSqr(viewCamera.position,fire)<=reach*reach)
            lights[slot]={fire.x,fire.y,fire.z,10};
        else fire={0,-5000,0};
    }
    auto bolt=weather.BoltSource();
    lights[11]=bolt;
    for(auto shader:{sceneShader_,waterShader_}){
        SetShaderValue(shader,GetShaderLocation(shader,"localShadows"),&settings.localShadows,SHADER_UNIFORM_INT);
        SetShaderValue(shader,GetShaderLocation(shader,"boltSource"),&bolt,SHADER_UNIFORM_VEC4);
        SetShaderValueV(shader,GetShaderLocation(shader,"plasmaLights"),lights.data()+PlasmaLightSlot,SHADER_UNIFORM_VEC4,2);
    }
    auto shadowLights=lights;
    for(size_t i=0;i<shadowLights.size();++i){
        if(i==11?!settings.shadows:!settings.localShadows)shadowLights[i].w=0;
    }
    const int pointQuality=settings.localShadows?std::max(1,settings.shadows):
        (shadowLights[11].w>0?settings.shadows:0);
    DrawPointShadows(shadowLights,viewCamera.position,pointQuality,timeSeconds,casterRevision,draw);
    rlSetClipPlanes(.01,std::max(1000.,cycle?settings.viewDistance*wilds::Chunk*1.05+128.:1000.));
    const Vector2 cameraClip{float(rlGetCullDistanceNear()),float(rlGetCullDistanceFar())};
    for(auto shader:{compositeShader_,waterShader_})
        SetShaderValue(shader,GetShaderLocation(shader,"cameraClip"),&cameraClip,SHADER_UNIFORM_VEC2);
    const float noClip=-10000.f;
    SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"clipBelow"),&noClip,SHADER_UNIFORM_FLOAT);
    SetSceneUniforms(timeSeconds,settings,viewCamera.position,fireLeft,fireRight,direction,sun,daylight,cycle,submerged);
    SetShaderValueV(sceneShader_,GetShaderLocation(sceneShader_,"titleLanternDirections"),titleLanternDirections.data(),SHADER_UNIFORM_VEC3,int(titleLanternDirections.size()));
    SetShaderValueV(sceneShader_,GetShaderLocation(sceneShader_,"titleLanternColors"),titleLanternColors.data(),SHADER_UNIFORM_VEC3,int(titleLanternColors.size()));
    float postFogFar=1800.f;
    if(cycle&&!submerged){
        Vector3 clear=Vector3Multiply(Vector3Lerp({.014f,.023f,.043f},{.54f,.68f,.83f},daylight),weather.pigment);
        Vector3 storm=Vector3Multiply(Vector3Lerp({.008f,.013f,.025f},{.095f,.117f,.145f},daylight),weather.pigment);
        storm=Vector3Scale(storm,1.f-.54f*weather.storm);
        Vector3 fog=Vector3Lerp(clear,storm,weather.cloud);
        fog=Vector3Add(fog,Vector3Scale({.44f,.44f,.44f},weather.flash));
        const float clearFar=settings.viewDistance*float(wilds::Chunk);
        float nearFog=clearFar*.90f,farFog=clearFar;
        if(settings.fog){
            const float haze=weather.cloud*weather.cloud*(1.f-orbitalView.y);
            nearFog=clearFar*std::lerp(std::lerp(.55f,.78f,orbitalView.y),.035f,haze);
            farFog=clearFar*std::lerp(1.f,std::lerp(.58f,.18f,weather.storm),haze);
        }
        postFogFar=farFog;atmosphere_=fog;fogRange_={nearFog,farFog};
        for(auto shader:{sceneShader_,waterShader_}){
            SetShaderValue(shader,GetShaderLocation(shader,"fogColor"),&fog,SHADER_UNIFORM_VEC3);
            SetShaderValue(shader,GetShaderLocation(shader,"fogNear"),&nearFog,SHADER_UNIFORM_FLOAT);
            SetShaderValue(shader,GetShaderLocation(shader,"fogFar"),&farFog,SHADER_UNIFORM_FLOAT);
        }
    }
    const int horizontalFog=cycle&&!submerged;
    for(auto shader:{sceneShader_,waterShader_}){
        SetShaderValue(shader,GetShaderLocation(shader,"cameraFromPlayer"),&cameraFromPlayer,SHADER_UNIFORM_VEC2);
        SetShaderValue(shader,GetShaderLocation(shader,"terrainReveal"),&terrainReveal,SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader,GetShaderLocation(shader,"horizontalFog"),&horizontalFog,SHADER_UNIFORM_INT);
    }
    if(titleShadowMaskEnabled){
        const int shadowOnly=1,skinOff=0,surface=1;
        const int softFilter=std::max(3,settings.shadowFilter);
        SetModelShader(shadowReceiver_,sceneShader_);
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"titleShadowOnly"),&shadowOnly,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"travelerSkin"),&skinOff,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"titleAvatarLighting"),&skinOff,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,worldSurfaceLocation_,&surface,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"pcfRadius"),&softFilter,SHADER_UNIFORM_INT);
        BeginTextureMode(titleShadowTarget_);ClearBackground(BLACK);
        BeginMode3D(viewCamera);JitterProjection();
        DrawModel(shadowReceiver_,{focusNear.x,focusNear.y+footOffset_-.012f,focusNear.z},1.f,WHITE);
        EndMode3D();EndTextureMode();
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"pcfRadius"),&settings.shadowFilter,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,GetShaderLocation(sceneShader_,"titleShadowOnly"),&off,SHADER_UNIFORM_INT);
        SetShaderValue(sceneShader_,worldSurfaceLocation_,&off,SHADER_UNIFORM_INT);
    }
    BeginTextureMode(sceneTarget_);
    ClearBackground({ 16, 19, 31, 255 });
    if(!cycle&&titleBackdrop_.id){
        float sourceWidth=static_cast<float>(titleBackdrop_.width),sourceHeight=static_cast<float>(titleBackdrop_.height);
        const float imageAspect=sourceWidth/sourceHeight,viewAspect=static_cast<float>(targetWidth_)/targetHeight_;
        Rectangle source{0,0,sourceWidth,sourceHeight};
        if(imageAspect>viewAspect){source.width=sourceHeight*viewAspect;source.x=(titleBackdrop_.width-source.width)*.5f;}
        else {source.height=sourceWidth/viewAspect;source.y=(titleBackdrop_.height-source.height)*.5f;}
        BeginShaderMode(titleBackdropShader_);
        DrawTexturePro(titleBackdrop_,source,{0,0,static_cast<float>(targetWidth_),static_cast<float>(targetHeight_)},{},0,WHITE);
        EndShaderMode();
    }
    BeginMode3D(viewCamera);JitterProjection();
    Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    if(cycle||!titleBackdrop_.id){
        skyDome_.materials[0].shader=skyShader_;
        rlDisableBackfaceCulling();
        DrawModel(skyDome_,viewCamera.position,1.f,WHITE);
        rlEnableBackfaceCulling();
    }
    moving_.clear();capturingMotion_=targets.output!=0;
    draw(sceneShader_,Pass::Opaque);capturingMotion_=false;
    EndMode3D();
    EndTextureMode();

    const float waterTime=timeSeconds*kWaterPlayback;
    if(water)RenderWater(waterTime,daylight,submerged,reflectionWeights,toLight,viewCamera,draw,water,settings,lights,pools);
    int smokeLayer=0;
    if(kilnSmoke){
        if(needsVolume&&hasSceneDepth_&&!submerged){
            if(!smokeTarget_.id){
                smokeTarget_=CreateHdrTarget(targetWidth_,targetHeight_,&smokeHasDepth_);
                SetTextureFilter(smokeTarget_.texture,TEXTURE_FILTER_BILINEAR);
                SetTextureWrap(smokeTarget_.texture,TEXTURE_WRAP_CLAMP);
                if(smokeHasDepth_)SetTextureWrap(smokeTarget_.depth,TEXTURE_WRAP_CLAMP);
            }
            smokeLayer=smokeHasDepth_;
        }
        if(smokeLayer){
            BeginTextureMode(smokeTarget_);ClearBackground(BLANK);EndTextureMode();
            // Borrow the visibility of solid surfaces and water, then write puff depth only to this layer.
            rlBindFramebuffer(RL_READ_FRAMEBUFFER,sceneTarget_.id);
            rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,smokeTarget_.id);
            rlBlitFramebuffer(0,0,targetWidth_,targetHeight_,0,0,targetWidth_,targetHeight_,0x0100);
            rlDisableFramebuffer();
        }
        BeginTextureMode(smokeLayer?smokeTarget_:sceneTarget_);BeginMode3D(viewCamera);JitterProjection();
        kilnSmoke(smokeLayer!=0);EndMode3D();EndTextureMode();
    }
    if(particles&&!submerged&&(!pools||pools->HasParticles())){
        BeginTextureMode(sceneTarget_);BeginMode3D(viewCamera);JitterProjection();particles(copyHasDepth_&&hasSceneDepth_?opaqueCopy_.depth:Texture2D{});EndMode3D();EndTextureMode();
    }

    // Diffuse transport samples spatially averaged radiance, so it cannot
    // project sharp copies of skinned geometry into adjacent receivers.
    if(settings.bounce && hasSceneDepth_) {
        const Vector2 cell{1.f/radianceTarget_.texture.width,1.f/radianceTarget_.texture.height};
        SetShaderValue(radianceShader_,GetShaderLocation(radianceShader_,"cellSize"),&cell,SHADER_UNIFORM_VEC2);
        BeginTextureMode(radianceTarget_);
        BeginShaderMode(radianceShader_);
        DrawTexturePro(sceneTarget_.texture,{0,0,static_cast<float>(targetWidth_),-static_cast<float>(targetHeight_)},
                       {0,0,1.f/cell.x,1.f/cell.y},{},0,WHITE);
        EndShaderMode();
        EndTextureMode();
    }
    // Camera-visible emission enters HDR after the indirect-light gather.
    if(bloomOnly){
        BeginTextureMode(sceneTarget_);BeginMode3D(viewCamera);JitterProjection();
        rlDisableDepthMask();BeginBlendMode(BLEND_ADDITIVE);
        bloomOnly();
        EndBlendMode();rlEnableDepthMask();EndMode3D();EndTextureMode();
    }
    if(settings.bloom) DrawBloom();

    Texture2D reconstructed=sceneTarget_.texture;
    if(targets.color && hasSceneDepth_){
        if(!temporalFbo_)temporalFbo_=rlLoadFramebuffer();
        for(auto pair:{std::pair{0,targets.color},{1,targets.depth},{2,targets.motion}})
            rlFramebufferAttach(temporalFbo_,pair.second,pair.first,RL_ATTACHMENT_TEXTURE2D,0);
        RenderTexture2D mrt{};mrt.id=temporalFbo_;mrt.texture=reconstructed;
        BeginTextureMode(mrt);rlActiveDrawBuffers(3);rlDisableColorBlend();BeginShaderMode(temporal_);
        const bool reset=!hasHistory_||resize||oldCycle_!=cycle||Vector3Distance(oldEye_,viewCamera.position)>3.f||timeSeconds-previousFrameTime_>.25f;
        auto inverse=MatrixInvert(vp);
        SetShaderValueMatrix(temporal_,GetShaderLocation(temporal_,"inverseVP"),inverse);
        SetShaderValueMatrix(temporal_,GetShaderLocation(temporal_,"previousVP"),reset?vp:oldVP_);
        auto previous=reset?jitter_:oldJitter_;
        Vector2 res{float(targetWidth_),float(targetHeight_)};
        for(auto [name,val]:{std::pair{"jitter",jitter_},{"previousJitter",previous},{"resolution",res}})
            SetShaderValue(temporal_,GetShaderLocation(temporal_,name),&val,SHADER_UNIFORM_VEC2);
        SetShaderValueTexture(temporal_,GetShaderLocation(temporal_,"depthMap"),sceneTarget_.depth);
        DrawTextureRec(sceneTarget_.texture,{0,0,res.x,-res.y},{0,0},WHITE);
        EndShaderMode();rlEnableColorBlend();EndTextureMode();
        if(targets.output)actorMotion_.Draw(moving_,targets.motion,sceneTarget_.depth.id,targetWidth_,targetHeight_,vp,oldVP_,Vector2Subtract(jitter_,previous),reset);
        unsigned id=hardware_.Execute(MatrixToFloat(inverse),&directionalLight_.x,jitter_.x,jitter_.y,std::clamp(timeSeconds-previousFrameTime_,.001f,.2f),reset);
        if(id)reconstructed.id=id;
        hasHistory_=id!=0;oldVP_=vp;oldJitter_=jitter_;oldEye_=viewCamera.position;oldCycle_=cycle;previousFrameTime_=timeSeconds;
    }else hasHistory_=false;
    const Vector2 projectionScale{ static_cast<float>(targetWidth_)/targetHeight_ * std::tan(viewCamera.fovy*DEG2RAD*.5f), std::tan(viewCamera.fovy*DEG2RAD*.5f) };
    const int raySteps[]={0,22,40,64};
    const int raySamples=hasSceneDepth_ && settings.fog && orbitalView.y<1.f ? raySteps[settings.rays] : 0;
    const float atmosphereDensity=1.f-orbitalView.y;
    const bool volumeClouds=hasSceneDepth_&&!submerged&&cloudMode>=2&&weather.cloud>=.035f;
    if(raySamples||volumeClouds){
        auto uniform=[&](const char* name,const void* value,int type){SetShaderValue(shaftShader_,GetShaderLocation(shaftShader_,name),value,type);};
        const int underwater=submerged?1:0;
        uniform("immersed",&underwater,SHADER_UNIFORM_INT);
        uniform("raySamples",&raySamples,SHADER_UNIFORM_INT);
        uniform("hasBeamShadows",&settings.shadows,SHADER_UNIFORM_INT);
        uniform("cameraClip",&cameraClip,SHADER_UNIFORM_VEC2);
        uniform("projectionScale",&projectionScale,SHADER_UNIFORM_VEC2);
        uniform("moonDirection",&toLight,SHADER_UNIFORM_VEC3);
        uniform("windTime",&timeSeconds,SHADER_UNIFORM_FLOAT);
        uniform("overcast",&weather.cloud,SHADER_UNIFORM_FLOAT);
        uniform("stormDark",&stormDark,SHADER_UNIFORM_FLOAT);
        uniform("lightning",&weather.flash,SHADER_UNIFORM_FLOAT);
        uniform("lightVisibility",&lightVisibility,SHADER_UNIFORM_FLOAT);
        uniform("skyPigment",&weather.pigment,SHADER_UNIFORM_VEC3);
        uniform("daylight",&daylight,SHADER_UNIFORM_FLOAT);
        uniform("atmosphereDensity",&atmosphereDensity,SHADER_UNIFORM_FLOAT);
        SetShaderValueMatrix(shaftShader_,GetShaderLocation(shaftShader_,"inverseView"),MatrixInvert(GetCameraMatrix(viewCamera)));
        SetShaderValueMatrix(shaftShader_,GetShaderLocation(shaftShader_,"moonNearVP"),lightMatrices_[0]);
        SetShaderValueMatrix(shaftShader_,GetShaderLocation(shaftShader_,"moonVP"),lightMatrices_[1]);
        const int nearSlot=12,farSlot=13;
        uniform("moonNearShadow",&nearSlot,SHADER_UNIFORM_INT);uniform("moonShadow",&farSlot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(nearSlot);rlEnableTexture(shadowNear_.depth.id);
        rlActiveTextureSlot(farSlot);rlEnableTexture(shadowFar_.depth.id);rlActiveTextureSlot(0);
        auto drawField=[&](RenderTexture2D& target,int cloud){
            if(!target.id)target=CreateHdrTarget(std::max(1,(targetWidth_+1)/2),std::max(1,(targetHeight_+1)/2));
            BeginTextureMode(target);rlDisableColorBlend();BeginShaderMode(shaftShader_);
            uniform("cloudPass",&cloud,SHADER_UNIFORM_INT);
            DrawTexturePro(sceneTarget_.depth,{0,0,float(targetWidth_),-float(targetHeight_)},
                           {0,0,float(target.texture.width),float(target.texture.height)},{},0,WHITE);
            EndShaderMode();rlEnableColorBlend();EndTextureMode();
        };
        if(raySamples)drawField(shaftTarget_,0);
        if(volumeClouds)drawField(cloudTarget_,1);
    }
    BeginDrawing();
    if(view.x>0.f||view.y>0.f||int(view.width)!=GetScreenWidth()||int(view.height)!=GetScreenHeight())
        ClearBackground(BLACK);
    const int sceneTextureLocation = GetShaderLocation(compositeShader_, "sceneTexture");
    const int bloomStrengthLocation = GetShaderLocation(compositeShader_, "bloomStrength");
    const float exposure = (.84f + .22f * settings.exposure)*settings.BrightnessGain();
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_, "exposure"), &exposure, SHADER_UNIFORM_FLOAT);
    static constexpr float bloomGains[]{0.f,.15f,.36f,.66f};
    const float bloomStrength=bloomGains[settings.bloom];
    SetShaderValue(compositeShader_, bloomStrengthLocation, &bloomStrength, SHADER_UNIFORM_FLOAT);
    BeginShaderMode(compositeShader_);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"hasKilnSmoke"),&smokeLayer,SHADER_UNIFORM_INT);
    if(smokeLayer){
        const int colorSlot=6,depthSlot=7;
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"kilnSmoke"),&colorSlot,SHADER_UNIFORM_INT);
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"kilnSmokeDepth"),&depthSlot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(colorSlot);rlEnableTexture(smokeTarget_.texture.id);
        rlActiveTextureSlot(depthSlot);rlEnableTexture(smokeTarget_.depth.id);rlActiveTextureSlot(0);
    }
    std::array<int,64> lensTiles{};
    int hasLensDrops=0;
    const float lensAspect=float(targetWidth_)/targetHeight_;
    for(int i=0;i<int(weather.lens.size());++i){
        const auto d=weather.lens[i];if(d.w<=0)continue;
        hasLensDrops=1;
        const float radius=1.5f*d.z/lensAspect;
        int x0=std::max(0,int(std::floor((d.x-radius)*8))),x1=std::min(7,int(std::floor((d.x+radius)*8)));
        int y0=std::max(0,int(std::floor((d.y-1.4f*d.z)*8))),y1=std::min(7,int(std::floor((d.y+1.5f*weather.lensShape[i].z*d.z)*8)));
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)lensTiles[y*8+x]|=1<<i;
    }
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"hasLensDrops"),&hasLensDrops,SHADER_UNIFORM_INT);
    if(hasLensDrops){
        SetShaderValueV(compositeShader_,GetShaderLocation(compositeShader_,"lensTiles[0]"),lensTiles.data(),SHADER_UNIFORM_INT,64);
        SetShaderValueV(compositeShader_,GetShaderLocation(compositeShader_,"lensShape[0]"),weather.lensShape.data(),SHADER_UNIFORM_VEC4,int(weather.lensShape.size()));
        SetShaderValueV(compositeShader_,GetShaderLocation(compositeShader_,"lensDrops[0]"),weather.lens.data(),SHADER_UNIFORM_VEC4,int(weather.lens.size()));
    }
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"airFogFar"),&postFogFar,SHADER_UNIFORM_FLOAT);
    SetShaderValueTexture(compositeShader_, sceneTextureLocation, reconstructed);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"spawnWave"),&spawnWave_,SHADER_UNIFORM_VEC4);spawnWave_={};
    const int aoEnabled = settings.contactShading && hasSceneDepth_;
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_, "aoEnabled"), &aoEnabled, SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_, "projectionScale"), &projectionScale, SHADER_UNIFORM_VEC2);
    if(hasSceneDepth_ && settings.bounce)
        SetShaderValueTexture(compositeShader_,GetShaderLocation(compositeShader_,"diffuseRadiance"),radianceTarget_.texture);
    const int giSamples=hasSceneDepth_ ? 6*settings.bounce : 0;
    Vector3 mist{mistStrength,weather.mistBounds.x,weather.mistBounds.y};
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"mist"),&mist,SHADER_UNIFORM_VEC3);
    if(mistStrength>.001f){
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"mistOrigin"),&weather.mistOrigin,SHADER_UNIFORM_VEC2);
        SetShaderValueV(compositeShader_,GetShaderLocation(compositeShader_,"mistField"),weather.mistField.data(),SHADER_UNIFORM_VEC4,int(weather.mistField.size()));
    }
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"windTime"),&timeSeconds,SHADER_UNIFORM_FLOAT);
    const int immersed=inLava?2:int(submerged),depthReadable=hasSceneDepth_;
    const int titleBackdropPass=titlePhotoPass;
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"titleBackdrop"),&titleBackdropPass,SHADER_UNIFORM_INT);
    const int shadowMaskEnabled=titleShadowMaskEnabled?1:0,shadowMaskSlot=4;
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"titleShadowMaskEnabled"),&shadowMaskEnabled,SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"titleShadowMask"),&shadowMaskSlot,SHADER_UNIFORM_INT);
    rlActiveTextureSlot(shadowMaskSlot);
    rlEnableTexture(titleShadowTarget_.id?titleShadowTarget_.texture.id:reconstructed.id);
    rlActiveTextureSlot(0);
    if(immersed==1&&depthReadable){
        const int bedSlot=8,waveSlot=10;
        const bool hasBed=water&&copyHasDepth_;
        const unsigned bed=hasBed?opaqueCopy_.depth.id:sceneTarget_.depth.id;
        const float causticSun=sun.y>0.f&&(!water||hasBed)?daylight*(1.f-stormDark):0.f;
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"causticSun"),&causticSun,SHADER_UNIFORM_FLOAT);
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"opaqueDepth"),&bedSlot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(bedSlot);rlEnableTexture(bed);
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"waves"),&waveSlot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(waveSlot);rlEnableTexture(waveNormals_.id);rlActiveTextureSlot(0);
        SetShaderValueMatrix(compositeShader_,GetShaderLocation(compositeShader_,"inverseVP"),MatrixInvert(vp));
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"causticShadows"),&settings.shadows,SHADER_UNIFORM_INT);
    }
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"eyeDepth"),&immersion,SHADER_UNIFORM_FLOAT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"immersed"),&immersed,SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"depthReadable"),&depthReadable,SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"waterTime"),&waterTime,SHADER_UNIFORM_FLOAT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"daylight"),&daylight,SHADER_UNIFORM_FLOAT);
    const float aoRadius=.15f*(1<<settings.aoRadius);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"aoRadius"),&aoRadius,SHADER_UNIFORM_FLOAT);
    const float sharpness=settings.sharpness*.17f;
    const Matrix inverseView=MatrixInvert(GetCameraMatrix(viewCamera));
    SetShaderValueMatrix(compositeShader_,GetShaderLocation(compositeShader_,"inverseView"),inverseView);
    SetShaderValueMatrix(compositeShader_,GetShaderLocation(compositeShader_,"moonVP"),lightMatrices_[1]);
    SetShaderValueMatrix(compositeShader_,GetShaderLocation(compositeShader_,"moonNearVP"),lightMatrices_[0]);
    const int farSlot=13, nearSlot=12;
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"moonShadow"),&farSlot,SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"moonNearShadow"),&nearSlot,SHADER_UNIFORM_INT);
    Vector3 scatter{.49f,.48f,.44f};
    if(cycle){
        Vector3 daylightScatter=Vector3Lerp({.83f,.41f,.14f},{.63f,.63f,.56f},std::clamp((sun.y-.13f)/.62f,0.f,1.f));
        scatter=Vector3Lerp({.074f,.11f,.21f},daylightScatter,daylight);
        if(submerged)scatter=Vector3Multiply(scatter,{.18f,.48f,.57f});
    }
    scatter=Vector3Scale(Vector3Multiply(scatter,weather.pigment),(1-.84f*weather.cloud)*lightVisibility);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"shaftColor"),&scatter,SHADER_UNIFORM_VEC3);
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"moonDirection"),&toLight,SHADER_UNIFORM_VEC3);
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_,"giSamples"), &giSamples, SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_,"raySamples"), &raySamples, SHADER_UNIFORM_INT);
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_,"sharpness"), &sharpness, SHADER_UNIFORM_FLOAT);
    SetShaderValue(compositeShader_, GetShaderLocation(compositeShader_,"edgeFilter"), &settings.antialias, SHADER_UNIFORM_INT);
    if (hasSceneDepth_ && (titleBackdropPass || aoEnabled || raySamples || giSamples || submerged || needsVolume)) SetShaderValueTexture(compositeShader_, GetShaderLocation(compositeShader_, "sceneDepth"), sceneTarget_.depth);
    if(raySamples){
        const int slot=5;
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"shaftField"),&slot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(slot);rlEnableTexture(shaftTarget_.texture.id);rlActiveTextureSlot(0);
    }
    const int hasVolumeClouds=volumeClouds?1:0;
    SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"hasVolumeClouds"),&hasVolumeClouds,SHADER_UNIFORM_INT);
    if(volumeClouds){
        const int slot=9;
        SetShaderValue(compositeShader_,GetShaderLocation(compositeShader_,"cloudField"),&slot,SHADER_UNIFORM_INT);
        rlActiveTextureSlot(slot);rlEnableTexture(cloudTarget_.texture.id);rlActiveTextureSlot(0);
    }
    const Texture2D glow=settings.bloom?bloomLevels_.front().texture:reconstructed;
    DrawTexturePro(glow, {0,0,static_cast<float>(glow.width),-static_cast<float>(glow.height)},
                   view,
                   { 0.0f, 0.0f }, 0.0f, WHITE);
    EndShaderMode();
}

Matrix TitleScene::RenderMirror(RenderTexture2D& target,float level,const wilds::ReflectionArea& area,const Camera3D& camera,const GeometryPass& draw){
    if(!target.id){
        target=CreateHdrTarget(std::max(1,targetWidth_/2),std::max(1,targetHeight_/2));
        SetTextureFilter(target.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(target.texture,TEXTURE_WRAP_CLAMP);
    }
    Camera3D mirrored=camera;
    mirrored.position.y=2*level-camera.position.y;mirrored.target.y=2*level-camera.target.y;
    BeginTextureMode(target);ClearBackground(BLACK);BeginMode3D(mirrored);
    Matrix fullProjection=rlGetMatrixProjection();
    Matrix projection=MatrixMultiply(rlGetMatrixModelview(),fullProjection);
    int width=target.texture.width,height=target.texture.height;
    constexpr float rippleMargin=.025f;
    int x0=std::clamp(int(std::floor((area.left-rippleMargin)*width)),0,width-1);
    int y0=std::clamp(int(std::floor((area.bottom-rippleMargin)*height)),0,height-1);
    int x1=std::clamp(int(std::ceil((area.right+rippleMargin)*width)),x0+1,width);
    int y1=std::clamp(int(std::ceil((area.top+rippleMargin)*height)),y0+1,height);
    if(x0||y0||x1!=width||y1!=height){
        Matrix crop=MatrixIdentity();
        crop.m0=float(width)/(x1-x0);crop.m5=float(height)/(y1-y0);
        crop.m12=float(width-x1-x0)/(x1-x0);crop.m13=float(height-y1-y0)/(y1-y0);
        rlViewport(x0,y0,x1-x0,y1-y0);
        rlSetMatrixProjection(MatrixMultiply(fullProjection,crop));
    }
    int clouds=1;
    auto cloudLocation=GetShaderLocation(skyShader_,"mirrorClouds");
    SetShaderValue(skyShader_,cloudLocation,&clouds,SHADER_UNIFORM_INT);
    SetShaderValue(skyShader_,GetShaderLocation(skyShader_,"mirrorEye"),&mirrored.position,SHADER_UNIFORM_VEC3);
    rlDisableBackfaceCulling();DrawModel(skyDome_,mirrored.position,1,WHITE);rlEnableBackfaceCulling();
    rlDrawRenderBatchActive();clouds=0;SetShaderValue(skyShader_,cloudLocation,&clouds,SHADER_UNIFORM_INT);
    float clip=level+.001f;
    int clipLocation=GetShaderLocation(sceneShader_,"clipBelow");
    SetShaderValue(sceneShader_,clipLocation,&clip,SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_,uniformLocations_[1],&mirrored.position,SHADER_UNIFORM_VEC3);
    draw(sceneShader_,Pass::Reflection);
    rlDrawRenderBatchActive();
    EndMode3D();EndTextureMode();
    clip=-10000;SetShaderValue(sceneShader_,clipLocation,&clip,SHADER_UNIFORM_FLOAT);
    SetShaderValue(sceneShader_,uniformLocations_[1],&camera.position,SHADER_UNIFORM_VEC3);
    return projection;
}
void TitleScene::RenderWater(float time,float daylight,bool submerged,const wilds::ReflectionAreas& reflectionWeights,Vector3 light,const Camera3D& camera,const GeometryPass& draw,const WaterGeometry& water,const GraphicsSettings& settings,const LocalLights& lights,const wilds::WeatherEffects* pools){
    const int shadows=settings.shadows;
    if(!opaqueCopy_.id){
        opaqueCopy_=CreateHdrTarget(targetWidth_,targetHeight_,&copyHasDepth_);
        SetTextureFilter(opaqueCopy_.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(opaqueCopy_.texture,TEXTURE_WRAP_CLAMP);
        if(copyHasDepth_)SetTextureWrap(opaqueCopy_.depth,TEXTURE_WRAP_CLAMP);
    }
    const int depth=hasSceneDepth_&&copyHasDepth_;
    rlBindFramebuffer(RL_READ_FRAMEBUFFER,sceneTarget_.id);rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,opaqueCopy_.id);
    constexpr int colorBit=0x4000,depthBit=0x0100;
    rlBlitFramebuffer(0,0,targetWidth_,targetHeight_,0,0,targetWidth_,targetHeight_,depth?colorBit|depthBit:colorBit);
    rlDisableFramebuffer();
    std::array<float,2> levels{-10000.f,-10000.f};
    std::array<float,2> scores{};
    for(const auto& [surfaceHeight,surfaceWeight]:reflectionWeights){
        float height=surfaceHeight,weight=surfaceWeight.weight;
        if(submerged||height>=camera.position.y)continue;
        if(std::find(mirrorHeights_.begin(),mirrorHeights_.end(),height)!=mirrorHeights_.end())weight*=1.3f;
        for(size_t i=0;i<levels.size();++i){
            if(weight<=scores[i])continue;
            std::swap(scores[i],weight);
            std::swap(levels[i],height);
        }
    }
    mirrorHeights_=levels;
    std::array<Matrix,2> projections{MatrixIdentity(),MatrixIdentity()};
    for(size_t i=0;i<levels.size()&&scores[i]>0;++i)
        projections[i]=RenderMirror(waterMirrors_[i],levels[i],reflectionWeights.at(levels[i]),camera,draw);
    BeginTextureMode(sceneTarget_);BeginMode3D(camera);JitterProjection();
    auto shader=waterShader_;
    auto uniform=[&](const char* name,const void* value,int type){SetShaderValue(shader,GetShaderLocation(shader,name),value,type);};
    auto bind=[&](const char* name,int slot,Texture2D texture){
        uniform(name,&slot,SHADER_UNIFORM_INT);rlActiveTextureSlot(slot);rlEnableTexture(texture.id);
    };
    bind("opaqueScene",7,opaqueCopy_.texture);bind("opaqueDepth",8,depth?opaqueCopy_.depth:opaqueCopy_.texture);
    bind("mirrorScene",9,scores[0]>0?waterMirrors_[0].texture:opaqueCopy_.texture);
    bind("secondMirror",11,scores[1]>0?waterMirrors_[1].texture:opaqueCopy_.texture);
    bind("waves",10,waveNormals_);
    bind("shadowNear",12,shadows?shadowNear_.depth:opaqueCopy_.texture);bind("shadowFar",13,shadows?shadowFar_.depth:opaqueCopy_.texture);
    bind("landscapeShadow",6,shadows?shadowLandscape_.depth:opaqueCopy_.texture);
    SetShaderValueMatrix(shader,GetShaderLocation(shader,"landscapeVP"),lightMatrices_[2]);
    bind("pointShadowAtlas",14,pointAtlas_.depth.id?pointAtlas_.depth:opaqueCopy_.texture);
    const int pixels=pointAtlas_.texture.width/6;
    uniform("pointShadowPixels",&pixels,SHADER_UNIFORM_INT);
    uniform("pcfRadius",&settings.shadowFilter,SHADER_UNIFORM_INT);
    SetShaderValueV(shader,GetShaderLocation(shader,"flames"),lights.data(),SHADER_UNIFORM_VEC4,11);
    rlActiveTextureSlot(0);
    Vector2 size{float(targetWidth_),float(targetHeight_)};int immersed=submerged;
    uniform("time",&time,SHADER_UNIFORM_FLOAT);uniform("daylight",&daylight,SHADER_UNIFORM_FLOAT);
    uniform("mirrorLevels",levels.data(),SHADER_UNIFORM_VEC2);uniform("resolution",&size,SHADER_UNIFORM_VEC2);
    uniform("eye",&camera.position,SHADER_UNIFORM_VEC3);uniform("toLight",&light,SHADER_UNIFORM_VEC3);
    uniform("submerged",&immersed,SHADER_UNIFORM_INT);uniform("shadowsEnabled",&shadows,SHADER_UNIFORM_INT);
    uniform("hasDepth",&depth,SHADER_UNIFORM_INT);
    for(auto [name,matrix]:{std::pair{"mirrorVP",projections[0]},{"secondMirrorVP",projections[1]},{"viewVP",MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection())},{"inverseVP",MatrixInvert(MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection()))},{"lightNear",lightMatrices_[0]},{"lightFar",lightMatrices_[1]}})
        SetShaderValueMatrix(shader,GetShaderLocation(shader,name),matrix);
    float clock=time/kWaterPlayback;
    uniform("cloudClock",&clock,SHADER_UNIFORM_FLOAT);
    float waterClarity=settings.waterSharpness*.01f;
    uniform("waterSharpness",&waterClarity,SHADER_UNIFORM_FLOAT);
    uniform("waterReflection",&settings.waterReflection,SHADER_UNIFORM_INT);
    float clarity=settings.puddleSharpness*.01f;
    uniform("puddleSharpness",&clarity,SHADER_UNIFORM_FLOAT);
    uniform("puddleReflection",&settings.puddleReflection,SHADER_UNIFORM_INT);
    water(shader);
    if(settings.puddleRadius&&pools&&!submerged)pools->DrawPuddles(shader);
    EndMode3D();EndTextureMode();
    // The composite also samples the two cascades when surface shadows are disabled.
    rlActiveTextureSlot(12);rlEnableTexture(shadowNear_.depth.id);rlActiveTextureSlot(13);rlEnableTexture(shadowFar_.depth.id);rlActiveTextureSlot(0);
}

void TitleScene::EndFrame() {
    if (initialized_) EndDrawing();
}

void TitleScene::ReleasePlayer(){
    wardrobe_.Release();
    if(portrait_.id) UnloadRenderTexture(portrait_);
    if (animations_) UnloadModelAnimations(animations_, animationCount_);
    if (hasImportedPlayer_) {
        std::set<unsigned> freed;
        for (int i = 0; i < importedPlayer_.materialCount; ++i) {
            for (int j = 0; j < kMaterialMapCount; ++j) {
                const Texture2D tex = importedPlayer_.materials[i].maps[j].texture;
                if (tex.id && tex.id != rlGetTextureIdDefault() && freed.insert(tex.id).second) UnloadTexture(tex);
            }
        }
        for(auto buffer:headMaskBuffers_)rlUnloadVertexBuffer(buffer);
        headMaskBuffers_.clear();
        UnloadModel(importedPlayer_);
        importedPlayer_ = {};
    }
    wardrobe_={};
    rig_={};
    travelerAnimator_={};
    headBranch_.clear();
    pose_.clear();
    clipIndices_.clear();
    clipNames_.clear();
    moving_.clear();
    portrait_={};
    animations_=nullptr;
    animationCount_=0;
    headBone_=rightHandBone_=leftHandBone_=hipBone_=-1;
    clip_=0;
    appliedFilter_=-1;
    hasImportedPlayer_=canDress_=false;
}

void TitleScene::Shutdown() {
    if(cloudVolume_){gfx::RemoveVolume(cloudVolume_);cloudVolume_=0;}
    if (!initialized_) return;
    if(temporalFbo_)rlUnloadFramebuffer(temporalFbo_);
    actorMotion_.Release();hardware_.Shutdown();UnloadShader(temporal_);
    for(auto& batch:world_) ReleaseGeneratedModel(batch.model);
    if(opaqueCopy_.id)UnloadRenderTexture(opaqueCopy_);for(auto& target:waterMirrors_)if(target.id)UnloadRenderTexture(target);
    if(smokeTarget_.id)UnloadRenderTexture(smokeTarget_);
    UnloadShader(waterShader_);UnloadTexture(waveNormals_);
    ReleasePlayer();
    ReleaseGeneratedModel(cube_);
    ReleaseGeneratedModel(shadowReceiver_);
    ReleaseGeneratedModel(sphere_);
    UnloadTexture(skyDome_.materials[0].maps[MATERIAL_MAP_ALBEDO].texture);
    UnloadTexture(skyDome_.materials[0].maps[MATERIAL_MAP_METALNESS].texture);
    UnloadTexture(skyDome_.materials[0].maps[MATERIAL_MAP_ROUGHNESS].texture);
    UnloadTexture(skyDome_.materials[0].maps[MATERIAL_MAP_OCCLUSION].texture);
    UnloadTexture(skyDome_.materials[0].maps[MATERIAL_MAP_NORMAL].texture);
    ReleaseGeneratedModel(skyDome_);
    for(auto tile:worldTiles_) if(tile.id) UnloadTexture(tile);
    if (sceneTarget_.id > 0) UnloadRenderTexture(sceneTarget_);
    if (titleShadowTarget_.id) UnloadRenderTexture(titleShadowTarget_);
    for(auto& level:bloomLevels_) if(level.id) UnloadRenderTexture(level);
    if(radianceTarget_.id) UnloadRenderTexture(radianceTarget_);
    DestroyDepthTarget(shadowNear_);
    DestroyDepthTarget(shadowFar_);
    DestroyDepthTarget(shadowLandscape_);
    DestroyDepthTarget(pointAtlas_);
    UnloadShader(sceneShader_);
    UnloadShader(titleBackdropShader_);
    UnloadShader(depthShader_);
    UnloadShader(skyShader_);
    UnloadShader(flameShader_);
    if(shaftTarget_.id)UnloadRenderTexture(shaftTarget_);
    if(cloudTarget_.id)UnloadRenderTexture(cloudTarget_);
    UnloadShader(shaftShader_);
    UnloadShader(bloomShader_);
    UnloadShader(radianceShader_);
    UnloadShader(compositeShader_);
    initialized_ = false;
}
