#include "world/Weather.h"
#include "world/Ecology.h"
#include "render/RealmView.h"
#include "render/CutoutTexture.h"
#include "render/TitleScene.h"
#include "world/PlayerMotion.h"
#include "world/VoxelLighting.h"
#include "raymath.h"
#include "render/Genesis.h"
#include "rlgl.h"
#include "glad.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <condition_variable>
#include <deque>
#include <thread>
#include <unordered_set>

namespace wilds {
namespace {
constexpr Cell outward[]={{0,1,0},{0,-1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
constexpr int corners[][4]={{3,7,6,2},{0,1,5,4},{0,3,2,1},{5,6,7,4},{4,7,3,0},{1,2,6,5}};
constexpr Vector3 cube[]={{0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
struct MineralFrame {Matrix rotation;std::array<int,6> originalFace;};
Vector3 mineralOffset(int64_t seed,Cell p,int face){
    auto h=Hash(p.x,p.z,uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^uint32_t(p.y)*0x85ebca6bu^uint32_t(face+1)*0xc2b2ae35u);
    auto offset=[&](int shift){return (int((h>>shift)&255)-127.5f)*(.175f/127.5f);};
    return {outward[face].x?0:offset(0),outward[face].y?0:offset(8),outward[face].z?0:offset(16)};
}
int mineralFace(Vector3 centered){
    return std::abs(centered.y)>=std::max(std::abs(centered.x),std::abs(centered.z))?(centered.y>0?0:1):
           std::abs(centered.x)>std::abs(centered.z)?(centered.x>0?5:4):(centered.z>0?3:2);
}
const MineralFrame& mineralFrame(int64_t seed,Cell p){
    static const std::array<MineralFrame,24> frames=[]{
        std::array<MineralFrame,24> result{};
        const Matrix tilt[]={MatrixIdentity(),MatrixRotateX(PI),MatrixRotateX(-PI/2),
            MatrixRotateX(PI/2),MatrixRotateZ(PI/2),MatrixRotateZ(-PI/2)};
        for(int i=0;i<24;++i){
            auto& frame=result[i];
            frame.rotation=MatrixMultiply(MatrixRotateY((i%4)*PI/2),tilt[i/4]);
            for(int f=0;f<6;++f){
                auto d=outward[f];auto n=Vector3Transform({float(d.x),float(d.y),float(d.z)},frame.rotation);
                int side=n.y>.5f?0:n.y<-.5f?1:n.z<-.5f?2:n.z>.5f?3:n.x<0?4:5;
                frame.originalFace[side]=f;
            }
        }
        return result;
    }();
    uint32_t salt=uint32_t(seed)^uint32_t(uint64_t(seed)>>32)^uint32_t(p.y)*0x9e3779b9u;
    return frames[Hash(p.x,p.z,salt)%frames.size()];
}
int barkTile(Block b){return ForestBlock(b)?54+3*int(SpeciesOf(b)):6;}
int ringTile(Block b){return ForestBlock(b)?barkTile(b)+1:12;}
int leafTile(Block b){return ForestBlock(b)?barkTile(b)+2:b==Block::Pine?8:7;}
constexpr std::array<Block,5> canopySpecies{Block::Leaves,Block::Pine,ForestPiece(TreeSpecies::Fir,1),ForestPiece(TreeSpecies::Elder,1),ForestPiece(TreeSpecies::Cherry,1)};
int canopySpeciesIndex(Block b){return ForestBlock(b)?2+int(SpeciesOf(b)):int(b==Block::Pine);}
constexpr float canopyDetailMin=15.f,canopyDetailMax=21.f;
float canopyRadius(uint32_t variation){return canopyDetailMin+(canopyDetailMax-canopyDetailMin)*((variation>>8)&255)/255.f;}
float canopyAngle(Cell p){
    return (Hash(p.x,p.z,uint32_t(p.y))&15)*(PI/8.f);
}
Matrix canopyRotation(Cell p){
    return MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixRotateY(canopyAngle(p)));
}
float torchAngle(Block type){
    if(type==TorchEast)return PI*.5f;
    if(type==TorchWest)return -PI*.5f;
    return type==TorchNorth?PI:0;
}
Vector3 torchWick(const VoxelWorld& world,Cell p){
    auto type=world.Get(p.x,p.y,p.z);
    if(type==TorchTop)return {p.x+.5f,p.y+.79f,p.z+.5f};
    constexpr float tilt=22*DEG2RAD;
    const float offset=-.35f+.79f*std::sin(tilt);
    const float angle=torchAngle(type);
    return {p.x+.5f+offset*std::sin(angle),p.y+.13f+.79f*std::cos(tilt),p.z+.5f+offset*std::cos(angle)};
}
struct FirstPersonPose{Matrix arm,item;};
FirstPersonPose firstPersonPose(Block type,float aspect,float time,Vector4 motion){
    if(HasItemTag(type,ItemTag::LightSource)){
        const float x=aspect*.257f,y=-.19f,z=-.98f;
        Matrix turn=MatrixMultiply(MatrixRotateX(108*DEG2RAD),MatrixRotateY(27*DEG2RAD));
        Matrix item=MatrixMultiply(MatrixTranslate(-.5f,-.27f,-.5f),MatrixScale(.54f,.54f,.54f));
        item=MatrixMultiply(item,MatrixRotateXYZ({.10f,-.18f,-.08f}));
        return {MatrixMultiply(turn,MatrixTranslate(x,y,z)),MatrixMultiply(item,MatrixTranslate(x-.10f,y+.085f,z-.17f))};
    }
    float gait=std::min(motion.y/4.32f,1.f);
    float swing=std::sin(PI*std::clamp(motion.z/.30f,0.f,1.f));
    float equip=std::sin(PI*std::clamp(motion.w/.24f,0.f,1.f));
    float x=aspect*.282f+.013f*gait*std::sin(motion.x)-.13f*swing;
    float y=-.275f+.010f*gait*std::cos(2*motion.x)+.004f*std::sin(time*1.8f)-.09f*equip+.032f*swing;
    float z=-.91f-.14f*swing;
    Matrix turn=MatrixMultiply(MatrixRotateX((121+13*swing)*DEG2RAD),MatrixRotateY(32*DEG2RAD));
    bool tool=ToolFor(type)||IsWoodBucket(type);
    float size=tool?.46f:.285f;
    Matrix item=MatrixMultiply(MatrixTranslate(-.5f,tool?-.24f:-.5f,-.5f),MatrixScale(size,size,size));
    item=MatrixMultiply(item,MatrixRotateY((-28+11*swing)*DEG2RAD));
    item=MatrixMultiply(item,MatrixRotateX((13-10*swing)*DEG2RAD));
    return {MatrixMultiply(turn,MatrixTranslate(x,y,z)),MatrixMultiply(item,MatrixTranslate(x-.092f,y+.10f,z-.18f))};
}
float flameSize(Matrix pose){
    return .38f*Vector3Length({pose.m4,pose.m5,pose.m6});
}
Matrix gripShape(Block type){
    if(IsTorch(type))return MatrixMultiply(MatrixTranslate(-.5f,-.24f,-.5f),MatrixScale(.83f,.83f,.83f));
    return MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),MatrixScale(.25f,.25f,.25f));
}
template<typename T> void* copy(const std::vector<T>& src){if(src.empty())return nullptr;auto bytes=src.size()*sizeof(T);void* p=MemAlloc(static_cast<unsigned>(bytes));std::memcpy(p,src.data(),bytes);return p;}
struct Batch {
    std::vector<Vector3> positions,normals;std::vector<Vector2> tex;std::vector<Color> color;std::vector<Vector4> tangent;
    std::vector<unsigned short> indices;
    void Authored(const BlockModel& model,Vector3 pivot,Color light=WHITE,bool cave=false,const Matrix* rotation=nullptr){
        for(const auto& tri:model)for(const auto& v:tri.vertices){
            auto position=v.position,normal=v.normal;
            if(rotation){
                position.y-=.5f;position=Vector3Transform(position,*rotation);position.y+=.5f;
                normal=Vector3Transform(normal,*rotation);
            }
            positions.push_back(Vector3Add(pivot,position));
            normals.push_back(normal);color.push_back(light);tangent.push_back({cave?1.f:0.f,0,0,1});
            int tile=tri.material;
            tex.push_back({(tile%4*128+.5f+127*std::clamp(v.uv.x,0.f,1.f))/512,
                           (tile/4*128+.5f+127*std::clamp(v.uv.y,0.f,1.f))/4096});
        }
    }
    void CompactQuads(){
        if(positions.size()>65535||positions.size()%6)return;
        indices.reserve(positions.size());
        size_t next=0;
        for(size_t face=0;face<positions.size();face+=6){
            size_t first=next;
            for(size_t v=face;v<face+6;++v){
                size_t match=first;
                while(match<next&&(std::memcmp(&positions[v],&positions[match],sizeof(Vector3))||
                      std::memcmp(&tex[v],&tex[match],sizeof(Vector2))||
                      std::memcmp(&color[v],&color[match],sizeof(Color))||
                      std::memcmp(&normals[v],&normals[match],sizeof(Vector3))||
                      std::memcmp(&tangent[v],&tangent[match],sizeof(Vector4))))++match;
                if(match==next){
                    positions[next]=positions[v];tex[next]=tex[v];color[next]=color[v];
                    normals[next]=normals[v];tangent[next]=tangent[v];++next;
                }
                indices.push_back(static_cast<unsigned short>(match));
            }
        }
        positions.resize(next);tex.resize(next);color.resize(next);normals.resize(next);tangent.resize(next);
    }
    void QuadColored(const std::array<Vector3,4>& p,int tile,const std::array<Color,4>& tints,bool reverse=false,std::array<float,4> ao={1,1,1,1}, Rectangle region={0,0,1,1},bool cave=false){
        const int normalIndex[]={0,1,2,0,2,3},flippedIndex[]={0,1,3,1,2,3};
        const int* idx=ao[0]+ao[2]>ao[1]+ao[3]?flippedIndex:normalIndex;
        float du=.5f/512,dv=.5f/4096,u=(tile%4)*.25f,v=(tile/4)*.03125f;
        float left=u+du+(.25f-2*du)*region.x,right=left+(.25f-2*du)*region.width;
        float top=v+dv+(.03125f-2*dv)*region.y,bottom=top+(.03125f-2*dv)*region.height;
        const Vector2 uv[]={{left,bottom},{left,top},{right,top},{right,bottom}};
        Vector3 n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
        if(reverse)n=Vector3Negate(n);
        for(int i=0;i<6;++i){int k=i%3;if(reverse&&k)k=3-k;int j=idx[(i/3)*3+k];
            positions.push_back(p[j]);normals.push_back(n);tex.push_back(uv[j]);color.push_back(tints[j]);tangent.push_back({cave?1.f:0.f,0,0,ao[j]});}
    }
    void Quad(const std::array<Vector3,4>& p,int tile,Color tint,bool reverse=false,std::array<float,4> ao={1,1,1,1}){
        QuadColored(p,tile,{tint,tint,tint,tint},reverse,ao);
    }
    void Face(Cell p,int face,int tile,Color tint,float top=1.f,float bottom=0.f,std::array<float,4> ao={1,1,1,1}){
        std::array<Vector3,4> points;for(int i=0;i<4;++i){auto v=cube[corners[face][i]];points[i]={p.x+v.x,p.y+(v.y?top:bottom),p.z+v.z};}
        Quad(points,tile,tint,false,ao);
    }
    void Plant(const BlockModel& source,Vector3 pivot,int tile,Color tint,float scale=1,float angle=0){
        const float cs=std::cos(angle),sn=std::sin(angle);
        auto turn=[&](Vector3 v){return Vector3{cs*v.x+sn*v.z,v.y,-sn*v.x+cs*v.z};};
        for(const auto& tri:source)for(const auto& v:tri.vertices){
            positions.push_back(Vector3Add(pivot,Vector3Scale(turn(v.position),scale)));
            normals.push_back(turn(v.normal));
            tex.push_back({(tile%4*128+.5f+127*std::clamp(v.uv.x,0.f,1.f))/512,
                           (tile/4*128+.5f+127*std::clamp(v.uv.y,0.f,1.f))/4096});
            if(tile==7||tile==8||tile==56||tile==59||tile==62||(tile>=9&&tile<=11)||tile==23||tile==24||(tile>=26&&tile<=36))tint.a=static_cast<unsigned char>(255*std::clamp(v.position.y,0.f,1.f));
            color.push_back(tint);tangent.push_back({0,0,0,1});
        }
    }
    void Timber(const BlockModel& mesh,Cell p,bool cap=true,bool base=true,Block log=Block::Wood){
        for(const auto& tri:mesh){
            float ny=tri.vertices[0].normal.y;
            if((ny>.9f&&!cap)||(ny<-.9f&&!base))continue;
            int tile=std::abs(ny)>.9f?ringTile(log):barkTile(log);
            for(auto v:tri.vertices){
                positions.push_back({p.x+.5f+v.position.x,p.y+v.position.y,p.z+.5f+v.position.z});
                normals.push_back(v.normal);color.push_back(WHITE);tangent.push_back({0,0,0,1});
                tex.push_back({(tile%4*128+.5f+127*v.uv.x)/512,(tile/4*128+.5f+127*v.uv.y)/4096});
            }
        }
    }
    Mesh Upload(){Mesh m{};if(positions.empty())return m;m.vertexCount=int(positions.size());m.triangleCount=m.vertexCount/3;
        m.vertices=static_cast<float*>(copy(positions));m.normals=static_cast<float*>(copy(normals));m.texcoords=static_cast<float*>(copy(tex));
        m.colors=static_cast<unsigned char*>(copy(color));m.tangents=static_cast<float*>(copy(tangent));UploadMesh(&m,false);return m;}
    std::vector<TerrainRange> SurfaceRanges()const{
        std::vector<TerrainRange> ranges;
        if(positions.size()<192)return ranges;
        for(int i=0;i<int(positions.size());i+=3){
            auto p=positions[i];
            bool separate=ranges.empty()||ranges.back().count>=384;
            if(!separate&&ranges.back().count>=36){
                const auto& b=ranges.back().bounds;
                separate=p.x<b.min.x-5||p.x>b.max.x+5||p.z<b.min.z-5||p.z>b.max.z+5||p.y<b.min.y-10||p.y>b.max.y+10;
            }
            if(separate)ranges.push_back({{p,p},i,0});
            auto& range=ranges.back();
            for(int j=0;j<3;++j){
                range.bounds.min=Vector3Min(range.bounds.min,positions[i+j]);
                range.bounds.max=Vector3Max(range.bounds.max,positions[i+j]);
            }
            range.count+=3;
        }
        return ranges;
    }
};
struct MiningAssets {
    std::map<Block,BlockModel> items;
    std::array<std::array<BlockModel,6>,MineralCount> faces;
    MiningAssets(){
        BlockLibrary library("assets/models/blocks","mining.txt");
        std::map<std::string,int> tiles={{"cliff",2},{"slate",3},{"bark",6},{"river_water",16},{"golden_planks",53}};
        for(int i=0;i<MineralCount;++i)tiles.emplace(std::string("mineral_")+Minerals[i].slug,70+i);
        auto load=[&](std::string id){
            auto model=library.Get(id);
            for(auto& tri:model)tri.material=tiles.at(library.Materials()[tri.material].albedo.stem().string());
            std::stable_partition(model.begin(),model.end(),[](const auto& tri){return !GlassMineral(tri.material-70);});
            return model;
        };
        for(int i=0;i<MineralCount;++i){
            std::string prefix=std::string("mineral_")+Minerals[i].slug;
            const auto& model=items[MineralBlock(i)]=load(prefix+"_deposit");
            items[RawMineral(i)]=load(prefix+"_raw");items[MineralChip(i)]=load(prefix+"_chip");
            for(const auto& tri:model)if(tri.material==70+i){
                Vector3 center{0,-.5f,0};
                for(const auto& v:tri.vertices)center=Vector3Add(center,Vector3Scale(v.position,1.f/3.f));
                faces[i][mineralFace(center)].push_back(tri);
            }
        }
        for(const auto& tool:Tools)items[tool.id]=load(tool.model);
        items[WoodBucket]=load("wood_bucket");
        auto water=load("bucket_water");
        for(int units=1;units<=Full;++units){
            auto& bucket=items[WaterBucket(units)]=items[WoodBucket];
            for(auto tri:water){
                float level=float(units)/Full;
                for(auto& v:tri.vertices){
                    v.position.x*=.77f+.23f*level;v.position.z*=.77f+.23f*level;
                    v.position.y+=.15f+.395f*level;
                }
                bucket.push_back(tri);
            }
        }
    }
};
const MiningAssets& miningAssets(){static const MiningAssets assets;return assets;}
Color biomeTint(Habitat habitat,bool canopy,Color base=WHITE){
    auto rgb=VegetationTint(habitat,canopy);
    return {static_cast<unsigned char>(base.r*rgb[0]/255),static_cast<unsigned char>(base.g*rgb[1]/255),static_cast<unsigned char>(base.b*rgb[2]/255),base.a};
}
void instanceTint(Matrix& pose,Habitat habitat,bool canopy){
    auto rgb=VegetationTint(habitat,canopy);
    pose.m3=rgb[0]/255.f;pose.m7=rgb[1]/255.f;pose.m11=rgb[2]/255.f;
}
float cactusAngle(Block b){return IsCactusArm(b)?(int(b)-int(CactusArm))*PI*.5f:0.f;}
int plantTile(Block b){return PlantModels[PlantIndex(b)].tile;}
Matrix plantShape(Block type,uint32_t hash){
    const float width=.67f+((hash>>16)%20)*.013f;
    const float height=PlantModels[PlantIndex(type)].authoredHeight>0.f?1.f:width;
    return MatrixMultiply(MatrixScale(width,height,width),MatrixRotateY((hash%71)*.087f));
}
struct CaveLightField {
    std::unordered_map<int64_t,voxel_light::Packed> levels;
    std::unordered_map<int64_t,voxel_light::Packed> glow;
    std::array<std::pair<short,short>,(Chunk+2)*(Chunk+2)> glowHeights{};
    int ox=0,oz=0;
    std::vector<Vector3> torches;
    std::unordered_map<int64_t,uint16_t> ores;
};
CaveLightField caveLightField(const VoxelWorld& w,int chunk){
    const auto origin=w.ChunkOrigin(chunk);
    constexpr int reach=VoxelWorld::LightHalo;
    const int x0=origin.x-reach,x1=origin.x+Chunk+reach;
    const int z0=origin.z-reach,z1=origin.z+Chunk+reach;
    CaveLightField field;std::deque<Cell> wave,glowWave;
    field.ox=origin.x;field.oz=origin.z;
    field.glowHeights.fill({Ceiling+1,Bottom-1});
    auto passable=[&](Cell p){return !BlocksLight(w.Get(p.x,p.y,p.z));};
    auto seed=[&](Cell p,voxel_light::Packed value){
        auto key=VoxelWorld::Key(p.x,p.y,p.z);auto it=field.levels.find(key);
        if(it==field.levels.end()){field.levels.emplace(key,value);wave.push_back(p);return;}
        auto merged=voxel_light::maximum(it->second,value);
        if(merged!=it->second){it->second=merged;wave.push_back(p);}
    };
    constexpr auto skylight=voxel_light::pack(0,0,0,15);
    constexpr auto warmBlockLight=voxel_light::pack(8,0,0,0);
    auto inside=[&](Cell q){return q.x>=x0&&q.x<x1&&q.z>=z0&&q.z<z1&&q.y>w.FloorY()&&q.y<=w.TopY();};
    auto seedLavaSurface=[&](Cell p,int units){
        if(!units)return;
        const int intensity=VoxelWorld::LavaLightLevel(units);
        auto light=voxel_light::pack(intensity,0,0,0);
        field.glow[VoxelWorld::Key(p.x,p.y,p.z)]=light;
        for(auto d:outward){
            Cell q{p.x+d.x,p.y+d.y,p.z+d.z};if(!inside(q))continue;
            auto medium=w.Get(q.x,q.y,q.z);
            if(BlocksLight(medium)||medium==TerrainLava)continue;
            auto& previous=field.glow[VoxelWorld::Key(q.x,q.y,q.z)];
            auto merged=voxel_light::maximum(previous,light);
            if(previous!=merged){previous=merged;glowWave.push_back(q);}
        }
    };
    auto glowOre=[&](Cell p){
        if(p.x<origin.x-2||p.x>=origin.x+Chunk+2||p.z<origin.z-2||p.z>=origin.z+Chunk+2||!inside(p))return;
        if(auto color=MineralRadiance(w.Get(p.x,p.y,p.z)))
            field.ores.emplace(VoxelWorld::Key(p.x,p.y,p.z),color);
    };
    constexpr int span=Chunk+2*reach;
    std::array<int,span*span> skyTop{};
    auto index=[&](int x,int z){return (z-z0)*span+x-x0;};
    for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x)
        skyTop[index(x,z)]=w.At(x,z).height;
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        for(auto p:w.NativeLavaFaces({origin.x/Chunk+dx,origin.z/Chunk+dz})){
            if(!inside(p))continue;
            seedLavaSurface(p,w.Lava(p));
        }
        for(auto p:w.NativeGlowOres({origin.x/Chunk+dx,origin.z/Chunk+dz}))glowOre(p);
        for(auto key:w.Extras({origin.x/Chunk+dx,origin.z/Chunk+dz})){
            Cell p=VoxelWorld::Decode(key);
            if(p.x<x0||p.x>=x1||p.z<z0||p.z>=z1)continue;
            Block kind=w.Get(p.x,p.y,p.z);
            if(IsTorch(kind)){
                field.torches.push_back(Vector3Add(torchWick(w,p),{0,.10f,0}));
                seed(p,warmBlockLight);
            }else if(kind==TerrainLava){seedLavaSurface(p,w.Lava(p));
            }else if(BlocksLight(kind)){
                if(MineralRadiance(kind))glowOre(p);
                int& top=skyTop[index(p.x,p.z)];
                top=std::max(top,p.y);
            }
            if(!BlocksLight(kind))for(auto d:outward)glowOre({p.x+d.x,p.y+d.y,p.z+d.z});
        }
    }
    for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x){
        int& top=skyTop[index(x,z)];
        while(top>Bottom&&passable({x,top,z}))--top;
        if(!w.Modern()){
            const auto& spans=w.CavesAt(x,z);
            for(auto span:spans){
                glowOre({x,span.bottom-1,z});glowOre({x,span.top+1,z});
                for(int f=2;f<6;++f){
                    int nx=x+outward[f].x,nz=z+outward[f].z;
                    int y=span.bottom;
                    for(auto gap:w.CavesAt(nx,nz)){
                        if(gap.top<y)continue;
                        if(gap.bottom>span.top)break;
                        for(;y<gap.bottom;++y)glowOre({nx,y,nz});
                        y=gap.top+1;
                    }
                    for(;y<=span.top;++y)glowOre({nx,y,nz});
                }
            }
            glowOre({x,top,z});
        }
    }
    for(int z=z0;z<z1;++z)for(int x=x0;x<x1;++x){
        const int i=index(x,z);
        int lowest=skyTop[i];
        if(x>x0)lowest=std::min(lowest,skyTop[i-1]+1);
        if(x+1<x1)lowest=std::min(lowest,skyTop[i+1]+1);
        if(z>z0)lowest=std::min(lowest,skyTop[i-span]+1);
        if(z+1<z1)lowest=std::min(lowest,skyTop[i+span]+1);
        const int surface=w.At(x,z).height;
        for(int y=lowest;y<=surface;++y){
            if(!passable({x,y,z}))continue;
            seed({x,y,z},y>skyTop[i]?skylight:voxel_light::decrement(skylight));
        }
    }
    constexpr Cell directions[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    voxel_light::propagate(field.levels,wave,
        [](Cell p){return VoxelWorld::Key(p.x,p.y,p.z);},
        [&](Cell p){return p.x>=x0&&p.x<x1&&p.z>=z0&&p.z<z1&&VoxelWorld::Inside(p.x,p.y,p.z)&&passable(p);},
        [&](Cell p,int i){auto d=directions[i];return Cell{p.x+d.x,p.y+d.y,p.z+d.z};});
    voxel_light::propagate(field.glow,glowWave,
        [](Cell p){return VoxelWorld::Key(p.x,p.y,p.z);},
        [&](Cell p){if(!inside(p))return false;auto b=w.Get(p.x,p.y,p.z);return !BlocksLight(b)&&b!=TerrainLava;},
        [&](Cell p,int i){auto d=directions[i];return Cell{p.x+d.x,p.y+d.y,p.z+d.z};});
    for(auto [key,value]:field.glow){
        auto cell=VoxelWorld::Decode(key);int x=cell.x-origin.x+1,z=cell.z-origin.z+1;
        if(x<0||x>=Chunk+2||z<0||z>=Chunk+2)continue;
        auto& range=field.glowHeights[z*(Chunk+2)+x];
        range.first=std::min(range.first,short(cell.y));range.second=std::max(range.second,short(cell.y));
    }
    return field;
}
void bakeRadiance(Batch& batch,const CaveLightField& field,Vector3 offset={}){
    if(field.glow.empty())return;
    static const auto energy=[]{
        std::array<float,16> result{};
        for(int i=1;i<16;++i)result[i]=std::exp2((i-15)*.48f)-std::exp2(-15*.48f);
        return result;
    }();
    for(size_t i=0;i<batch.positions.size();++i){
        if(batch.tangent[i].w<0)continue;
        auto pos=Vector3Add(Vector3Add(batch.positions[i],offset),Vector3Scale(batch.normals[i],.49f));
        float fx=pos.x-.5f,fy=pos.y-.5f,fz=pos.z-.5f;
        int x=int(std::floor(fx)),y=int(std::floor(fy)),z=int(std::floor(fz));
        fx-=x;fy-=y;fz-=z;
        Vector3 light{};float total=0;
        for(int dz=0;dz<2;++dz)for(int dx=0;dx<2;++dx){
            int u=x+dx-field.ox+1,v=z+dz-field.oz+1;
            if(u<0||u>=Chunk+2||v<0||v>=Chunk+2)continue;
            auto range=field.glowHeights[v*(Chunk+2)+u];
            if(y+1<range.first||y>range.second)continue;
            float horizontal=(dx?fx:1-fx)*(dz?fz:1-fz);
            for(int dy=0;dy<2;++dy){
                auto it=field.glow.find(VoxelWorld::Key(x+dx,y+dy,z+dz));
                if(it==field.glow.end())continue;
                float weight=horizontal*(dy?fy:1-fy);
                const float flux=weight*energy[voxel_light::lane(it->second,0)];
                light.x+=flux;light.y+=flux*.285f;light.z+=flux*.052f;
                total+=weight;
            }
        }
        if(total>0){
            auto& t=batch.tangent[i];
            t.x=t.x>.99f?1+light.x:-light.x;t.y=light.y;t.z=light.z;
        }
    }
}
Color caveLightColor(const CaveLightField& field,Vector3 position){
    if(field.levels.empty())return {0,0,0,5};
    const float px=position.x-.5f,py=position.y-.5f,pz=position.z-.5f;
    const int x0=int(std::floor(px)),y0=int(std::floor(py)),z0=int(std::floor(pz));
    const float tx=px-x0,ty=py-y0,tz=pz-z0;
    std::array<float,4> lanes{};
    for(int z=0;z<2;++z)for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        const float weight=(x?tx:1-tx)*(y?ty:1-ty)*(z?tz:1-tz);
        if(weight==0||!VoxelWorld::Inside(x0+x,y0+y,z0+z))continue;
        auto it=field.levels.find(VoxelWorld::Key(x0+x,y0+y,z0+z));if(it==field.levels.end())continue;
        for(int lane=0;lane<4;++lane)lanes[lane]+=voxel_light::normalized(it->second,lane)*weight;
    }
    const float skylight=lanes[3];
    const float transmission=.02f+.98f*std::pow(skylight,1.65f);
    const auto channel=[](float value){return static_cast<unsigned char>(std::round(std::clamp(value,0.f,1.f)*255.f));};
    auto alpha=channel(transmission);
    if(alpha==255)alpha=254;
    return {channel(lanes[0]),channel(lanes[1]),channel(lanes[2]),alpha};
}
float directLight(const VoxelWorld& w,const CaveLightField& field,Vector3 vertex,Vector3 n){
    const Vector3 start=Vector3Add(vertex,Vector3Scale(n,.018f));
    float total=0;
    for(Vector3 torch:field.torches){
        const Vector3 delta=Vector3Subtract(torch,start);
        const float d2=Vector3LengthSqr(delta), facing=Vector3DotProduct(delta,n);
        if(d2>=64||facing<=0)continue;
        const float distance=std::sqrt(d2);
        const int steps=int(std::ceil(distance*4));
        bool visible=true;
        for(int i=1;i<steps;++i){
            const auto q=Vector3Add(start,Vector3Scale(delta,float(i)/steps));
            if(BlocksLight(w.Get(int(std::floor(q.x)),int(std::floor(q.y)),int(std::floor(q.z))))){
                visible=false;
                break;
            }
        }
        if(visible){
            const float edge=std::clamp((8-distance)/2,0.f,1.f);
            total+=edge*edge*(3-2*edge)*facing/(distance*(.35f+.62f*d2));
        }
    }
    return total;
}
std::array<float,4> faceAmbientOcclusion(const VoxelWorld& w,Cell p,int face){
    Cell a{},b{};
    if(face<2){a={1,0,0};b={0,0,1};}
    else if(face<4){a={1,0,0};b={0,1,0};}
    else {a={0,1,0};b={0,0,1};}
    const Cell normal=outward[face];
    auto occupied=[&](Cell q){return VoxelWorld::Inside(q.x,q.y,q.z)&&BlocksLight(w.Get(q.x,q.y,q.z));};
    std::array<float,4> result{};
    for(int i=0;i<4;++i){auto c=cube[corners[face][i]];
        int sa=(face<4?c.x:c.y)>.5f?1:-1,sb=(face<2?c.z:face<4?c.y:c.z)>.5f?1:-1;
        Cell sideA{p.x+normal.x+a.x*sa,p.y+normal.y+a.y*sa,p.z+normal.z+a.z*sa};
        Cell sideB{p.x+normal.x+b.x*sb,p.y+normal.y+b.y*sb,p.z+normal.z+b.z*sb};
        Cell corner{sideA.x+b.x*sb,sideA.y+b.y*sb,sideA.z+b.z*sb};
        int oa=occupied(sideA),ob=occupied(sideB),oc=occupied(corner);
        int value=oa&&ob?0:3-oa-ob-oc;
        result[i]=.76f+.24f*value/3.f;
    }
    return result;
}
void litFace(Batch& batch,const VoxelWorld& w,const CaveLightField& field,Cell p,int face,int tile,bool local=false){
    const auto n=outward[face];
    const auto ao=faceAmbientOcclusion(w,p,face);
    const Vector3 origin{float(p.x),float(p.y),float(p.z)};
    const Vector3 v0=cube[corners[face][0]];
    const Vector3 across=Vector3Subtract(cube[corners[face][3]],v0);
    const Vector3 up=Vector3Subtract(cube[corners[face][1]],v0);
    const bool nearTorch=std::any_of(field.torches.begin(),field.torches.end(),[&](Vector3 t){
        return Vector3DistanceSqr(t,origin)<=100;
    });
    const int divisions=nearTorch?2:1;
    struct Sample { Vector3 position; Color tint; float ao; };
    Sample samples[3][3];
    for(int j=0;j<=divisions;++j)for(int i=0;i<=divisions;++i){
        const float u=float(i)/divisions,v=float(j)/divisions;
        Vector3 offset=Vector3Add(v0,Vector3Add(Vector3Scale(across,u),Vector3Scale(up,v)));
        Vector3 vertex=Vector3Add(origin,offset);
        Color tint=caveLightColor(field,{vertex.x+n.x*.5f,vertex.y+n.y*.5f,vertex.z+n.z*.5f});
        float direct=nearTorch?directLight(w,field,vertex,{float(n.x),float(n.y),float(n.z)}):0;
        tint.g=static_cast<unsigned char>(std::lround(255*std::sqrt(std::clamp(direct*.25f,0.f,1.f))));
        samples[j][i]={local?offset:vertex,tint,std::lerp(std::lerp(ao[0],ao[3],u),std::lerp(ao[1],ao[2],u),v)};
    }
    float step=1.f/divisions;
    for(int j=0;j<divisions;++j)for(int i=0;i<divisions;++i){
        const auto& a=samples[j][i];const auto& b=samples[j+1][i];
        const auto& c=samples[j+1][i+1];const auto& d=samples[j][i+1];
        batch.QuadColored({a.position,b.position,c.position,d.position},tile,{a.tint,b.tint,c.tint,d.tint},
                          false,{a.ao,b.ao,c.ao,d.ao},{i*step,1-(j+1)*step,step,step},true);
    }
}
int tileFor(Block b,int f){
    if(int i=MineralIndex(b);i>=0)return i<4?2:3;
    b=BuildingMaterial(b);
    if(IsGroundMaterial(b)){
        int i=int(b)-int(Sandstone);
        return f<2&&GroundMaterials[i].cap?94+i:86+i;
    }
    if(IsIce(b))return 63+int(b)-int(FragileIce);
    if(b==TerrainLava)return 69;
    if(b==WoodPlanks)return 53;
    if(IsTorch(b))return 25;
    if(b==CactusFlower)return 50;
    if(b==CactusFruit)return 51;
    if(b==StickItem)return 52;
    if(IsCactus(b))return 49;
    if(IsCanopy(b))return leafTile(b);
    if(IsTrunk(b))return f<2?ringTile(b):barkTile(b);
    if(TreePart(b))return barkTile(b);
    if(IsPlant(b))return plantTile(b);
    switch(b){case Block::Grass:return f==0?0:f==1?1:15;case Block::Soil:return 1;case Block::Stone:return 2;
    case Block::Bedrock:case Block::Deep:return 3;case Block::Sand:return 4;case Block::Snow:return 5;
    case Block::Gravel:return 21;case Block::Mud:return 22;case Block::Flagstone:return 17;case Block::Carved:return 18;case Block::Ore:return 19;
    case Block::Shrine:return f<2?13:14;case Block::Wood:return f<2?12:6;default:return 0;}
}
void cactusGeometry(Batch& batch,const std::array<BlockModel,3>& cacti,const DesertModels& desert,Block type,Vector3 pivot){
    batch.Plant(cacti[CactusShape(type)],pivot,49,WHITE,1,cactusAngle(type));
    pivot.y+=.54f;
    if(type==FloweringCrown)batch.Plant(desert.blossom,pivot,50,WHITE);
    if(type==FruitingCrown)batch.Plant(desert.fruit,pivot,51,WHITE);
}
void slabGeometry(Batch& batch,const BlockModel& model,Block type,Cell p,Color tint,const VoxelWorld* world=nullptr){
    for(const auto& tri:model){
        const auto n=tri.vertices[0].normal;
        const int face=n.y>.5f?0:n.y<-.5f?1:n.z<-.5f?2:n.z>.5f?3:n.x<0?4:5;
        if(world&&face!=0){
            auto d=outward[face];Block adjacent=world->Get(p.x+d.x,p.y+d.y,p.z+d.z);
            if(SlabFor(adjacent)!=Block::Air||(face>=2&&IsSlab(adjacent)))continue;
        }
        const int tile=tileFor(type,face);
        for(const auto& v:tri.vertices){
            batch.positions.push_back({p.x+.5f+v.position.x,p.y+v.position.y,p.z+.5f+v.position.z});
            batch.normals.push_back(v.normal);
            batch.tex.push_back({(tile%4*128+.5f+127*v.uv.x)/512,(tile/4*128+.5f+127*v.uv.y)/4096});
            batch.color.push_back(face==1?WHITE:tint);batch.tangent.push_back({0,0,0,1});
        }
    }
}
void jointGeometry(Batch& batch,Block type,Cell p){
    const int mask=TimberMask(type);
    const float radius=IsRoot(type)?.19f:.14f,mid=IsRoot(type)?.3125f:.4375f;
    float horizontal[]={0,.5f-radius,.5f+radius,1},vertical[]={0,mid-radius,mid+radius,1};
    auto filled=[&](int x,int y,int z){
        if(x<0||x>2||y<0||y>2||z<0||z>2)return false;
        if(x==1&&y==1&&z==1)return true;
        if(y==1&&z==1)return (mask&(1<<(x==2?0:2)))!=0;
        if(x==1&&y==1)return (mask&(1<<(z==0?1:3)))!=0;
        return x==1&&z==1&&(mask&(1<<(y==2?4:5)))!=0;
    };
    for(int z=0;z<3;++z)for(int y=0;y<3;++y)for(int x=0;x<3;++x){
        if(!filled(x,y,z))continue;
        for(int f=0;f<6;++f){auto d=outward[f];
            if(filled(x+d.x,y+d.y,z+d.z))continue;
            std::array<Vector3,4> points;
            for(int j=0;j<4;++j){auto v=cube[corners[f][j]];
                points[j]={p.x+horizontal[x+int(v.x)],p.y+vertical[y+int(v.y)],p.z+horizontal[z+int(v.z)]};}
            batch.Quad(points,6,WHITE);
        }
    }
}
void stairGeometry(Batch& batch,const std::array<BlockModel,3>& models,Block type,Cell cell){
    auto shape=StairCorner(type);
    int model=shape==StairShape::Straight?0:shape<=StairShape::InnerRight?1:2;
    bool mirror=shape==StairShape::InnerRight||shape==StairShape::OuterRight,top=StairInverted(type);
    auto orient=[&](Vector3 v){
        if(mirror)v.z=-v.z;
        if(top)v.y=-v.y;
        switch(StairDirection(type)){
            case 1:return Vector3{v.z,v.y,-v.x};
            case 2:return Vector3{-v.x,v.y,-v.z};
            case 3:return Vector3{-v.z,v.y,v.x};
            default:return v;
        }
    };
    for(const auto& tri:models[model]){
        for(int i=0;i<3;++i){
            const auto& v=tri.vertices[(mirror!=top)&&i?3-i:i];
            const auto normal=orient(v.normal),point=orient(v.position);
            int face=normal.y>.5f?0:normal.y<-.5f?1:2;
            int tile=tileFor(type,face);
            batch.positions.push_back({cell.x+.5f+point.x,cell.y+float(top)+point.y,cell.z+.5f+point.z});
            batch.normals.push_back(normal);batch.color.push_back(WHITE);batch.tangent.push_back({0,0,0,1});
            batch.tex.push_back({(tile%4*128+.5f+127*v.uv.x)/512,(tile/4*128+.5f+127*v.uv.y)/4096});
        }
    }
}
Matrix tumbleweedPose(const Tumbleweed& t){
    auto turn=MatrixRotate({VoxelWorld::WindZ,0,-VoxelWorld::WindX},t.roll);
    return MatrixMultiply(MatrixMultiply(MatrixTranslate(0,-.4f,0),turn),MatrixTranslate(t.x,t.y+.4f,t.z));
}
Batch landGeometry(const VoxelWorld& w,int ch,Batch& glass,MineralGlowField& oreGlow,std::vector<CanopyCell>& canopy,std::array<std::vector<Matrix>,PlantCount>& vegetation,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,3>& cacti,const DesertModels& desert,const std::optional<Cell>& shaking,std::vector<SceneryProp>* props=nullptr,Batch* moving=nullptr){
    for(auto& list:vegetation)list.clear();
    canopy.clear();
    std::unordered_map<VoxelWorld::KeyType,unsigned char> exposure;
    auto exposedSides=[&](Cell p){
        auto [it,inserted]=exposure.try_emplace(VoxelWorld::Key(p.x,p.y,p.z),0);
        if(inserted)for(int f=0;f<6;++f){
            auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            Block n=w.Get(q.x,q.y,q.z);
            if(shaking==q||(!IsCanopy(n)&&(!BlocksLight(n)||IsSlab(n)||IsStair(n)||IsTrunk(n)||TreePart(n)||IsCactus(n))))
                it->second|=1<<f;
        }
        return it->second;
    };
    Batch b;auto origin=w.ChunkOrigin(ch);int ox=origin.x,oz=origin.z;auto caveLight=caveLightField(w,ch);
    auto crystals=[&](Batch& batch,Cell p,Block block,int face,bool cave,bool local=false){
        int index=MineralIndex(block);
        if(index<0)return;
        Vector3 pivot{p.x+.5f,float(p.y),p.z+.5f};
        auto d=outward[face];
        Color tint=cave?caveLightColor(caveLight,{pivot.x+d.x,pivot.y+.5f+d.y,pivot.z+d.z}):WHITE;
        auto& destination=!local&&GlassMineral(index)?glass:batch;
        const auto& frame=mineralFrame(w.recipe.seed,p);
        int original=frame.originalFace[face];
        Vector3 shift=Vector3Transform(mineralOffset(w.recipe.seed,p,original),frame.rotation);
        destination.Authored(miningAssets().faces[index][original],Vector3Add(local?Vector3{.5f,0,.5f}:pivot,shift),tint,cave,&frame.rotation);
    };
    if(moving&&shaking){
        const auto p=*shaking;
        Block type=w.Get(p.x,p.y,p.z);
        if(IsSolid(type)&&!IsCanopy(type)&&!TreePart(type)&&!IsTrunk(type)&&!IsCactus(type)&&!IsSlab(type)&&!IsStair(type)){
            for(int f=0;f<6;++f){
                const auto d=outward[f];
                const Cell air{p.x+d.x,p.y+d.y,p.z+d.z};
                const int tile=tileFor(type,f);
                if(air.y<=w.At(air.x,air.z).height)
                    litFace(*moving,w,caveLight,p,f,tile,true);
                else moving->Face({},f,tile,WHITE);
                crystals(*moving,p,type,f,air.y<=w.At(air.x,air.z).height,true);
            }
        }
    }
    auto block=[&](Cell p){auto type=w.Get(p.x,p.y,p.z);if(type==Block::Air||type==TerrainLava||BuildingMaterial(type)==CrystalIce||(shaking&&p==*shaking))return;
        auto hash=Hash(p.x,p.z,uint32_t(w.recipe.seed));float var=.94f+(hash%12)*.006f;
        if(props&&(TreePart(type)||IsTrunk(type)||IsCactus(type)||IsSlab(type)||IsStair(type))){props->push_back({type,p});return;}
        if(IsTorch(type))return;
        if(IsSlab(type)||IsStair(type)){
            Color tint=BuildingMaterial(type)==Block::Grass?biomeTint(w.At(p.x,p.z).habitat,false):WHITE;
            auto first=b.positions.size();
            if(IsStair(type))stairGeometry(b,desert.stairs,type,p);
            else slabGeometry(b,desert.slab,type,p,tint,&w);
            if(p.y<=w.At(p.x,p.z).height)for(size_t i=first;i<b.positions.size();++i){
                b.color[i]=caveLightColor(caveLight,Vector3Add(b.positions[i],Vector3Scale(b.normals[i],.5f)));
                b.tangent[i].x=1;
            }
            return;
        }
        if(IsCactus(type)){
            cactusGeometry(b,cacti,desert,type,{p.x+.5f,float(p.y),p.z+.5f});
            return;
        }
        if(IsTrunk(type)||TreePart(type)){
            const auto first=b.positions.size();
            if(IsTrunk(type))
                b.Timber(treeParts[2],p,w.Get(p.x,p.y+1,p.z)!=type||shaking==Cell{p.x,p.y+1,p.z},w.Get(p.x,p.y-1,p.z)!=type||shaking==Cell{p.x,p.y-1,p.z},type);
            else if(IsTimberJoint(type))jointGeometry(b,type,p);
            else{
                auto shape=BranchMesh(type);int id=int(shape)-int(Block::BranchE);
                b.Plant(treeParts[int(shape)>=FirstTreeLink?3+(int(shape)-FirstTreeLink)/4:id/4],{p.x+.5f,float(p.y),p.z+.5f},barkTile(type),WHITE,1,(id%4)*PI*.5f);
            }
            if(p.y<w.At(p.x,p.z).height)for(size_t i=first;i<b.positions.size();++i){
                Color light=caveLightColor(caveLight,Vector3Add(b.positions[i],Vector3Scale(b.normals[i],.5f)));
                const float direct=directLight(w,caveLight,b.positions[i],b.normals[i]);
                light.g=static_cast<unsigned char>(std::lround(255*std::sqrt(std::clamp(direct*.25f,0.f,1.f))));
                b.color[i]=light;b.tangent[i].x=1;
            }
            return;
        }
        if(IsPlant(type)){
            int kind=PlantIndex(type);
            auto transform=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),plantShape(type,hash));
            auto pose=MatrixMultiply(transform,MatrixTranslate(p.x+.5f,float(p.y),p.z+.5f));
            instanceTint(pose,w.At(p.x,p.z).habitat,false);vegetation[kind].push_back(pose);return;
        }
        if(IsCanopy(type)){
            const auto sides=exposedSides(p);
            if(!sides)return;
            const auto variation=Hash(p.x,p.z,uint32_t(p.y));
            const float radius=canopyRadius(variation);
            const int value=(IsCanopy(w.Get(p.x,p.y+1,p.z))?164:211)+int(hash%22);
            auto tintFor=[&](Block species){
                if(species==ForestPiece(TreeSpecies::Cherry,1))return Color{(unsigned char)value,(unsigned char)(value*.94f),(unsigned char)value,255};
                return biomeTint(w.At(p.x,p.z).habitat,true,{(unsigned char)(value*.85f),(unsigned char)value,(unsigned char)(value*.84f),255});
            };
            const auto tint=tintFor(type);
            canopy.push_back({p,type,tint,sides,static_cast<unsigned char>(variation&15),radius});
            for(int f=0;f<6;++f){
                const bool outer=(sides&(1<<f))!=0;
                auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
                if(outer)b.Face(p,f,leafTile(type),tint);
                else{
                    auto inner=w.Get(q.x,q.y,q.z);
                    if(!IsCanopy(inner)||exposedSides(q))continue;
                    b.Face(q,f^1,leafTile(inner),tintFor(inner));
                }
                const Vector4 proxy{p.x+.5f,p.y+.5f,p.z+.5f,-radius-(outer?0.f:32.f)};
                std::fill(b.tangent.end()-6,b.tangent.end(),proxy);
            }
            return;
        }
        
        for(int f=0;f<6;++f){auto d=outward[f];int x=p.x+d.x,y=p.y+d.y,z=p.z+d.z;
            if(!VoxelWorld::Inside(x,y,z))continue;
            auto adj=w.Get(x,y,z);if(BlocksLight(adj)&&!IsCanopy(adj)&&!TreePart(adj)&&!IsTrunk(adj)&&!IsCactus(adj)&&!IsStair(adj)&&(!IsSlab(adj)||f==0))continue;
            unsigned char n=static_cast<unsigned char>(std::clamp(248.f*var,0.f,255.f));
            int tile=tileFor(type,f);
            if(f==0 && type==Block::Flagstone && p==w.FirePit())tile=20;
            bool cave=!BlocksLight(adj)&&y<=w.At(x,z).height;
            crystals(b,p,type,f,cave);
            if(cave)litFace(b,w,caveLight,p,f,tile);
            else{
                Color tint{n,n,n,255};
                if(type==Block::Grass&&f!=1)tint=biomeTint(w.At(p.x,p.z).habitat,false,tint);
                b.Face(p,f,tile,tint,1.f,0.f,faceAmbientOcclusion(w,p,f));
            }}
    };
    const auto& extras=w.Extras(ch);
    for(int z=oz;z<oz+Chunk;++z)for(int x=ox;x<ox+Chunk;++x){
        auto c=w.At(x,z);int low=c.height;
        for(int f=2;f<6;++f){auto d=outward[f];int nx=x+d.x,nz=z+d.z;if(VoxelWorld::Inside(nx,0,nz))low=std::min(low,1+w.At(nx,nz).height);}
        auto caveFace=[&](int y,int f){
            Cell faceCell{x,y,z};
            if((shaking&&faceCell==*shaking)||y>=low||y<=Bottom||extras.contains(VoxelWorld::Key(x,y,z)))return;
            Block material=w.Get(x,y,z);if(!IsSolid(material)||BuildingMaterial(material)==CrystalIce)return;
            auto d=outward[f];if(BlocksLight(w.Get(x+d.x,y+d.y,z+d.z)))return;
            litFace(b,w,caveLight,faceCell,f,tileFor(material,f));
            crystals(b,faceCell,material,f,true);
        };
        const auto& own=w.CavesAt(x,z);
        for(auto span:own){caveFace(span.bottom-1,0);caveFace(span.top+1,1);}
        for(int f=2;f<6;++f){auto d=outward[f];
            for(auto span:w.CavesAt(x+d.x,z+d.z)){
                int y=span.bottom,end=std::min<int>(span.top,low-1);
                for(auto hole:own){
                    if(y>end||hole.bottom>end)break;
                    for(;y<hole.bottom&&y<=end;++y)caveFace(y,f);
                    y=std::max(y,int(hole.top)+1);
                }
                for(;y<=end;++y)caveFace(y,f);
            }
        }
        for(int y=low;y<=c.height;++y)if(!extras.contains(VoxelWorld::Key(x,y,z)))block({x,y,z});
        if(!extras.contains(VoxelWorld::Key(x,c.height+1,z))){
            auto above=w.Get(x,c.height+1,z);
            if(IsPlant(above)||IsSlab(above))block({x,c.height+1,z});
        }
    }
    for(auto k:extras)block(VoxelWorld::Decode(k));
    for(Cell p:w.FluidFaces(ch,true)){
        float height=w.LavaHeight(p);if(height<=0)continue;
        for(int f:{0,2,3,4,5}){
            auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            if(IsSolid(w.Get(q.x,q.y,q.z)))continue;
            float neighbor=w.LavaHeight(q);
            if(f==0?neighbor==0:neighbor<height)b.Face(p,f,69,WHITE,height,neighbor);
        }
    }
    if(shaking){
        Cell s=*shaking;Block removed=w.Get(s.x,s.y,s.z);
        if(IsSolid(removed)&&!TreePart(removed)&&!IsCanopy(removed)&&!IsTrunk(removed)&&!IsCactus(removed)&&!IsSlab(removed)&&!IsStair(removed)){
            for(int f=0;f<6;++f){
                Cell d=outward[f],adj{s.x+d.x,s.y+d.y,s.z+d.z};
                if(adj.x<ox||adj.z<oz||adj.x>=ox+Chunk||adj.z>=oz+Chunk)continue;
                Block side=w.Get(adj.x,adj.y,adj.z);
                if(!IsSolid(side)||TreePart(side)||IsCanopy(side)||IsTrunk(side)||IsCactus(side)||IsSlab(side)||IsStair(side))continue;
                int face=f^1;int tile=tileFor(side,face);
                if(face==0&&side==Block::Flagstone&&adj==w.FirePit())tile=20;
                litFace(b,w,caveLight,adj,face,tile);
                crystals(b,adj,side,face,true);
            }
        }
    }
    for(auto [key,color]:caveLight.ores){
        Cell q=VoxelWorld::Decode(key);
        oreGlow.Stamp(w,{q.x+.5f,q.y+.5f,q.z+.5f,color},OreGlowRadius);
    }
    bakeRadiance(b,caveLight);bakeRadiance(glass,caveLight);
    if(moving&&shaking)bakeRadiance(*moving,caveLight,{float(shaking->x),float(shaking->y),float(shaking->z)});
    return b;
}
Batch waterGeometry(const VoxelWorld& w,int ch,std::map<float,int>* surfaceAreas=nullptr){Batch b;
    for(Cell p:w.ReflectiveIceCells(ch)){
        Block ice=w.Get(p.x,p.y,p.z);
        int tile=tileFor(BuildingMaterial(ice),0);
        if(!IsStair(ice)&&!IsSlab(ice)){
            for(int face=0;face<6;++face){
                auto d=outward[face];
                Block other=w.Get(p.x+d.x,p.y+d.y,p.z+d.z);
                if(IsSolid(other)&&!IsStair(other)&&!IsSlab(other)&&(ice==CrystalIce?other==CrystalIce:other!=CrystalIce))continue;
                b.Face(p,face,tile,WHITE);
                if(surfaceAreas&&face==0)(*surfaceAreas)[float(p.y+1)]+=4;
            }
            continue;
        }
        auto occupied=[&](int x,int y,int z){
            int dx=x<0?-1:x/2,dy=y<0?-1:y/2,dz=z<0?-1:z/2;
            Block t=w.Get(p.x+dx,p.y+dy,p.z+dz);
            if(!IsSolid(t))return false;
            if(BuildingMaterial(ice)==CrystalIce&&BuildingMaterial(t)!=CrystalIce)return false;
            if(BuildingMaterial(ice)!=CrystalIce&&BuildingMaterial(t)==CrystalIce)return false;
            float u=(x-2*dx+.5f)*.5f,v=(z-2*dz+.5f)*.5f,h=(y-2*dy+.5f)*.5f;
            return h>=BlockBottom(t,u,v)&&h<BlockSurface(t,u,v);
        };
        for(int z=0;z<2;++z)for(int y=0;y<2;++y)for(int x=0;x<2;++x){
            if(!occupied(x,y,z))continue;
            for(int f=0;f<6;++f){
                auto d=outward[f];
                if(occupied(x+d.x,y+d.y,z+d.z))continue;
                std::array<Vector3,4> points;
                for(int i=0;i<4;++i){
                    auto v=cube[corners[f][i]];
                    points[i]={p.x+(x+v.x)*.5f,p.y+(y+v.y)*.5f,p.z+(z+v.z)*.5f};
                }
                b.Quad(points,tile,WHITE);
                if(surfaceAreas&&f==0)++(*surfaceAreas)[points[0].y];
            }
        }
    }
    for(Cell p:w.FluidFaces(ch)){float h=w.WaterHeight(p.x,p.y,p.z);
        if(h>0&&!w.Water(p.x,p.y+1,p.z)&&!IsSolid(w.Get(p.x,p.y+1,p.z))){
            b.Face(p,0,16,WHITE,h,0.f,faceAmbientOcclusion(w,p,0));
            if(surfaceAreas)(*surfaceAreas)[p.y+h]+=4;
        }
        for(int f=2;f<6;++f){auto d=outward[f];float side=w.WaterHeight(p.x+d.x,p.y,p.z+d.z);
            if(side<h&&!IsSolid(w.Get(p.x+d.x,p.y,p.z+d.z)))b.Face(p,f,16,WHITE,h,side,faceAmbientOcclusion(w,p,f));}
    }return b;
}
void scalar(Shader s,const char* name,float n){SetShaderValue(s,GetShaderLocation(s,name),&n,SHADER_UNIFORM_FLOAT);}
void integer(Shader s,const char* name,int n){SetShaderValue(s,GetShaderLocation(s,name),&n,SHADER_UNIFORM_INT);}
void background(Shader s,int w,int h){
    Vector2 size{float(w),float(h)};SetShaderValue(s,GetShaderLocation(s,"resolution"),&size,SHADER_UNIFORM_VEC2);
    BeginShaderMode(s);DrawRectangle(0,0,w,h,WHITE);EndShaderMode();
}
}
void RealmView::DrawItem(Block item,Rectangle box) const {
    if(IsGear(item)){DrawInventoryIcon(int(item)-512,box);return;}
    if(MineralIndex(item)>=0||!KnownBlock(int(item))){DrawPreview(item,box,.65f);return;}
    if(IsStair(item)||IsSlab(item)||IsDesertIngredient(item)||IsCactus(item)||IsPlant(item)||IsCanopy(item)||TreePart(item)||IsTorch(item)||IsTrunk(item)){DrawPreview(item,box,.65f);return;}
    auto v=[&](float x,float y){return Vector2{box.x+x*box.width,box.y+y*box.height};};
    Vector2 top=v(.5f,.045f),left=v(.06f,.28f),right=v(.94f,.28f),mid=v(.5f,.52f),low=v(.5f,.97f);
    int sideTile=item==Block::Water?16:IsCanopy(item)?(leafTile(item)):tileFor(item,3);
    int capTile=item==Block::Water||IsCanopy(item)?sideTile:tileFor(item,0);
    auto face=[&](int tile,std::array<Vector2,4> points,Color tint){
        float u=(tile%4)*.25f+.001f,v0=(tile/4)*.03125f+.00025f;
        Vector2 uv[]={{u,v0},{u,v0+.031f},{u+.248f,v0+.031f},{u+.248f,v0}};
        rlColor4ub(tint.r,tint.g,tint.b,255);
        for(int n=0;n<4;++n){rlTexCoord2f(uv[n].x,uv[n].y);rlVertex2f(points[n].x,points[n].y);}
    };
    rlSetTexture(atlas_.id);rlBegin(RL_QUADS);
    face(sideTile,{left,v(.06f,.72f),low,mid},{204,200,183,255});
    face(sideTile,{mid,low,v(.94f,.72f),right},{151,163,163,255});
    face(capTile,{top,left,mid,right},WHITE);
    rlEnd();rlSetTexture(0);
}
void RealmView::DrawInventoryIcon(int icon,Rectangle box,Color tint)const{
    DrawTexturePro(gearIcons_,{float(icon%8*24),float(icon/8*24),24,24},box,{},0,tint);
}
namespace {
Texture2D starSprite(){
    constexpr int side=128;Image im=GenImageColor(side,side,BLANK);auto* texels=static_cast<Color*>(im.data);
    for(int y=0;y<side;++y)for(int x=0;x<side;++x){
        float dx=(x+.5f)/side*2-1,dy=(y+.5f)/side*2-1,r=std::hypot(dx,dy);
        float core=std::exp(-r*r*110),halo=.47f*std::exp(-r*r*9);
        float rays=.45f*std::exp(-std::min(std::abs(dx),std::abs(dy))*70-r*5);
        texels[y*side+x]={255,static_cast<unsigned char>(194+59*core),static_cast<unsigned char>(112+136*core),
                         static_cast<unsigned char>(255*std::clamp(core+halo+rays,0.f,1.f))};
    }
    auto tex=LoadTextureFromImage(im);UnloadImage(im);SetTextureFilter(tex,TEXTURE_FILTER_BILINEAR);return tex;
}
float ease(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
}
void RealmView::Initialize(const BlockModel& leafModel,const std::array<BlockModel,PlantCount>& plants,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,2>& torches,const std::array<BlockModel,3>& cacti,const DesertModels& desert){
    if(atlas_.id)return;

    auto field=GenImageColor(35,35,{128,128,128,255});flowMap_=LoadTextureFromImage(field);UnloadImage(field);
    footsteps_.Load();plants_=plants;treeParts_=treeParts;cacti_=cacti;desert_=desert;
    leafExtent_=1;
    for(size_t i=0;i<canopySpecies.size();++i){
        Batch b;for(int f=0;f<6;++f)b.Face({},f,leafTile(canopySpecies[i]),WHITE);
        leafCubes_[i]=b.Upload();
    }
    std::vector<BlockModel> cards;
    for(const auto& tri:leafModel){
        auto adjoining=[&](const BlockModel& card){
            for(const auto& t:card){
                if(std::abs(Vector3DotProduct(tri.vertices[0].normal,t.vertices[0].normal))<.999f)continue;
                int common=0;
                for(const auto& a:tri.vertices)for(const auto& b:t.vertices)if(Vector3DistanceSqr(a.position,b.position)<1e-8f){++common;break;}
                if(common>=2)return true;
            }
            return false;
        };
        auto card=std::find_if(cards.begin(),cards.end(),adjoining);
        if(card==cards.end())cards.push_back({tri});else card->push_back(tri);
    }
    for(const auto& geometry:cards){
        auto& card=leafCards_.emplace_back();
        for(int turn=0;turn<16;++turn){
            const auto rotation=MatrixRotateY(turn*PI/8.f);
            for(const auto& tri:geometry)for(const auto& v:tri.vertices){
                auto p=Vector3Transform(Vector3Subtract(v.position,{0,.5f,0}),rotation);
                leafExtent_=std::max(leafExtent_,std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})+.4f);
                for(int f=0;f<6;++f){
                    auto d=outward[f];
                    if(p.x*d.x+p.y*d.y+p.z*d.z>=.40f)card.sides[turn]|=1<<f;
                }
            }
        }
        for(size_t i=0;i<canopySpecies.size();++i){
            Batch b;b.Plant(geometry,{.5f,0,.5f},leafTile(canopySpecies[i]),WHITE);
            card.species[i]=b.Upload();
        }
    }
    std::ifstream clip("assets/models/blocks/block_impact.motion");
    for(auto& k:impactClip_)if(!(clip>>k.x>>k.y>>k.z>>k.w))throw std::runtime_error("Missing block impact animation");
    TraceLog(LOG_INFO,"REALM: authored leaf cell, %d triangles",int(leafModel.size()));
    const std::filesystem::path tiles="assets/textures/world/tiles";
    std::ifstream layout(tiles/"atlas.txt");
    if(!layout)throw std::runtime_error("Missing world tile layout");
    Image map=GenImageColor(512,4096,BLANK);
    auto loadTile=[&](int slot,const std::string& name){
        const auto file=(tiles/(name+".png")).string();
        Image tile=LoadImage(file.c_str());
        if(tile.width!=128||tile.height!=128){
            UnloadImage(tile);UnloadImage(map);
            throw std::runtime_error("Invalid world tile: "+file);
        }
        int x=slot%4*128,y=slot/4*128;
        ImageDraw(&map,tile,{0,0,128,128},{float(x),float(y),128,128},WHITE);
        UnloadImage(tile);
    };
    for(int slot=0;slot<=25;++slot){
        std::string name;
        if(!(layout>>name)){
            UnloadImage(map);
            throw std::runtime_error("Incomplete world tile layout");
        }
        loadTile(slot,name);
    }
    for(const auto& plant:PlantModels)if(plant.tile>25)loadTile(plant.tile,plant.model);
    loadTile(50,"desert_flower");loadTile(51,"desert_fruit");loadTile(52,"desert_stick");loadTile(53,"golden_planks");
    int treeTile=54;
    for(auto species:{"fir","elder","cherry"})for(auto part:{"bark","endgrain","canopy"})
        loadTile(treeTile++,std::string(species)+"_"+part);
    for(auto name:{"floe_ice","packed_ice","blue_ice","crystal_ice","sole_normal","furrow_normal"})loadTile(treeTile++,name);
    for(int i=0;i<MineralCount;++i)loadTile(70+i,std::string("mineral_")+Minerals[i].slug);
    auto loadGround=[&](int slot,const char* filename){
        auto path=tiles.parent_path()/"blocks"/(std::string(filename)+".png");
        Image tile=LoadImage(path.string().c_str());
        if(!tile.data)throw std::runtime_error("Missing terrain texture: "+path.string());
        ImageResizeNN(&tile,128,128);
        ImageDraw(&map,tile,{0,0,128,128},{float(slot%4*128),float(slot/4*128),128,128},WHITE);
        UnloadImage(tile);
    };
    for(int i=0;i<int(std::size(GroundMaterials));++i){
        loadGround(86+i,GroundMaterials[i].side);
        if(auto cap=GroundMaterials[i].cap)loadGround(94+i,cap);
    }
    Image lava=LoadImage((tiles.parent_path()/"blocks/Fluid_Lava.png").string().c_str());
    if(!lava.data)throw std::runtime_error("Missing lava texture");
    ImageResizeNN(&lava,128,128);
    ImageDraw(&map,lava,{0,0,128,128},{128,2176,128,128},WHITE);UnloadImage(lava);
    Image rind=LoadImage((tiles.parent_path()/"foliage/Plants/Cactus1_Texture.png").string().c_str());
    if(!rind.data)throw std::runtime_error("Missing cactus rind");
    ImageResizeNN(&rind,128,128);
    ImageDraw(&map,rind,{0,0,128,128},{128,1536,128,128},WHITE);UnloadImage(rind);
    Image icons=LoadImage("assets/ui/inventory.png");
    if(icons.width!=192||icons.height!=72)throw std::runtime_error("Missing inventory sprite atlas");
    gearIcons_=LoadTextureFromImage(icons);
    SetTextureFilter(gearIcons_,TEXTURE_FILTER_POINT);
    for(int i=0;i<int(Gear::Count);++i){
        int tile=37+i,ox=i%8*24,oy=i/8*24;
        auto sprite=ImageFromImage(icons,{float(ox),float(oy),24,24});
        ImageResizeNN(&sprite,128,128);
        ImageDraw(&map,sprite,{0,0,128,128},{float(tile%4*128),float(tile/4*128),128,128},WHITE);
        UnloadImage(sprite);
        Batch mesh;
        for(int y=0;y<24;++y)for(int x=0;x<24;++x){
            auto filled=[&](int a,int b){return a>=0&&a<24&&b>=0&&b<24&&GetImageColor(icons,ox+a,oy+b).a>0;};
            if(!filled(x,y))continue;
            for(int face=0;face<6;++face){
                auto n=outward[face];
                if(!n.z&&filled(x+n.x,y-n.y))continue;
                std::array<Vector3,4> points;
                for(int k=0;k<4;++k){auto v=cube[corners[face][k]];
                    points[k]={(x+v.x)/24.f,(23-y+v.y)/24.f,.46f+v.z*.08f};}
                mesh.QuadColored(points,tile,{WHITE,WHITE,WHITE,WHITE},false,{1,1,1,1},{(x+.5f)/24,(y+.5f)/24,0,0});
            }
        }
        held_[int(GearItem(Gear(i)))]=mesh.Upload();
    }
    UnloadImage(icons);
    for(int i=1;i<=int(LastBlock);++i){
        if(!KnownBlock(i))continue;
        auto b=Block(i);int k=b==Block::Water?16:b==Block::Leaves?7:b==Block::Pine?8:tileFor(b,0);

        int red=0,green=0,blue=0,count=0;
        for(int y=2;y<128;y+=7)for(int x=2;x<128;x+=7){auto c=GetImageColor(map,k%4*128+x,k/4*128+y);
            if(c.a<64)continue;red+=c.r;green+=c.g;blue+=c.b;++count;}
        if(count)mapColors_[i]={(unsigned char)(red/count),(unsigned char)(green/count),(unsigned char)(blue/count),255};
    }
    atlas_=LoadBlockMipmaps(map,128);UnloadImage(map);
    terrain_=LoadMaterialDefault();terrain_.maps[MATERIAL_MAP_DIFFUSE].texture=atlas_;
    handShader_=TitleScene::LoadWorldShader("shaders/held.vs","shaders/held.fs");
    handMaterial_=LoadMaterialDefault();handMaterial_.shader=handShader_;
    Batch bush;bush.Plant(desert.tumbleweed,{},52,WHITE);tumbleweedMesh_=bush.Upload();
    const auto& authored=miningAssets().items;
    for(int i=1;i<=int(LastItem);++i){
        if(!KnownItem(i)||IsGear(Block(i)))continue;
        Block item=Block(i);Batch batch;
        if(auto m=authored.find(item);m!=authored.end())batch.Authored(m->second,{.5f,0,.5f});
        else if(IsCactus(item))cactusGeometry(batch,cacti,desert,item,{.5f,0,.5f});
        else if(IsStair(item))stairGeometry(batch,desert.stairs,item,{});
        else if(IsSlab(item))slabGeometry(batch,desert.slab,item,{},WHITE);
        else if(IsDesertIngredient(item)){
            const auto& model=item==StickItem?desert.stick:item==CactusFruit?desert.fruit:desert.blossom;
            batch.Plant(model,{.5f,0,.5f},tileFor(item,0),WHITE);
        }
        else if(IsTorch(item))batch.Plant(torches[item!=TorchTop],{.5f,0,.5f},25,WHITE,1,torchAngle(item));
        else if(IsTrunk(item))batch.Timber(treeParts_[2],{},true,true,item);
        else if(IsTimberJoint(item))jointGeometry(batch,item,{});
        else if(TreePart(item)){
            auto shape=BranchMesh(item);int id=int(shape)-int(Block::BranchE);batch.Plant(treeParts_[int(shape)>=FirstTreeLink?3+(int(shape)-FirstTreeLink)/4:id/4],{.5f,0,.5f},barkTile(item),WHITE,1,(id%4)*PI*.5f);
        }else if(IsPlant(item))batch.Plant(plants[PlantIndex(item)],{.5f,0,.5f},plantTile(item),WHITE);
        else if(IsCanopy(item))batch.Plant(leafModel,{.5f,0,.5f},leafTile(item),WHITE);
        else for(int f=0;f<6;++f)batch.Face({},f,item==Block::Water?16:tileFor(item,f),WHITE,item==Block::Water?8.f/9.f:1.f);
        held_[i]=batch.Upload();
        if(!KnownBlock(i))continue;
        itemBounds_[i]=GetMeshBoundingBox(held_[i]);
        BuildOutline(item);
    }
    cosmic_=LoadShader(nullptr,"shaders/genesis.fs");
    starlight_=starSprite();
    weatherShader_=LoadShader("shaders/weather.vs","shaders/weather.fs");
    Image wound=GenImageColor(256,256,BLANK);auto pixels=static_cast<Color*>(wound.data);
    for(int y=0;y<256;++y)for(int x=0;x<256;++x){
        float u=std::abs((x+.5f)/128-1),v=std::abs((y+.5f)/128-1);
        pixels[y*256+x]={127,11,21,(unsigned char)(255*ease((std::hypot(u*.82f,v*.82f)-.37f)/.72f))};
    }
    wounds_=LoadTextureFromImage(wound);UnloadImage(wound);SetTextureFilter(wounds_,TEXTURE_FILTER_BILINEAR);
}
void RealmView::Reset(){
    for(auto& canopy:canopies_)canopy.clear();
    for(auto& ranges:landRanges_)ranges.clear();
    for(auto& field:oreGlow_)field.Clear();
    dropGlow_.Clear();dropGlowSources_.clear();
    weather_.Reset();ClearMapCache();ClearScenery();if(miningMesh_.vaoId)UnloadMesh(miningMesh_);miningMesh_={};shaking_.reset();chips_.clear();++rayRevision_;flowAge_=-1;waterBends_={};for(auto& group:vegetation_)for(auto& list:group)list.clear();for(auto* array:{&land_,&water_,&glass_})for(auto& m:*array){if(m.vaoId)UnloadMesh(m);m={};}}
void RealmView::Release(){Reset();if(frame_.id)UnloadRenderTexture(frame_);frame_={};if(!atlas_.id)return;
    for(auto& card:leafCards_)for(auto& mesh:card.species)UnloadMesh(mesh);
    leafCards_.clear();
    for(auto& mesh:leafCubes_){UnloadMesh(mesh);mesh={};}
    UnloadShader(weatherShader_);
    if(mapBackdrop_.id)UnloadRenderTexture(mapBackdrop_);mapBackdrop_={};if(mapResolve_.id)UnloadRenderTexture(mapResolve_);mapResolve_={};UnloadTexture(flowMap_);footsteps_.Release();if(arm_.vaoId)UnloadMesh(arm_);for(auto m:held_)if(m.vaoId)UnloadMesh(m);if(tumbleweedMesh_.vaoId)UnloadMesh(tumbleweedMesh_);
    MemFree(handMaterial_.maps);UnloadShader(handShader_);
    system_.Release();UnloadTexture(starlight_);UnloadTexture(wounds_);UnloadTexture(gearIcons_);UnloadTexture(atlas_);atlas_={};MemFree(terrain_.maps);UnloadShader(cosmic_);}
int RealmView::Build(VoxelWorld& w,int budget){
    budget=std::max(budget,int(w.felledChunks.size()));
    for(int i=0;i<budget&&(!w.dirty.empty()||!w.waterDirty.empty());++i){
        bool wet=w.dirty.empty();auto& set=wet?w.waterDirty:w.dirty;int ch=*set.begin();
        if(!wet){
            if(!w.lightingDirty.empty())ch=*w.lightingDirty.begin();
            if(shaking_)for(int candidate:w.dirty){
                auto origin=w.ChunkOrigin(candidate);
                if(shaking_->x>=origin.x&&shaking_->x<origin.x+Chunk&&shaking_->z>=origin.z&&shaking_->z<origin.z+Chunk){ch=candidate;break;}
            }
        }
        if(!wet&&!w.felledChunks.empty()){ch=*w.felledChunks.begin();w.felledChunks.erase(ch);}
        set.erase(ch);if(!wet)w.lightingDirty.erase(ch);auto& m=(wet?water_:land_)[ch];
        if(wet)waterOrigins_[ch]=w.ChunkOrigin(ch);
        if(!wet){
            ++rayRevision_;
            if(m.vaoId&&meshOrigins_[ch]!=w.ChunkOrigin(ch)&&farChunks_>0){
                auto old=meshOrigins_[ch];auto& patch=distant_[{old.x/Chunk,old.z/Chunk}];
                if(patch.mesh.vaoId)UnloadMesh(patch.mesh);if(patch.water.vaoId)UnloadMesh(patch.water);if(patch.glass.vaoId)UnloadMesh(patch.glass);
                patch.oreGlow.Clear();patch={};patch.oreGlow=oreGlow_[ch];oreGlow_[ch]={};patch.bounds=landBounds_[ch];patch.bounds.max.y+=2;patch.mesh=m;m={};patch.glass=glass_[ch];glass_[ch]={};
                patch.lightVersion=meshLightVersions_[ch];
                patch.plants=std::move(vegetation_[ch]);
                patch.canopy=std::move(canopies_[ch]);
                patch.ranges=std::move(landRanges_[ch]);
                if(waterOrigins_[ch]==old){patch.water=water_[ch];water_[ch]={};patch.surfaceAreas=std::move(surfaceAreas_[ch]);}
            }
            if(!m.vaoId||meshOrigins_[ch]!=w.ChunkOrigin(ch)){++residentRevision_;meshOrigins_[ch]=w.ChunkOrigin(ch);}
        }
        if(m.vaoId)UnloadMesh(m);
        if(wet){
            surfaceAreas_[ch].clear();
            m=waterGeometry(w,ch,&surfaceAreas_[ch]).Upload();
        }
        else{
            const Cell o=w.ChunkOrigin(ch);
            meshLightVersions_[ch]=w.LightVersion({o.x/Chunk,o.z/Chunk});
            const bool target=shaking_&&shaking_->x>=o.x&&shaking_->x<o.x+Chunk&&shaking_->z>=o.z&&shaking_->z<o.z+Chunk;
            Batch moving,glass;MineralGlowField mineralLight;
            auto land=landGeometry(w,ch,glass,mineralLight,canopies_[ch],vegetation_[ch],treeParts_,cacti_,desert_,shaking_,nullptr,target?&moving:nullptr);
            landRanges_[ch]=land.SurfaceRanges();m=land.Upload();
            if(glass_[ch].vaoId)UnloadMesh(glass_[ch]);
            glass_[ch]=glass.Upload();oreGlow_[ch].Upload(mineralLight);
            if(target){
                if(miningMesh_.vaoId)UnloadMesh(miningMesh_);
                miningMesh_=moving.Upload();
            }
        }
        if(m.vertexCount)(wet?waterBounds_:landBounds_)[ch]=GetMeshBoundingBox(m);
    }return int(w.dirty.size()+w.waterDirty.size());
}
void RealmView::MiningPose(VoxelWorld& w,std::optional<Cell> cell,float phase){
    if(cell!=shaking_){
        for(int i=0;i<Grid*Grid;++i){
            auto origin=w.ChunkOrigin(i);
            auto in=[&](std::optional<Cell> c){return c&&c->x>=origin.x-1&&c->x<=origin.x+Chunk&&c->z>=origin.z-1&&c->z<=origin.z+Chunk;};
            if(in(cell)||in(shaking_))w.dirty.insert(i);
        }
        if(miningMesh_.vaoId)UnloadMesh(miningMesh_);
        miningMesh_={};
    }
    shaking_=cell;strikePhase_=phase;
}
void RealmView::BeginFrame(Rectangle view,const GraphicsSettings& graphics){
    int scale=GraphicsSettings::ScalePercent[std::clamp(graphics.renderScale,0,4)];
    int w=std::max(1,int(view.width*scale*.01f)),h=std::max(1,int(view.height*scale*.01f));
    if(w!=width_||h!=height_){if(frame_.id)UnloadRenderTexture(frame_);frame_=LoadRenderTexture(w,h);width_=w;height_=h;SetTextureFilter(frame_.texture,TEXTURE_FILTER_BILINEAR);}
    BeginTextureMode(frame_);ClearBackground(BLACK);
}
void RealmView::Present(Rectangle view){EndTextureMode();BeginDrawing();ClearBackground(BLACK);DrawTexturePro(frame_.texture,{0,0,float(width_),-float(height_)},view,{},0,WHITE);}
Camera3D RealmView::Camera(const Traveler& p) const{
    Vector3 eye{p.x,p.y+p.Eye(),p.z},dir{std::sin(p.yaw)*std::cos(p.pitch),std::sin(p.pitch),-std::cos(p.yaw)*std::cos(p.pitch)};
    return {eye,Vector3Add(eye,dir),{0,1,0},67,CAMERA_PERSPECTIVE};
}
void RealmView::EnterView(float yaw){
    footsteps_.Reset();third_=orbiting_=false;distance_=orbitYaw_=orbitPitch_=poseTime_=0;bodyYaw_=yaw;
    chaseEye_=-1;releaseTime_=0;placedSlot_=-1;placedItem_=Block::Air;
}
void RealmView::Look(Traveler& p,Vector2 delta,bool change,bool orbit,float dt){
    if(change)third_=!third_;
    orbiting_=third_&&orbit;
    if(orbiting_){
        orbitYaw_=std::remainder(orbitYaw_+delta.x,2*PI);
        orbitPitch_=std::clamp(orbitPitch_+delta.y,-1.42f-p.pitch,1.42f-p.pitch);
    }else{
        p.yaw=std::remainder(p.yaw+delta.x,2*PI);
        p.pitch=std::clamp(p.pitch+delta.y,-1.48f,1.48f);
        float spring=std::exp(-8.f*dt);orbitYaw_*=spring;orbitPitch_*=spring;
    }
    distance_=std::lerp(distance_,third_?3.65f:0.f,1.f-std::exp(-8.8f*dt));
    if(distance_<.015f)distance_=0;
}
Camera3D RealmView::Follow(const VoxelWorld& w) const{
    const auto& p=w.player;auto cam=Camera(p);
    if(distance_<=0)return cam;
    float yaw=p.yaw+orbitYaw_,pitch=std::clamp(p.pitch+orbitPitch_-.09f*distance_/3.65f,-1.49f,1.49f);
    Vector3 dir{std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
    Vector3 anchor=cam.position;
    if(chaseEye_>=0){
        anchor.y+=std::min(1.f,distance_)*(chaseEye_-p.Eye());
        if(IsSolid(w.Get(int(std::floor(anchor.x)),int(std::floor(anchor.y)),int(std::floor(anchor.z)))))anchor=cam.position;
    }
    cam.position=anchor;
    for(float t=.06f;t<=distance_+.059f;t+=.06f){
        auto pos=Vector3Subtract(anchor,Vector3Scale(dir,std::min(t,distance_)));
        bool blocked=false;
        for(float dx:{-.105f,.105f})for(float dy:{-.105f,.105f})for(float dz:{-.105f,.105f}){
            int x=int(std::floor(pos.x+dx)),y=int(std::floor(pos.y+dy)),z=int(std::floor(pos.z+dz));
            if(!VoxelWorld::Inside(x,y,z)||IsSolid(w.Get(x,y,z)))blocked=true;
        }
        if(blocked)break;
        cam.position=pos;
    }
    cam.target=Vector3Add(cam.position,dir);return cam;
}
void RealmView::StepTraveler(TitleScene& renderer,const VoxelWorld& w,const PlayerMotion& motion,const MoveInput& input,
                             BlockGesture gesture,Block usedItem,float dt){
    const auto& p=w.player;
    const float speed=motion.speed;
    chaseEye_=chaseEye_<0?p.Eye():std::lerp(chaseEye_,p.Eye(),1.f-std::exp(-10.f*dt));
    const float limit=(speed>.3f?65.f:62.f)*DEG2RAD;
    float gap=std::remainder(p.yaw-bodyYaw_,2*PI);
    bodyYaw_+=gap-std::clamp(gap,-limit,limit);
    if(speed>.3f){
        float offset=std::clamp(std::atan2(input.side,std::abs(input.forward)),-limit,limit);
        if(input.forward<-.1f)offset=-offset;
        bodyYaw_+=std::remainder(p.yaw+offset-bodyYaw_,2*PI)*(1.f-std::exp(-9.f*dt));
    }
    bodyYaw_=std::remainder(bodyYaw_,2*PI);poseTime_+=dt;
    const char* clip="Idle";
    if(p.flying)clip=speed>.45f?"Fly":"FlyIdle";
    else if(motion.Swimming()!=WaterMotion::Dry){
        switch(motion.Swimming()){
            case WaterMotion::Dive: clip="DiveDown";break;
            case WaterMotion::Fast: clip="SwimFast";break;
            case WaterMotion::Slow: clip="SwimSlow";break;
            default: clip="TreadWater";break;
        }
    }else if(p.stance==Stance::Crouching)clip=speed>.3f?"CrouchWalk":"Crouch";
    else if(!motion.Grounded()&&!PlayerMotion::Underwater(w,p.x,p.y+.09f,p.z)&&!PlayerMotion::InLava(w,p.x,p.y+.09f,p.z))clip="Jump";
    else if(speed>4.65f)clip=input.forward<-.1f?"RunBackward":"RunForward";
    else if(speed>.35f)clip=input.forward<-.1f?"WalkBackward":"WalkForward";
    releaseTime_=std::max(0.f,releaseTime_-dt);
    if(gesture!=BlockGesture::None){
        releaseTime_=gesture==BlockGesture::Place?.17f:0;
        placedItem_=usedItem;placedSlot_=p.selected;
    }
    renderer.PoseTraveler(clip,gesture,poseTime_,dt,bodyYaw_,std::remainder(p.yaw-bodyYaw_,2*PI),p.pitch,HasItemTag(p.belt[p.selected].type,ItemTag::LightSource));
    for(auto& chip:chips_)chip.age+=dt;
    std::erase_if(chips_,[](const auto& chip){return chip.age>.48f;});
    footsteps_.Step(w,renderer.FeetOnGround({p.x,p.y,p.z},bodyYaw_),speed,motion.Grounded(),dt);
}

namespace {
bool shaped(Block type){
    return MineralIndex(type)>=0||IsStair(type)||IsSlab(type)||IsCactus(type)||IsTorch(type)||IsPlant(type)||IsCanopy(type)||TreePart(type)||IsTrunk(type);
}
Matrix blockPose(const VoxelWorld& world,Cell cell,Block type){
    auto at=MatrixTranslate(float(cell.x),float(cell.y),float(cell.z));
    if(MineralIndex(type)>=0){
        auto centered=MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),mineralFrame(world.recipe.seed,cell).rotation);
        return MatrixMultiply(centered,MatrixTranslate(cell.x+.5f,cell.y+.5f,cell.z+.5f));
    }
    if(IsCanopy(type))return MatrixMultiply(canopyRotation(cell),MatrixTranslate(cell.x+.5f,float(cell.y),cell.z+.5f));
    if(!IsPlant(type))return at;
    auto hash=Hash(cell.x,cell.z,uint32_t(world.recipe.seed));
    auto shape=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),plantShape(type,hash));
    return MatrixMultiply(shape,MatrixTranslate(cell.x+.5f,float(cell.y),cell.z+.5f));
}
}
void RealmView::BuildOutline(Block type){
    if(!shaped(type))return;
    outlines_[int(type)].clear();
    const auto& mesh=held_[int(type)];
    using Key=std::array<int,3>;
    auto key=[](Vector3 v)->Key{return {int(std::round(v.x*4096)),int(std::round(v.y*4096)),int(std::round(v.z*4096))};};
    std::map<std::pair<Key,Key>,OutlineEdge> edges;
    for(int i=0;i<mesh.vertexCount;i+=3){
        Vector3 p[3];
        for(int j=0;j<3;++j){const float* v=mesh.vertices+3*(i+j);p[j]={v[0],v[1],v[2]};}
        int face=-1;
        if(MineralIndex(type)>=0){
            auto uv=mesh.texcoords+2*i;
            int tile=int(uv[0]*4)+4*int(uv[1]*32);
            if(tile>=70)face=mineralFace(Vector3Subtract(Vector3Scale(Vector3Add(Vector3Add(p[0],p[1]),p[2]),1.f/3.f),{.5f,.5f,.5f}));
        }
        auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1],p[0]),Vector3Subtract(p[2],p[0])));
        for(int j=0;j<3;++j){
            auto a=p[j],b=p[(j+1)%3];auto ka=key(a),kb=key(b);
            if(kb<ka)std::swap(ka,kb);
            auto [it,added]=edges.try_emplace({ka,kb},OutlineEdge{a,b,n,n,true,face});
            if(!added){it->second.other=n;it->second.boundary=false;}
        }
    }
    for(auto& [endpoints,edge]:edges)
        if(edge.boundary||Vector3DotProduct(edge.normal,edge.other)<.999f)outlines_[int(type)].push_back(edge);
}
void RealmView::DrawSelection(const VoxelWorld& w,const Camera3D& camera,Cell cell)const{
    const auto type=w.Get(cell.x,cell.y,cell.z);
    const Color ink{238,209,150,189};
    if(!shaped(type)){DrawCubeWires({cell.x+.5f,cell.y+.5f,cell.z+.5f},1.004f,1.004f,1.004f,ink);return;}
    const Matrix pose=blockPose(w,cell,type);
    const auto eye=Vector3Transform(camera.position,MatrixInvert(pose));
    std::array<Vector3,6> shifts{};
    if(MineralIndex(type)>=0)for(int f=0;f<6;++f)shifts[f]=mineralOffset(w.recipe.seed,cell,f);
    for(const auto& edge:outlines_[int(type)]){
        Vector3 shift=edge.face<0?Vector3{}:shifts[edge.face];
        auto view=Vector3Subtract(eye,Vector3Add(edge.a,shift));
        if(!edge.boundary&&((Vector3DotProduct(edge.normal,view)>0)==(Vector3DotProduct(edge.other,view)>0)))continue;
        auto a=Vector3Transform(Vector3Add(edge.a,shift),pose),b=Vector3Transform(Vector3Add(edge.b,shift),pose);
        a=Vector3MoveTowards(a,camera.position,.009f);b=Vector3MoveTowards(b,camera.position,.009f);
        DrawLine3D(a,b,ink);
    }
}
std::optional<Aim> RealmView::Target(const VoxelWorld& w,bool liquids) const {
    const auto c=Camera(w.player);
    Ray ray{c.position,Vector3Normalize(Vector3Subtract(c.target,c.position))};
    float nearest=6.f;
    std::optional<Aim> aim;
    std::set<VoxelWorld::KeyType> checked;
    Cell last{0,Ceiling+2,0};
    for(float t=0;t<nearest+.06f;t+=.04f){
        auto pt=Vector3Add(ray.position,Vector3Scale(ray.direction,t));
        Cell base{int(std::floor(pt.x)),int(std::floor(pt.y)),int(std::floor(pt.z))};
        if(base==last)continue;
        last=base;
        for(int dz=-1;dz<=1;++dz)for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
            Cell q{base.x+dx,base.y+dy,base.z+dz};
            if(!VoxelWorld::Inside(q.x,q.y,q.z)||!checked.insert(VoxelWorld::Key(q.x,q.y,q.z)).second)continue;
            Block b=w.Get(q.x,q.y,q.z);
            if(liquids){
                float height=b==TerrainLava?w.LavaHeight(q):w.WaterHeight(q.x,q.y,q.z);
                if(height>0){
                    Vector3 base{float(q.x),float(q.y),float(q.z)};
                    auto surface=GetRayCollisionBox(ray,{base,Vector3Add(base,{1,height,1})});
                    if(surface.hit&&surface.distance<nearest){
                        auto n=surface.normal;
                        aim=Aim{q,{q.x+int(n.x),q.y+int(n.y),q.z+int(n.z)},-1,height};
                        nearest=surface.distance;
                    }
                }
            }
            if(b==Block::Air||b==Block::Water||b==TerrainLava)continue;
            Matrix pose=blockPose(w,q,b);
            auto inv=MatrixInvert(pose);
            Ray local{Vector3Transform(ray.position,inv),{}};
            local.direction=Vector3Normalize(Vector3Subtract(Vector3Transform(Vector3Add(ray.position,ray.direction),inv),local.position));
            auto bounds=itemBounds_[int(b)];
            int mineral=MineralIndex(b);
            if(mineral>=0){bounds.min=Vector3SubtractValue(bounds.min,.18f);bounds.max=Vector3AddValue(bounds.max,.18f);}
            auto hit=GetRayCollisionBox(local,bounds);
            if(!hit.hit)continue;
            if(mineral>=0){
                hit=GetRayCollisionBox(local,{{0,0,0},{1,1,1}});
                float closest=hit.hit?hit.distance:nearest;
                for(int f=0;f<6;++f){
                    auto shift=Vector3Add(mineralOffset(w.recipe.seed,q,f),{.5f,0,.5f});
                    Ray oreRay{Vector3Subtract(local.position,shift),local.direction};
                    for(const auto& tri:miningAssets().faces[mineral][f]){
                        auto& v=tri.vertices;
                        auto facet=GetRayCollisionTriangle(oreRay,v[0].position,v[1].position,v[2].position);
                        if(facet.hit&&facet.distance<closest){
                            closest=facet.distance;hit=facet;auto d=outward[f];hit.normal={float(d.x),float(d.y),float(d.z)};
                        }
                    }
                }
                if(hit.hit){
                    hit.point=Vector3Add(ray.position,Vector3Scale(ray.direction,closest));
                    hit.normal=Vector3RotateByQuaternion(hit.normal,QuaternionFromMatrix(mineralFrame(w.recipe.seed,q).rotation));
                }
            }else if(shaped(b)){
                hit=GetRayCollisionMesh(ray,held_[int(b)],pose);
            }else hit.point=Vector3Transform(hit.point,pose);
            if(!hit.hit)continue;
            float distance=Vector3Distance(ray.position,hit.point);
            if(distance>=nearest)continue;
            Cell adjacent=q;
            auto n=hit.normal;
            if(std::abs(n.y)>=std::max(std::abs(n.x),std::abs(n.z)))adjacent.y+=n.y>0?1:-1;
            else if(std::abs(n.x)>std::abs(n.z))adjacent.x+=n.x>0?1:-1;
            else adjacent.z+=n.z>0?1:-1;
            nearest=distance;aim=Aim{q,adjacent,-1,std::clamp(hit.point.y-q.y,0.f,1.f)};
        }
    }
    for(const auto& bush:w.Tumbleweeds()){
        Vector3 center{bush.x,bush.y+.4f,bush.z};
        if(Vector3DistanceSqr(ray.position,center)>43.f)continue;
        auto hit=GetRayCollisionSphere(ray,center,.41f);
        if(hit.hit&&hit.distance<nearest){
            nearest=hit.distance;aim=Aim{{int(std::floor(bush.x)),int(std::floor(bush.y)),int(std::floor(bush.z))},{},bush.home};
        }
    }
    return aim;
}
namespace {
struct Frustum {
    std::array<Vector4,6> planes;
    explicit Frustum(Matrix m){
        Vector4 x{m.m0,m.m4,m.m8,m.m12},y{m.m1,m.m5,m.m9,m.m13},z{m.m2,m.m6,m.m10,m.m14},w{m.m3,m.m7,m.m11,m.m15};
        int i=0;
        for(Vector4 axis:{x,y,z})for(float sign:{-1.f,1.f}){
            Vector4 p{w.x+sign*axis.x,w.y+sign*axis.y,w.z+sign*axis.z,w.w+sign*axis.w};
            float scale=1.f/std::max(1e-12f,Vector3Length({p.x,p.y,p.z}));
            planes[i++]={p.x*scale,p.y*scale,p.z*scale,p.w*scale};
        }
    }
    bool intersects(Vector3 center,float radius)const{
        for(auto p:planes)if(p.x*center.x+p.y*center.y+p.z*center.z+p.w < -radius)return false;
        return true;
    }
    bool contains(const BoundingBox& b)const{
        for(auto p:planes)if(p.x*(p.x>=0?b.min.x:b.max.x)+p.y*(p.y>=0?b.min.y:b.max.y)+p.z*(p.z>=0?b.min.z:b.max.z)+p.w<0)return false;
        return true;
    }
};
bool visible(const BoundingBox& b,const Frustum& frustum,float margin=0){
    for(auto p:frustum.planes)if(p.x*(p.x>=0?b.max.x:b.min.x)+p.y*(p.y>=0?b.max.y:b.min.y)+p.z*(p.z>=0?b.max.z:b.min.z)+p.w < -margin)return false;
    return true;
}
}
struct SceneryGeometry {
    Batch solid,water,glass;
    MineralGlowField oreGlow;
    std::map<float,int> surfaceAreas;
    std::shared_ptr<SurfaceSheet> survey;
    std::array<std::vector<Matrix>,PlantCount> plants;
    std::vector<CanopyCell> canopy;
    std::vector<TerrainRange> ranges;
    std::map<Block,std::vector<Matrix>> trees;
    float low=Ceiling,high=Bottom;
    void Measure(){
        for(auto p:solid.positions){low=std::min(low,p.y);high=std::max(high,p.y);}
        for(auto p:water.positions){low=std::min(low,p.y);high=std::max(high,p.y);}
        for(const auto& [type,poses]:trees)for(const auto& pose:poses)high=std::max(high,pose.m13+2.f);
    }
};
namespace {
std::shared_ptr<SceneryGeometry> bakeScenery(VoxelWorld snapshot){
    auto result=std::make_shared<SceneryGeometry>();
    snapshot.GenerateScenery();
    auto origin=snapshot.ChunkOrigin(0);
    result->survey=std::make_shared<SurfaceSheet>(snapshot.SurveySurface({origin.x/Chunk,origin.z/Chunk}));
    static const std::array<BlockModel,3+TreeLinkCount> unusedModels{};
    std::vector<SceneryProp> props;
    result->solid=landGeometry(snapshot,0,result->glass,result->oreGlow,result->canopy,result->plants,unusedModels,{}, {}, {},&props);
    for(auto [type,p]:props){
        Matrix pose=MatrixTranslate(float(p.x),float(p.y),float(p.z));
        if(TreePart(type)&&!IsTimberJoint(type)&&!ForestBranch(type)){
            int direction=(int(type)-int(Block::BranchE))%4;
            type=Block(int(type)-direction);
            pose=MatrixMultiply(MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixRotateY(direction*PI*.5f)),
                                MatrixTranslate(p.x+.5f,float(p.y),p.z+.5f));
        }
        if(IsSlab(type)&&SlabBase(type)==Block::Grass)instanceTint(pose,snapshot.At(p.x,p.z).habitat,false);
        result->trees[type].push_back(pose);
    }
    result->water=waterGeometry(snapshot,0,&result->surfaceAreas);
    result->ranges=result->solid.SurfaceRanges();
    result->solid.CompactQuads();result->water.CompactQuads();
    result->Measure();return result;
}
void freeGpuMesh(Mesh& m){if(m.vaoId)UnloadMesh(m);m={};}
Mesh sceneryMesh(Batch& batch){
    Mesh mesh{};if(batch.positions.empty())return mesh;
    mesh.vertexCount=int(batch.positions.size());mesh.triangleCount=int(batch.indices.empty()?batch.positions.size():batch.indices.size())/3;
    mesh.indices=static_cast<unsigned short*>(copy(batch.indices));
    mesh.vertices=&batch.positions.front().x;mesh.normals=&batch.normals.front().x;
    mesh.texcoords=&batch.tex.front().x;mesh.colors=&batch.color.front().r;
    mesh.tangents=batch.tangent.empty()?nullptr:&batch.tangent.front().x;
    UploadMesh(&mesh,false);
    mesh.vertices=nullptr;mesh.normals=nullptr;mesh.texcoords=nullptr;mesh.colors=nullptr;mesh.tangents=nullptr;
    return mesh;
}
}
class TerrainBaker {
    using Work=std::packaged_task<std::shared_ptr<SceneryGeometry>()>;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Work> queue_;
    bool stopping_=false;
    std::vector<std::thread> threads_;
    void Run(){
        for(;;){
            Work work;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock,[&]{return stopping_||!queue_.empty();});
                if(stopping_)return;
                work=std::move(queue_.front());queue_.pop_front();
            }
            work();
        }
    }
public:
    TerrainBaker(){
        unsigned count=std::clamp(std::thread::hardware_concurrency()/2,1u,4u);
        for(unsigned i=0;i<count;++i)threads_.emplace_back([this]{Run();});
    }
    ~TerrainBaker(){
        {std::lock_guard lock(mutex_);stopping_=true;}
        wake_.notify_all();
        for(auto& thread:threads_)thread.join();
    }
    auto Submit(VoxelWorld world){
        Work job([w=std::move(world)]()mutable{return bakeScenery(std::move(w));});
        auto future=job.get_future();
        {std::lock_guard lock(mutex_);queue_.emplace_back(std::move(job));}
        wake_.notify_one();return future;
    }
};
void RealmView::ClearScenery(){
    terrainBaker_.reset();retiringScenery_.clear();
    if(terrainFence_)glDeleteSync(terrainFence_);terrainFence_=nullptr;uploadedTerrain_=false;
    sceneryJobs_.clear();sceneryQueue_.clear();sceneryWanted_.clear();
    for(auto& [key,patch]:distant_){freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);freeGpuMesh(patch.glass);patch.oreGlow.Clear();}
    if(fullUploads_)TraceLog(LOG_INFO,"TERRAIN: uploaded %u block chunks; longest commit %.2f ms",fullUploads_,slowestUpload_);
    distant_.clear();fullUploads_=0;slowestUpload_=0;farChunks_=-1;farResidentRevision_=0;
}
void RealmView::UpdateDistance(const VoxelWorld& w,int chunks){
    using Key=VoxelWorld::ChunkPos;
    int cx=int(std::floor(w.player.x/Chunk)),cz=int(std::floor(w.player.z/Chunk));
    if(farChunks_!=chunks||farCenterX_!=cx||farCenterZ_!=cz||farResidentRevision_!=residentRevision_||farLightRevision_!=w.LightRevision()){
        if(farChunks_!=chunks){
            if(farChunks_>0)TraceLog(LOG_INFO,"TERRAIN RANGE: %d chunks, full %u, max commit %.2f ms",farChunks_,fullUploads_,slowestUpload_);
            fullUploads_=0;slowestUpload_=0;
        }
        farCenterX_=cx;farCenterZ_=cz;farChunks_=chunks;farResidentRevision_=residentRevision_;
        farLightRevision_=w.LightRevision();
        std::set<Key> resident;
        for(int i=0;i<Grid*Grid;++i)if(land_[i].vaoId&&meshOrigins_[i]==w.ChunkOrigin(i)){
            auto p=w.ChunkOrigin(i);resident.insert({p.x/Chunk,p.z/Chunk});
        }
        sceneryQueue_.clear();sceneryWanted_.clear();
        for(int dz=-chunks;dz<=chunks;++dz)for(int dx=-chunks;dx<=chunks;++dx){
            Key pos{cx+dx,cz+dz};float dist=std::hypot(float(dx),float(dz));
            if(dist>chunks+.6f||resident.contains(pos))continue;
            auto it=distant_.find(pos);
            sceneryWanted_.insert(pos);
            const auto version=w.LightVersion(pos);
            if(it!=distant_.end()&&it->second.lightVersion==version)continue;
            bool scheduled=std::any_of(sceneryJobs_.begin(),sceneryJobs_.end(),[&](const auto& j){return j.pos==pos&&j.lightVersion==version;});
            if(!scheduled){
                float facing=(dx*std::sin(w.player.yaw)-dz*std::cos(w.player.yaw))/std::max(1.f,dist);
                sceneryQueue_.push_back({pos,dist*(1.4f-.65f*facing)});
            }
        }
        retiringScenery_.clear();
        for(const auto& [pos,patch]:distant_)if(!sceneryWanted_.contains(pos))retiringScenery_.push_back(pos);
        std::sort(sceneryQueue_.begin(),sceneryQueue_.end(),[](const auto& a,const auto& b){return a.priority>b.priority;});
    }
    const double start=GetTime();
    if(terrainFence_&&glClientWaitSync(terrainFence_,0,0)!=GL_TIMEOUT_EXPIRED){
        glDeleteSync(terrainFence_);terrainFence_=nullptr;
    }
    while(!terrainFence_&&!retiringScenery_.empty()&&GetTime()-start<.001){
        auto key=retiringScenery_.back();retiringScenery_.pop_back();auto it=distant_.find(key);
        freeGpuMesh(it->second.mesh);freeGpuMesh(it->second.water);freeGpuMesh(it->second.glass);it->second.oreGlow.Clear();distant_.erase(it);
    }
    for(auto it=sceneryJobs_.begin();!terrainFence_&&it!=sceneryJobs_.end();){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        auto data=it->result.get();auto wanted=sceneryWanted_.find(it->pos);
        if(wanted!=sceneryWanted_.end()&&it->lightVersion==w.LightVersion(it->pos)){
            double at=GetTime();auto& patch=distant_[it->pos];freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);freeGpuMesh(patch.glass);
            patch.oreGlow.Upload(data->oreGlow);patch.glass=sceneryMesh(data->glass);patch.mesh=sceneryMesh(data->solid);patch.water=sceneryMesh(data->water);patch.survey=std::move(data->survey);
            patch.surfaceAreas=std::move(data->surfaceAreas);
            patch.plants=std::move(data->plants);patch.trees=std::move(data->trees);
            patch.canopy=std::move(data->canopy);
            patch.ranges=std::move(data->ranges);
            patch.lightVersion=it->lightVersion;
            int ox=it->pos.first*Chunk,oz=it->pos.second*Chunk;
            float lo=data->low,hi=data->high;
            patch.bounds={{ox-1.f,lo-1,oz-1.f},{float(ox+Chunk+1),std::max(hi+2,w.SeaSurface()),float(oz+Chunk+1)}};
            w.ChartChunk(it->pos);
            uploadedTerrain_=true;++fullUploads_;slowestUpload_=std::max(slowestUpload_,(GetTime()-at)*1000.);
        }
        it=sceneryJobs_.erase(it);if(GetTime()-start>.002)break;
    }
    while(sceneryJobs_.size()<6&&!sceneryQueue_.empty()&&GetTime()-start<.002){
        auto request=sceneryQueue_.back();sceneryQueue_.pop_back();
        if(!terrainBaker_)terrainBaker_=std::make_shared<TerrainBaker>();
        auto snapshot=w.ScenerySnapshot(request.pos);
        sceneryJobs_.push_back({request.pos,w.LightVersion(request.pos),terrainBaker_->Submit(std::move(snapshot))});
    }
}
namespace { Mesh rightArm(const Model& player,int& material); }
void RealmView::Landscape(TitleScene& renderer,const VoxelWorld& w,float time,const GraphicsSettings& settings,bool highlight,Vector4 handMotion,int passage,float age,bool showSelection){
    if(settings.rayShadows&&renderer.Hardware().NeedsGeometry(rayRevision_)){
        std::vector<float> surface;
        for(const auto& mesh:land_)for(int i=0;i<mesh.vertexCount;i+=3){
            int tile=int(mesh.texcoords[i*2]*4)+4*int(mesh.texcoords[i*2+1]*32);
            if(mesh.tangents[i*4+3]<0||(tile>=7&&tile<=11)||tile==23||tile==24||(tile>=26&&tile<=36))continue;
            const float* v=mesh.vertices+i*3;surface.insert(surface.end(),v,v+9);
        }
        renderer.Hardware().Geometry(rayRevision_,surface);
    }
    auto camera=Follow(w);
    auto& p=w.player;Vector3 feet{p.x,p.y,p.z};
    if(passage>0){
        float t=1-ease((age-1.68f)/(genesis::Arrival-1.68f));
        Vector3 away{-std::sin(p.yaw),0,std::cos(p.yaw)};
        Vector3 anchor=Vector3Add(feet,{0,1.04f,0});
        Vector3 wanted=Vector3Add(anchor,Vector3Add(Vector3Scale(away,3.8f),{1.25f,1.32f,.1f}));
        Vector3 safe=anchor;
        for(int i=1;i<=45;++i){auto q=Vector3Lerp(anchor,wanted,i/45.f);
            if(IsSolid(w.Get(int(std::floor(q.x)),int(std::floor(q.y)),int(std::floor(q.z)))))break;safe=q;}
        camera.position=Vector3Lerp(camera.position,safe,t);camera.target=Vector3Lerp(camera.target,anchor,t);
    }else if(passage<0){
        float lift=ease(age/genesis::DeathSky),pull=ease(age/.95f);
        Vector3 start=deathCamera_.position;
        Vector3 end=Vector3Add(feet,{-std::sin(p.yaw+.32f)*3.3f,2.8f,std::cos(p.yaw+.32f)*3.3f});
        camera.position=Vector3Lerp(start,end,pull);camera.position.y+=lift*14.f;
        auto gaze=Vector3Lerp(deathCamera_.target,Vector3Add(feet,{0,.62f,0}),pull);
        gaze=Vector3Lerp(gaze,Vector3Add(camera.position,{.28f,2,-.39f}),ease((age-1.85f)/1.55f));
        camera.target=gaze;
    }
    bool bodyView=settings.bodyView&&passage==0&&distance_<.4f;
    if(bodyView){
        auto offset=Vector3{std::sin(p.yaw)*.23f,.015f,-std::cos(p.yaw)*.23f};
        auto ahead=Vector3Add(camera.position,offset);
        if(!IsSolid(w.Get(int(std::floor(ahead.x)),int(std::floor(ahead.y)),int(std::floor(ahead.z))))){
            camera.position=ahead;camera.target=Vector3Add(camera.target,offset);
        }
    }
    drawCamera_=camera;
    auto direction=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    if(filter_!=settings.textureFilter){
        constexpr int filters[]={TEXTURE_FILTER_POINT,TEXTURE_FILTER_POINT,TEXTURE_FILTER_BILINEAR,TEXTURE_FILTER_TRILINEAR};
        filter_=settings.textureFilter;SetTextureFilter(atlas_,filters[filter_]);
        if(!filter_)rlTextureParameters(atlas_.id,RL_TEXTURE_MIN_FILTER,RL_TEXTURE_FILTER_NEAREST_MIP_LINEAR);
    }
    Vector3 hearth{w.beacon.x+.5f,w.beacon.y+4.05f,w.beacon.z+.5f},light=Vector3Add(hearth,{0,.63f,0});
    Cell pit=w.FirePit();Vector3 camp{pit.x+.5f,pit.y+1.03f,pit.z+.5f};
    const bool shrineFire=w.Get(w.beacon.x,w.beacon.y+3,w.beacon.z)==Block::Shrine;
    bool burning=w.Get(pit.x,pit.y,pit.z)==Block::Flagstone && w.Get(pit.x,pit.y+1,pit.z)==Block::Air && !w.Water(pit.x,pit.y+1,pit.z);
    int waterX=int(std::floor(camera.position.x)),waterZ=int(std::floor(camera.position.z)),waterY=int(std::floor(camera.position.y));
    const bool inLava=PlayerMotion::InLava(w,camera.position.x,camera.position.y,camera.position.z);
    float immersion=0;
    if(PlayerMotion::Underwater(w,camera.position.x,camera.position.y,camera.position.z)){
        while(waterY<Ceiling && w.Water(waterX,waterY+1,waterZ))++waterY;
        immersion=waterY+w.WaterHeight(waterX,waterY,waterZ)-camera.position.y;
    }
    if(time-flowAge_>=.12f||time<flowAge_||flowAge_<0){
        const float elapsed=flowAge_<0?.12f:std::clamp(time-flowAge_,0.f,.20f);
        auto previous=waterBends_;
        Vector2 previousOrigin=flowOrigin_;
        flowAge_=time;flowOrigin_={std::floor(p.x)-17,std::floor(p.z)-17};std::array<Color,35*35> pixels{};
        for(int j=0;j<35;++j)for(int i=0;i<35;++i){
            int x=int(flowOrigin_.x)+i,z=int(flowOrigin_.y)+j;auto c=w.Current(x,w.At(x,z).height+1,z);
            const int oldX=x-int(previousOrigin.x),oldZ=z-int(previousOrigin.y);
            WaterBend bend{};
            if(oldX>=0&&oldX<35&&oldZ>=0&&oldZ<35)bend=previous[oldZ*35+oldX];
            float step=elapsed/4;
            for(int n=0;n<4;++n){
                bend.velocity.x+=((c[0]-bend.offset.x)*30.f-7.f*bend.velocity.x)*step;
                bend.velocity.y+=((c[2]-bend.offset.y)*30.f-7.f*bend.velocity.y)*step;
                bend.offset.x+=bend.velocity.x*step;bend.offset.y+=bend.velocity.y*step;
            }
            waterBends_[j*35+i]=bend;
            auto enc=[](float u){return (unsigned char)std::clamp(128+int(u*28),0,255);};
            pixels[j*35+i]={enc(bend.offset.x),enc(bend.offset.y),128,255};
        }
        UpdateTexture(flowMap_,pixels.data());
    }
    UpdateDistance(w,GraphicsSettings::ViewChunks[settings.viewDistance]);
    const float range=float(GraphicsSettings::ViewChunks[settings.viewDistance]*Chunk);
    auto nearby=[&](int slot){auto o=w.ChunkOrigin(slot);return std::hypot(std::max(0.f,std::abs(p.x-o.x-8.f)-8.f),std::max(0.f,std::abs(p.z-o.z-8.f)-8.f))<=range;};
    for(int i=0;i<Grid*Grid;++i)
        if(nearby(i)&&meshOrigins_[i]==w.ChunkOrigin(i)&&land_[i].vaoId&&!w.dirty.contains(i))w.Chart(i);
    std::vector<MineralGlowSource> droppedSources;
    auto snap=[](float v){return std::round(v*32.f)/32.f;};
    for(const auto& drop:w.drops){
        auto color=DroppedMineralRadiance(drop.kind);
        if(!color||std::hypot(drop.x-p.x,drop.z-p.z)>range+2)continue;
        droppedSources.push_back({snap(drop.x),snap(drop.y+.16f),snap(drop.z),color});
    }
    if(droppedSources!=dropGlowSources_||(!droppedSources.empty()&&dropGlowRevision_!=w.LightRevision())){
        MineralGlowField field;
        for(auto source:droppedSources)field.Stamp(w,source,DropGlowRadius);
        dropGlow_.Upload(field);dropGlowSources_=std::move(droppedSources);dropGlowRevision_=w.LightRevision();
    }
    std::vector<Cell> torchCells;
    for(auto key:w.Torches()){
        Cell q=VoxelWorld::Decode(key);
        if(Vector3DistanceSqr(camera.position,{q.x+.5f,q.y+.5f,q.z+.5f})<(range+1)*(range+1))torchCells.push_back(q);
    }
    std::sort(torchCells.begin(),torchCells.end(),[&](Cell a,Cell b){
        return Vector3DistanceSqr(feet,{a.x+.5f,a.y+.5f,a.z+.5f})<Vector3DistanceSqr(feet,{b.x+.5f,b.y+.5f,b.z+.5f});
    });
    const int torches=std::min<int>(8,int(torchCells.size()));
    TitleScene::LocalLights lights{};
    for(int i=0;i<torches;++i){
        const auto source=Vector3Add(torchWick(w,torchCells[i]),{0,.1f,0});
        lights[i]={source.x,source.y,source.z,8};
    }
    const bool lightEquipped=HasItemTag(p.belt[p.selected].type,ItemTag::LightSource);
    bool carrying=lightEquipped;
    const bool foreground=highlight&&!bodyView&&lightEquipped&&Vector3Distance(camera.position,Camera(p).position)<.42f;
    FirstPersonPose foregroundPose{};
    const bool external=Vector3Distance(camera.position,Camera(p).position)>.77f;
    Matrix heldPose{};
    const bool showHeld=carrying&&(external||bodyView)&&renderer.TravelerGrip(feet,bodyYaw_,heldPose);
    Vector3 heldWick{};
    if(showHeld){
        heldPose=MatrixMultiply(gripShape(TorchItem),heldPose);
        heldWick=Vector3Transform({.5f,.79f,.5f},heldPose);
    }else if(carrying){
        auto right=Vector3Normalize(Vector3CrossProduct(direction,{0,1,0}));
        auto up=Vector3CrossProduct(right,direction);
        auto view=settings.Viewport();
        auto pose=firstPersonPose(p.belt[p.selected].type,view.width/view.height,time,handMotion);
        const float spread=std::tan(camera.fovy*.5f*DEG2RAD)/std::tan(25*DEG2RAD);
        auto world=MatrixInvert(GetCameraMatrix(camera));
        auto wick=Vector3Transform({.5f,.79f,.5f},pose.item);
        auto projected=Vector3Add(Vector3Add(Vector3Scale(right,wick.x*spread),Vector3Scale(up,wick.y*spread)),Vector3Scale(direction,-wick.z));
        float size=.55f;
        for(int i=1;i<=12;++i){
            Vector3 q=Vector3Add(camera.position,Vector3Scale(projected,.55f*i/12));
            if(IsSolid(w.Get(int(std::floor(q.x)),int(std::floor(q.y)),int(std::floor(q.z))))){size=std::max(.06f,(i-1)*.55f/12);break;}
        }
        world=MatrixMultiply(MatrixScale(size*spread,size*spread,size),world);
        foregroundPose={MatrixMultiply(pose.arm,world),MatrixMultiply(pose.item,world)};
        heldWick=Vector3Transform({.5f,.79f,.5f},foregroundPose.item);
    }
    carrying=carrying&&!PlayerMotion::Underwater(w,heldWick.x,heldWick.y,heldWick.z);
    const auto carriedSource=Vector3Add(heldWick,{0,.08f,0});
    Vector4 carried{carriedSource.x,carriedSource.y,carriedSource.z,carrying?8.f:0.f};
    lights[8]=carried;
    ReflectionAreas reflectionWeights;
    bool visibleWater=immersion>0;
    if(immersion<=0){
        auto viewport=settings.Viewport();
        float aspect=viewport.width/viewport.height;
        Frustum clip(MatrixMultiply(GetCameraMatrix(camera),MatrixPerspective(camera.fovy*DEG2RAD,aspect,.01,1000.)));
        auto weigh=[&](const std::map<float,int>& areas,BoundingBox bounds){
            if(!visible(bounds,clip))return;
            visibleWater=true;
            for(auto [height,area]:areas){
                if(height>=camera.position.y)continue;
                bounds.min.y=bounds.max.y=height;
                if(!visible(bounds,clip))continue;
                Vector3 center=Vector3Scale(Vector3Add(bounds.min,bounds.max),.5f);
                auto& mirror=reflectionWeights[height];
                mirror.weight+=.25f*area/(16.f+Vector3DistanceSqr(center,camera.position));
                mirror.CoverFrame();
            }
        };
        for(int i=0;i<Grid*Grid;++i)
            if(nearby(i)&&water_[i].vaoId&&waterOrigins_[i]==w.ChunkOrigin(i))weigh(surfaceAreas_[i],waterBounds_[i]);
        for(const auto& [pos,patch]:distant_){
            auto wanted=sceneryWanted_.find(pos);
            if(wanted!=sceneryWanted_.end()&&patch.water.vaoId)
                weigh(patch.surfaceAreas,patch.bounds);
        }
        weather_.AddReflectionWeights(camera,aspect,reflectionWeights);
    }
    TitleScene::WaterGeometry drawWater;
    if(visibleWater||!reflectionWeights.empty()||weather_.NeedsDepthCopy())drawWater=[&](Shader shader){
        Material mat=terrain_;mat.shader=shader;rlDisableBackfaceCulling();
        Frustum clip(MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection()));
        for(auto& [pos,patch]:distant_){
            auto wanted=sceneryWanted_.find(pos);
            if(wanted!=sceneryWanted_.end()&&patch.water.vaoId&&visible(patch.bounds,clip))DrawMesh(patch.water,mat,MatrixIdentity());
        }
        for(int i=0;i<Grid*Grid;++i)if(nearby(i)&&waterOrigins_[i]==w.ChunkOrigin(i)&&water_[i].vaoId&&visible(waterBounds_[i],clip))DrawMesh(water_[i],mat,MatrixIdentity());
        rlEnableBackfaceCulling();
    };
    std::vector<std::vector<unsigned char>> fallingExposure;
    for(const auto& tree:w.fallingTrees){
        std::unordered_set<VoxelWorld::KeyType> canopy;
        for(size_t i=tree.first;i<tree.cells.size();++i){
            auto [cell,type]=tree.cells[i];
            if(IsCanopy(type)&&tree.Scale(i)>.99f)canopy.insert(VoxelWorld::Key(cell.x,cell.y,cell.z));
        }
        auto& masks=fallingExposure.emplace_back(tree.cells.size()-tree.first);
        for(size_t i=tree.first;i<tree.cells.size();++i){
            auto [cell,type]=tree.cells[i];if(!IsCanopy(type))continue;
            for(int f=0;f<6;++f){
                auto d=outward[f];if(!canopy.contains(VoxelWorld::Key(cell.x+d.x,cell.y+d.y,cell.z+d.z)))masks[i-tree.first]|=1<<f;
            }
        }
    }
    renderer.RenderView(time,settings,camera,Vector3Add(camera.position,Vector3Scale(direction,5.f)),
        Vector3Add(camera.position,Vector3Scale(direction,33.f)),shrineFire?light:Vector3{0,-5000,0},burning?Vector3Add(camp,{0,.5f,0}):Vector3{0,-5000,0},
        [&](Shader shader,TitleScene::Pass pass){
            const bool pointDepth=pass==TitleScene::Pass::PointShadow;
            const bool depth=pass==TitleScene::Pass::Shadow||pointDepth;
            const auto shadowSource=renderer.ShadowSource();
            auto nearSource=[&](Vector3 center,float bound){
                return !pointDepth||Vector3DistanceSqr(center,{shadowSource.x,shadowSource.y,shadowSource.z})<(shadowSource.w+bound)*(shadowSource.w+bound);
            };
            Material mat=terrain_;mat.shader=shader;
            const MineralGlowTexture emptyGlow{};
            unsigned boundGlow=~0u;
            auto bindOre=[&](const MineralGlowTexture& field){
                if(!depth&&boundGlow!=field.texture.id){field.Bind(shader,false);boundGlow=field.texture.id;}
            };
            if(!depth)dropGlow_.Bind(shader,true);
            integer(shader,"tileAtlas",1);integer(shader,"foliage",0);scalar(shader,"windTime",time);
            if(!depth){
                const auto pigment=SeasonPigment(w.SeasonPhase());
                SetShaderValue(shader,GetShaderLocation(shader,"seasonTone"),pigment.data(),SHADER_UNIFORM_VEC3);
                scalar(shader,"springBloom",SpringBloom(w.SeasonPhase()));
                footsteps_.Bind(shader);
                Vector3 none{};integer(shader,"worldSurface",1);integer(shader,"waterSurface",0);
                SetShaderValue(shader,GetShaderLocation(shader,"emission"),&none,SHADER_UNIFORM_VEC3);
                integer(shader,"distantTorchLight",int(torchCells.size())>torches);
                SetShaderValue(shader,GetShaderLocation(shader,"carriedLight"),&carried,SHADER_UNIFORM_VEC4);
                integer(shader,"torchLightCount",torches);
                if(torches)SetShaderValueV(shader,GetShaderLocation(shader,"torchLights"),lights.data(),SHADER_UNIFORM_VEC4,torches);
            }
            const Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
            Frustum clip(vp);
            SetShaderValue(shader,GetShaderLocation(shader,"canopyEye"),&camera.position,SHADER_UNIFORM_VEC3);
            rlDisableBackfaceCulling();
            const Matrix identity=MatrixIdentity();
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MVP],vp);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MODEL],identity);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_NORMAL],identity);
            const Vector4 white{1,1,1,1};
            SetShaderValue(shader,shader.locs[SHADER_LOC_COLOR_DIFFUSE],&white,SHADER_UNIFORM_VEC4);
            integer(shader,"texture0",0);
            rlActiveTextureSlot(0);rlEnableTexture(atlas_.id);
            std::vector<GLint> starts;
            std::vector<GLsizei> counts;
            std::vector<const void*> offsets;
            auto drawSurface=[&](const Mesh& mesh,const BoundingBox& bounds,const std::vector<TerrainRange>& ranges){
                starts.clear();counts.clear();
                if(ranges.empty()||clip.contains(bounds)){
                    starts.push_back(0);counts.push_back(mesh.triangleCount*3);
                }else for(const auto& r:ranges)if(visible(r.bounds,clip)){
                    if(!starts.empty()&&starts.back()+counts.back()==r.first)counts.back()+=r.count;
                    else {starts.push_back(r.first);counts.push_back(r.count);}
                }
                if(starts.empty())return;
                rlEnableShader(shader.id);rlEnableVertexArray(mesh.vaoId);
                if(mesh.indices){
                    offsets.clear();
                    for(int first:starts)offsets.push_back(reinterpret_cast<const void*>(size_t(first)*sizeof(unsigned short)));
                    glMultiDrawElements(GL_TRIANGLES,counts.data(),GL_UNSIGNED_SHORT,offsets.data(),GLsizei(counts.size()));
                }else glMultiDrawArrays(GL_TRIANGLES,starts.data(),counts.data(),GLsizei(counts.size()));
            };
            std::vector<const DistantPatch*> visibleScenery;
            struct SurfaceDraw {const Mesh* mesh;const BoundingBox* bounds;const std::vector<TerrainRange>* ranges;const MineralGlowTexture* glow;float distance;};
            std::vector<SurfaceDraw> surfaces;
            const auto forward=clip.planes.back();
            auto queueSurface=[&](const Mesh& mesh,const BoundingBox& bounds,const std::vector<TerrainRange>& ranges,const MineralGlowTexture& glow){
                auto c=Vector3Scale(Vector3Add(bounds.min,bounds.max),.5f);
                surfaces.push_back({&mesh,&bounds,&ranges,&glow,c.x*forward.x+c.y*forward.y+c.z*forward.z});
            };
            for(auto& [pos,patch]:distant_){
                auto wanted=sceneryWanted_.find(pos);
                if(wanted==sceneryWanted_.end()||!visible(patch.bounds,clip,leafExtent_+2.f))continue;
                if(patch.mesh.vaoId)queueSurface(patch.mesh,patch.bounds,patch.ranges,patch.oreGlow);
                visibleScenery.push_back(&patch);

            }
            for(int i=0;i<Grid*Grid;++i)if(nearby(i)&&meshOrigins_[i]==w.ChunkOrigin(i)&&land_[i].vaoId&&visible(landBounds_[i],clip)){
                queueSurface(land_[i],landBounds_[i],landRanges_[i],oreGlow_[i]);

            }
            std::sort(surfaces.begin(),surfaces.end(),[](auto a,auto b){return a.distance<b.distance;});
            for(const auto& surface:surfaces){
                bindOre(*surface.glow);drawSurface(*surface.mesh,*surface.bounds,*surface.ranges);
            }
            rlDisableVertexArray();rlActiveTextureSlot(0);rlDisableTexture();rlDisableShader();
            bindOre(emptyGlow);
            for(auto q:torchCells){
                Vector3 center{q.x+.5f,q.y+.5f,q.z+.5f};
                if(!clip.intersects(center,1)||!nearSource(center,1))continue;
                if(shaking_&&q==*shaking_)continue;
                DrawMesh(held_[int(w.Get(q.x,q.y,q.z))],mat,MatrixTranslate(float(q.x),float(q.y),float(q.z)));
            }
            for(const auto& bush:w.Tumbleweeds()){
                Vector3 center{bush.x,bush.y+.4f,bush.z};
                if(Vector3DistanceSqr(center,camera.position)<90.f*90.f&&clip.intersects(center,1.f)&&nearSource(center,1.f))
                    DrawMesh(tumbleweedMesh_,mat,tumbleweedPose(bush));
            }
            for(const auto& b:w.debris){
                if(!clip.intersects({b.x,b.y,b.z},2)||!nearSource({b.x,b.y,b.z},1)||std::hypot(b.x-p.x,b.z-p.z)>range+3)continue;
                auto spin=MatrixRotateXYZ({b.age*1.8f,b.age*2.5f,b.age*.65f});
                auto pose=MatrixMultiply(MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),spin),MatrixTranslate(b.x,b.y,b.z));
                DrawMesh(held_[int(b.type)],mat,pose);
            }
            for(const auto& d:w.drops){
                if(!clip.intersects({d.x,d.y,d.z},1)||!nearSource({d.x,d.y,d.z},1))continue;
                if(std::hypot(d.x-p.x,d.z-p.z)>range+2)continue;
                float bob=.028f*std::sin(d.age*2.8f);
                auto local=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixScale(.29f,.29f,.29f));
                auto at=MatrixMultiply(MatrixRotateY(d.age*.85f),MatrixTranslate(d.x,d.y+.043f+bob,d.z));
                DrawMesh(held_[int(d.kind)],mat,MatrixMultiply(local,at));
            }
            if(shaking_){Cell s=*shaking_;Block b=w.Get(s.x,s.y,s.z);
                if(b!=Block::Air){
                    auto pose=impactClip_[std::clamp(int(strikePhase_*24),0,24)];
                    Matrix spin=MatrixRotateXYZ({pose.z,0,-pose.w});
                    auto local=MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),spin);
                    if(IsPlant(b)){
                        auto plant=plantShape(b,Hash(s.x,s.z,uint32_t(w.recipe.seed)));
                        local=MatrixMultiply(MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),plant),MatrixMultiply(spin,MatrixTranslate(0,-.5f,0)));
                    }
                    auto at=MatrixTranslate(s.x+.5f+pose.x,s.y+.5f+pose.y,s.z+.5f);
                    for(int i=0;i<Grid*Grid;++i){
                        auto o=meshOrigins_[i];
                        if(s.x>=o.x&&s.x<o.x+Chunk&&s.z>=o.z&&s.z<o.z+Chunk){bindOre(oreGlow_[i]);break;}
                    }
                    DrawMesh(miningMesh_.vaoId?miningMesh_:held_[int(b)],mat,MatrixMultiply(local,at));
                }
            }
            bindOre(emptyGlow);
            PlantInstances visiblePlants;
            std::vector<std::array<std::vector<Matrix>,5>> cardInstances(leafCards_.size());
            auto addCanopy=[&](const std::vector<CanopyCell>& cells,BoundingBox bounds){
                if(cells.empty()||!CheckCollisionBoxSphere(bounds,camera.position,canopyDetailMax+leafExtent_))return;
                for(const auto& leaf:cells){
                    auto cell=leaf.pos;Vector3 center{cell.x+.5f,cell.y+.5f,cell.z+.5f};
                    if(Vector3DistanceSqr(center,camera.position)>=leaf.detailRadius*leaf.detailRadius||
                       !clip.intersects(center,leafExtent_*1.733f)||!nearSource(center,leafExtent_*1.733f))continue;
                    auto pose=MatrixMultiply(canopyRotation(cell),MatrixTranslate(center.x,float(cell.y),center.z));
                    pose.m3=leaf.tint.r/255.f;pose.m7=leaf.tint.g/255.f;pose.m11=leaf.tint.b/255.f;
                    auto species=canopySpeciesIndex(leaf.type);
                    for(size_t j=0;j<leafCards_.size();++j)
                        if(leaf.exposed==63||(leafCards_[j].sides[leaf.turn]&leaf.exposed))cardInstances[j][species].push_back(pose);
                }
            };
            auto addInstances=[&](auto& out,const auto& poses,Block type){
                const auto& b=itemBounds_[int(type)];
                Vector3 extent{std::max(std::abs(b.min.x),std::abs(b.max.x)),std::max(std::abs(b.min.y),std::abs(b.max.y)),std::max(std::abs(b.min.z),std::abs(b.max.z))};
                float radius=Vector3Length(extent)+.9f;
                for(const auto& pose:poses){
                    Vector3 at{pose.m12,pose.m13,pose.m14};
                    if(clip.intersects(at,radius)&&nearSource(at,radius))out.push_back(pose);
                }
            };
            for(int i=0;i<Grid*Grid;++i){
                auto bounds=landBounds_[i];bounds.max.y+=2.f;
                if(!nearby(i)||meshOrigins_[i]!=w.ChunkOrigin(i)||!land_[i].vaoId||!visible(bounds,clip,leafExtent_+1.f))continue;
                addCanopy(canopies_[i],bounds);
                for(int kind=0;kind<PlantCount;++kind){
                    addInstances(visiblePlants[kind],vegetation_[i][kind],PlantBlock(kind));
                }
            }
            std::map<Block,std::vector<Matrix>> visibleTrees;
            std::array<std::vector<Matrix>,5> fallingCubes;
            for(size_t t=0;t<w.fallingTrees.size();++t){
                const auto& tree=w.fallingTrees[t];
                Matrix rotation=MatrixRotate({tree.dz,0,-tree.dx},tree.angle);
                for(size_t i=tree.first;i<tree.cells.size();++i){
                    auto [cell,type]=tree.cells[i];auto at=tree.Center(cell);Vector3 center{at[0],at[1],at[2]};
                    if(!clip.intersects(center,std::max(2.f,leafExtent_*1.733f))||!nearSource(center,2)||std::hypot(center.x-p.x,center.z-p.z)>range+3)continue;
                    float size=tree.Scale(i);
                    Matrix local=MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),MatrixScale(size,size,size));
                    const bool canopy=IsCanopy(type);
                    const auto variation=Hash(cell.x,cell.z,uint32_t(cell.y));
                    const float radius=canopyRadius(variation);
                    const auto mask=fallingExposure[t][i-tree.first];
                    bool detailed=canopy&&mask&&Vector3DistanceSqr(center,camera.position)<radius*radius;
                    if(detailed)local=MatrixMultiply(MatrixMultiply(canopyRotation(cell),MatrixTranslate(0,-.5f,0)),MatrixScale(size,size,size));
                    Matrix pose=MatrixMultiply(MatrixMultiply(local,rotation),MatrixTranslate(center.x,center.y,center.z));
                    if(!canopy){visibleTrees[type].push_back(pose);continue;}
                    if(type==ForestPiece(TreeSpecies::Cherry,1))pose.m3=pose.m7=pose.m11=1;
                    else instanceTint(pose,w.At(cell.x,cell.z).habitat,true);
                    const auto species=canopySpeciesIndex(type);
                    if(detailed){
                        for(size_t j=0;j<leafCards_.size();++j)if(mask==63||(mask&leafCards_[j].sides[variation&15]))
                            cardInstances[j][species].push_back(pose);
                    }else if(mask||Vector3DistanceSqr(center,camera.position)<radius*radius)fallingCubes[species].push_back(pose);
                }
            }
            for(const auto* patch:visibleScenery){
                addCanopy(patch->canopy,patch->bounds);
                Vector3 center=Vector3Scale(Vector3Add(patch->bounds.min,patch->bounds.max),.5f);
                const bool showGrass=std::hypot(center.x-camera.position.x,center.z-camera.position.z)<128.f;
                if(showGrass)for(int kind=0;kind<PlantCount;++kind){
                    addInstances(visiblePlants[kind],patch->plants[kind],PlantBlock(kind));
                }
                for(const auto& [type,items]:patch->trees)addInstances(visibleTrees[type],items,type);
            }
            integer(shader,"instancedPlants",1);
            Vector3 traveler{p.x,p.y,p.z};
            SetShaderValue(shader,GetShaderLocation(shader,"traveler"),&traveler,SHADER_UNIFORM_VEC3);
            SetShaderValue(shader,GetShaderLocation(shader,"flowOrigin"),&flowOrigin_,SHADER_UNIFORM_VEC2);
            integer(shader,"flowMap",11);rlActiveTextureSlot(11);rlEnableTexture(flowMap_.id);rlActiveTextureSlot(0);
            int locs[RL_MAX_SHADER_LOCATIONS];std::copy_n(shader.locs,RL_MAX_SHADER_LOCATIONS,locs);
            Material instanced=mat;instanced.shader.locs=locs;locs[SHADER_LOC_MATRIX_MODEL]=8;
            for(int kind=0;kind<PlantCount;++kind)if(!visiblePlants[kind].empty())DrawMeshInstanced(held_[int(PlantBlock(kind))],instanced,visiblePlants[kind].data(),int(visiblePlants[kind].size()));
            for(size_t j=0;j<cardInstances.size();++j)for(size_t species=0;species<canopySpecies.size();++species){
                auto& poses=cardInstances[j][species];
                if(!poses.empty())DrawMeshInstanced(leafCards_[j].species[species],instanced,poses.data(),int(poses.size()));
            }
            for(auto& [type,items]:visibleTrees)if(!items.empty())DrawMeshInstanced(held_[int(type)],instanced,items.data(),int(items.size()));
            for(size_t i=0;i<fallingCubes.size();++i)if(!fallingCubes[i].empty())
                DrawMeshInstanced(leafCubes_[i],instanced,fallingCubes[i].data(),int(fallingCubes[i].size()));
            integer(shader,"instancedPlants",0);
            rlEnableBackfaceCulling();
            Vector3 feet{w.player.x,w.player.y,w.player.z};
            bool external=Vector3Distance(camera.position,Camera(w.player).position)>.77f;
            if((pass!=TitleScene::Pass::Opaque || external || bodyView)&&nearSource({feet.x,feet.y+1,feet.z},1.6f)){
                bool clipBody=pass==TitleScene::Pass::Opaque&&bodyView;
                if(clipBody)integer(shader,"insideBody",1);
                integer(shader,"tileAtlas",0);integer(shader,"foliage",0);
                if(!depth)integer(shader,"worldSurface",0);
                if(!depth)integer(shader,"travelerSkin",1);
                renderer.DrawTraveler(shader,feet,bodyYaw_,clipBody);
                if(!depth)integer(shader,"travelerSkin",0);
                Block item=w.player.belt[w.player.selected].type;
                if(item==Block::Air&&releaseTime_>0&&placedSlot_==w.player.selected)item=placedItem_;
                Matrix grip{};
                if(item!=Block::Air&&renderer.TravelerGrip(feet,bodyYaw_,grip)){
                    integer(shader,"tileAtlas",1);
                    Matrix shape=gripShape(item);
                    if(IsCanopy(item)||IsPlant(item))rlDisableBackfaceCulling();
                    DrawMesh(held_[int(item)],mat,depth&&foreground?foregroundPose.item:MatrixMultiply(shape,grip));
                    if(IsCanopy(item)||IsPlant(item))rlEnableBackfaceCulling();
                }
            }
            if(bodyView&&!depth)integer(shader,"insideBody",0);
            integer(shader,"tileAtlas",1);
            if(!depth)integer(shader,"worldSurface",1);
            if(!depth)rlDisableDepthMask();
            for(const auto* patch:visibleScenery)if(patch->glass.vaoId){bindOre(patch->oreGlow);DrawMesh(patch->glass,mat,MatrixIdentity());}
            for(int i=0;i<Grid*Grid;++i)
                if(glass_[i].vaoId&&nearby(i)&&meshOrigins_[i]==w.ChunkOrigin(i)&&visible(landBounds_[i],clip))
                    {bindOre(oreGlow_[i]);DrawMesh(glass_[i],mat,MatrixIdentity());}
            bindOre(emptyGlow);if(!depth)emptyGlow.Bind(shader,true);
            if(!depth)rlEnableDepthMask();
            if(pass!=TitleScene::Pass::Opaque)return;
            footsteps_.Draw(w,camera);DrawChips(camera);
            if(passage>0 && age<2.58f){
                float opacity=ease(age/.45f)*(1-ease((age-1.62f)/.96f));
                BeginBlendMode(BLEND_ADDITIVE);rlDisableDepthMask();
                for(int j=0;j<3;++j)for(int i=0;i<64;++i){
                    float t=i*2*PI/64+age*(j==1?-.85f:.7f),r=(.48f+.24f*j)*(.65f+.35f*ease(age/.9f));
                    Vector3 q{feet.x+r*std::cos(t),feet.y+.06f+.07f*j,feet.z+r*std::sin(t)};
                    float next=t+2*PI/64;
                    if(i%8<7){
                        float width=j==1?.039f:.017f;
                        auto point=[&](float a,float radius){return Vector3{feet.x+radius*std::cos(a),q.y,feet.z+radius*std::sin(a)};};
                        auto a=point(t,r-width),b=point(next,r-width),c=point(next,r+width),d=point(t,r+width);
                        auto gold=Fade(j==1?Color{255,193,82,255}:Color{167,219,252,255},opacity);
                        DrawTriangle3D(a,b,c,gold);DrawTriangle3D(a,c,d,gold);DrawTriangle3D(c,b,a,gold);DrawTriangle3D(d,c,a,gold);
                        if(j==2&&i%8==0){
                            Vector3 tip=point(t,r+.16f),lhs=point(t-.038f,r+.016f),rhs=point(t+.038f,r+.016f);
                            DrawTriangle3D(tip,lhs,rhs,gold);DrawTriangle3D(rhs,lhs,tip,gold);
                        }
                    }
                    if(j==1&&i%2==0){q.y+=std::fmod(age*.72f+i*.231f,1.f)*1.64f;
                        DrawBillboard(camera,starlight_,q,.15f+.044f*std::sin(t),Fade(WHITE,opacity));}
                }
                for(int i=0;i<28;++i){
                    float a=2*PI*i/28.f+age*.37f,pulse=std::fmod(age*.64f,1.f);
                    float radius=.45f+pulse*.88f;float lift=std::pow(pulse,2.1f)*.36f;
                    Vector3 ember{feet.x+radius*std::cos(a),feet.y+.10f+lift,feet.z+radius*std::sin(a)};
                    DrawBillboard(camera,starlight_,ember,.10f+.10f*(1-pulse),Fade({255,196,112,255},opacity*(1-pulse)));
                    if(i%4==0){
                        for(int j=0;j<7;++j){float t=std::fmod(age*.6f+j*.049f+i*.131f,1.f),ang=a+t*1.6f;
                            Vector3 q{feet.x+(.62f-.27f*t)*std::cos(ang),feet.y+.12f+1.87f*t,feet.z+(.62f-.27f*t)*std::sin(ang)};
                            DrawBillboard(camera,starlight_,q,.12f*(1-t*.6f),Fade({163,214,255,255},opacity*(1-t)));
                        }
                    }
                }
                rlDrawRenderBatchActive();rlEnableDepthMask();EndBlendMode();
            }
            if(shrineFire)renderer.DrawFire(camera,hearth,time,w.player.beacon?1.85f:1.22f);
            if(burning)renderer.DrawFire(camera,camp,time+.8f,1.25f);
            for(auto q:torchCells){
                auto flame=torchWick(w,q);
                if(Vector3DistanceSqr(flame,camera.position)<10000)renderer.DrawFire(camera,flame,time+float((q.x^q.z)&7)*.19f,.38f);
            }
            if(foreground){
                if(!arm_.vaoId)arm_=rightArm(renderer.PlayerModel(),armMaterial_);
                integer(shader,"insideBody",0);integer(shader,"worldSurface",0);integer(shader,"tileAtlas",0);
                Material skin=armMaterial_>=0?renderer.PlayerModel().materials[armMaterial_]:handMaterial_;skin.shader=shader;
                integer(shader,"travelerSkin",1);DrawMesh(arm_,skin,foregroundPose.arm);integer(shader,"travelerSkin",0);
                integer(shader,"tileAtlas",1);integer(shader,"worldSurface",1);
                DrawMesh(held_[int(TorchItem)],mat,foregroundPose.item);
                if(carrying)renderer.DrawFire(camera,heldWick,time,flameSize(foregroundPose.item));
            }
            if(showHeld&&carrying)renderer.DrawFire(camera,heldWick,time,flameSize(heldPose));
            if(highlight&&showSelection)if(auto aim=Target(w);aim&&aim->tumbleweed<0)DrawSelection(w,camera,aim->solid);
        },float(w.dayTime/DaySeconds),immersion,drawWater,reflectionWeights,lights,rayRevision_,weather_.look,[&](Texture2D depth){weather_.Draw(camera,weatherShader_,depth,renderer.FogColor(),renderer.FogRange());},&weather_,inLava);
    if(uploadedTerrain_){terrainFence_=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);uploadedTerrain_=false;}
    if(highlight&&!lightEquipped&&!bodyView&&Vector3Distance(camera.position,Camera(w.player).position)<.42f)FirstPerson(renderer,w,settings,time,handMotion);
}
namespace {
Mesh rightArm(const Model& player,int& material){
    int root=-1;
    for(int i=0;i<player.boneCount;++i)if(std::strcmp(player.bones[i].name,"forearm.R")==0){root=i;break;}
    if(root>=0)for(int j=0;j<player.meshCount;++j){
        const Mesh& mesh=player.meshes[j];if(!mesh.boneIds||!mesh.boneWeights||!mesh.texcoords||!mesh.normals)continue;
        Batch arm;
        for(int t=0;t<mesh.triangleCount;++t){
            std::array<int,3> indices{};bool member=true;
            for(int k=0;k<3;++k){
                int i=indices[k]=mesh.indices?mesh.indices[3*t+k]:3*t+k;
                const float* weights=mesh.boneWeights+4*i;
                int b=mesh.boneIds[i*4+int(std::max_element(weights,weights+4)-weights)];
                for(int n=0;b>=0&&b<player.boneCount&&b!=root&&n<player.boneCount;++n)b=player.bones[b].parent;
                if(b!=root){member=false;break;}
            }
            if(!member)continue;
            for(int i:indices){
                auto v=mesh.vertices+3*i,n=mesh.normals+3*i,uv=mesh.texcoords+2*i;
                arm.positions.push_back({v[0],v[1],v[2]});arm.normals.push_back({n[0],n[1],n[2]});
                arm.tex.push_back({uv[0],uv[1]});arm.color.push_back(WHITE);
            }
        }
        if(!arm.positions.empty()){
            Vector3 lo=arm.positions.front(),hi=lo;
            for(auto v:arm.positions){lo=Vector3Min(lo,v);hi=Vector3Max(hi,v);}
            Vector3 wrist{(lo.x+hi.x)*.5f,std::lerp(lo.y,hi.y,.31f),(lo.z+hi.z)*.5f};
            for(auto& v:arm.positions)v=Vector3Scale(Vector3Subtract(v,wrist),.57f/std::max(.001f,hi.y-lo.y));
            material=player.meshMaterial[j];
            TraceLog(LOG_INFO,"PLAYER: first-person right arm, %d textured triangles",int(arm.positions.size()/3));
            return arm.Upload();
        }
    }
    return GenMeshCube(.15f,.51f,.16f);
}
}
void RealmView::FirstPerson(const TitleScene& renderer,const VoxelWorld& w,const GraphicsSettings& settings,float time,Vector4 motion){
    auto view=settings.Viewport();const auto& player=renderer.PlayerModel();
    if(!arm_.vaoId)arm_=rightArm(player,armMaterial_);
    const auto& p=w.player;
    const Camera3D camera{{0,0,0},{0,0,-1},{0,1,0},50,CAMERA_PERSPECTIVE};
    BeginMode3D(camera);
    float sx=float(GetRenderWidth())/GetScreenWidth(),sy=float(GetRenderHeight())/GetScreenHeight();
    rlViewport(int(view.x*sx),int((GetScreenHeight()-view.y-view.height)*sy),int(view.width*sx),int(view.height*sy));
    float aspect=view.width/view.height;
    rlSetMatrixProjection(MatrixPerspective(50*DEG2RAD,aspect,.015,5));
    float angle=float(w.dayTime/DaySeconds)*2*PI;
    Vector3 key{std::cos(angle),.866f*std::sin(angle),-.5f*std::sin(angle)};
    if(key.y<0)key=Vector3Negate(key);
    key=Vector3RotateByAxisAngle(key,{0,1,0},p.yaw);
    const float day=ease((std::sin(angle)*.866f+.13f)/.36f);
    Vector3 medium=PlayerMotion::InLava(w,p.x,p.y+p.Eye(),p.z)?Vector3{1.f,.42f,.13f}:PlayerMotion::Underwater(w,p.x,p.y+p.Eye(),p.z)?Vector3{.43f,.78f,.86f}:Vector3{1,1,1};
    SetShaderValue(handShader_,GetShaderLocation(handShader_,"medium"),&medium,SHADER_UNIFORM_VEC3);
    const auto& storm=weather_.look;
    auto viewCamera=Camera(p);
    scalar(handShader_,"stormDark",storm.SolarDimming());
    scalar(handShader_,"flash",storm.flash);
    if(storm.flash>0){
        auto light=storm.BoltSource();
        SetShaderValue(handShader_,GetShaderLocation(handShader_,"boltSource"),&light,SHADER_UNIFORM_VEC4);
        SetShaderValueMatrix(handShader_,GetShaderLocation(handShader_,"cameraToWorld"),MatrixInvert(GetCameraMatrix(viewCamera)));
        renderer.BindPointShadows(handShader_,settings.shadows,settings.shadowFilter);
    }
    scalar(handShader_,"daylight",day);SetShaderValue(handShader_,GetShaderLocation(handShader_,"key"),&key,SHADER_UNIFORM_VEC3);
    auto type=p.belt[p.selected].type;
    auto pose=firstPersonPose(type,aspect,time,motion);
    handMaterial_.maps[MATERIAL_MAP_ALBEDO].color=armMaterial_>=0?WHITE:Color{224,165,121,255};
    handMaterial_.maps[MATERIAL_MAP_ALBEDO].texture=armMaterial_>=0?player.materials[armMaterial_].maps[MATERIAL_MAP_ALBEDO].texture:Texture2D{rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    integer(handShader_,"tileAtlas",0);
    DrawMesh(arm_,handMaterial_,pose.arm);
    if(type!=Block::Air){
        handMaterial_.maps[MATERIAL_MAP_ALBEDO].color=WHITE;handMaterial_.maps[MATERIAL_MAP_ALBEDO].texture=atlas_;
        integer(handShader_,"tileAtlas",1);
        if(IsCanopy(type)||IsPlant(type))rlDisableBackfaceCulling();
        DrawMesh(held_[int(type)],handMaterial_,pose.item);
        if(IsCanopy(type)||IsPlant(type))rlEnableBackfaceCulling();
    }
    EndMode3D();rlViewport(0,0,GetRenderWidth(),GetRenderHeight());
}
void RealmView::BreakParticles(Cell b,Block item){
    int tile=IsCanopy(item)?(leafTile(item)):tileFor(item,0);
    for(int i=0;i<16;++i){
        auto hash=Hash(b.x+i*13,b.z,b.y+17);
        Vector3 dir{((hash&255)/127.5f-1.f),.4f+((hash>>8)&255)/155.f,(((hash>>16)&255)/127.5f-1.f)};
        auto center=Vector3Add({b.x+.5f,b.y+.48f,b.z+.5f},Vector3Scale(dir,.27f));
        chips_.push_back({center,Vector3Scale(dir,1.35f),tile,0,.055f+.021f*(i%4)});
    }
}
void RealmView::DrawChips(const Camera3D& cam){
    for(const auto& chip:chips_){
        auto q=Vector3Add(chip.origin,Vector3Scale(chip.velocity,chip.age));q.y-=4.7f*chip.age*chip.age;
        float n=chip.size*(1-chip.age/.55f);
        DrawBillboardRec(cam,atlas_,{float(chip.tile%4*128+44),float(chip.tile/4*128+49),13,13},q,{n,n},WHITE);
    }
}
void RealmView::DrawWounds(float w,float h,float strength){
    DrawTexturePro(wounds_,{0,0,256,256},{0,0,w,h},{},0,Fade(WHITE,strength));
}
void RealmView::RestTraveler(TitleScene& scene,const VoxelWorld& world,float dt){
    poseTime_+=dt;bodyYaw_=world.player.yaw;
    scene.PoseTraveler("Idle",BlockGesture::None,poseTime_,dt,bodyYaw_,0,0,HasItemTag(world.player.belt[world.player.selected].type,ItemTag::LightSource));
}
void RealmView::BeginDeath(TitleScene& scene,const VoxelWorld& w){
    deathCamera_=Follow(w);scene.BeginRagdoll({w.player.x,w.player.y,w.player.z},bodyYaw_);
}
void RealmView::StepDeath(TitleScene& scene,const VoxelWorld& w,float dt,float age){scene.StepRagdoll(w,dt,age);}
void RealmView::PrepareAfterlife(const GraphicsSettings& settings,float age){
    BeginFrame(settings.Viewport(),settings);
    for(auto uniform:{"flash","remnant","horizon"})scalar(cosmic_,uniform,0);
    scalar(cosmic_,"time",age);scalar(cosmic_,"soul",std::clamp((age-genesis::DeathSky)/(genesis::DeathEnd-genesis::DeathSky-.62f),0.f,1.f));
    background(cosmic_,width_,height_);EndTextureMode();
}
void RealmView::DrawAfterlife(Rectangle view,float age){
    float fade=ease((age-genesis::DeathSky+.85f)/1.25f);
    if(fade>0)DrawTexturePro(frame_.texture,{0,0,float(width_),-float(height_)},view,{},0,Fade(WHITE,fade));
    float black=ease((age-genesis::DeathEnd+.73f)/.7f);
    if(black>0)DrawRectangleRec(view,Fade(BLACK,black));
}
void RealmView::Cosmos(float time,uint32_t seed,bool returning){
    system_.Draw(time,seed,returning,width_,height_,starlight_);
}
}
