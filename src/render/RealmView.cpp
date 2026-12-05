#include "world/Weather.h"
#include "world/Atmosphere.h"
#include "world/Ecology.h"
#include "render/RealmView.h"
#include "render/HeldItemPose.h"
#include "render/CutoutTexture.h"
#include "render/TitleScene.h"
#include "world/PlayerMotion.h"
#include "world/VoxelLighting.h"
#include "raymath.h"
#include "render/Genesis.h"
#include "rlgl.h"
#include "render/GraphicsCommands.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <span>
#include <condition_variable>
#include <deque>
#include <thread>
#include <unordered_set>

namespace wilds {
namespace {
constexpr Cell outward[]={{0,1,0},{0,-1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
constexpr float PlaceDuration=.24f;
Block meshedBlock(const VoxelWorld& w,Cell p,std::span<const Cell> appearing){
    if(std::find(appearing.begin(),appearing.end(),p)!=appearing.end())return Block::Air;
    return w.Get(p.x,p.y,p.z);
}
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
std::vector<BlockModel> foliageCards(const BlockModel& model){
    std::vector<BlockModel> cards;
    for(const auto& tri:model){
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
    return cards;
}
const Matrix& canopyRotation(unsigned turn){
    static const auto rotations=[]{
        std::array<Matrix,16> result;
        for(int i=0;i<16;++i)result[i]=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixRotateY(i*PI/8.f));
        return result;
    }();
    return rotations[turn];
}
Matrix canopyRotation(Cell p){
    return canopyRotation(Hash(p.x,p.z,uint32_t(p.y))&15);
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
bool worldLitHand(Block item){
    return HasItemTag(item,ItemTag::LightSource)||item==DragonStaff;
}
FirstPersonPose firstPersonPose(Block type,float aspect,float time,Vector4 motion,bool left=false,bool authored=true){
    // Camera-local wrist track: elbow below the frame, with its own gait and use stroke.
    float side=left?-1.f:1.f;
    float gait=std::clamp(motion.y/4.32f,0.f,1.35f);
    float stride=motion.x+(left?PI:0.f);
    float swing=left?0.f:std::sin(PI*std::clamp(motion.z/.30f,0.f,1.f));
    float equip=left?0.f:std::sin(PI*std::clamp(motion.w/.24f,0.f,1.f));
    bool empty=type==Block::Air;
    float x=side*((empty?.257f:.242f)*aspect+.011f*gait*std::sin(stride)-.12f*swing);
    float y=(empty?-.493f:-.457f)+.009f*gait*std::cos(stride)+.003f*std::sin(time*1.8f)-.07f*equip+.086f*swing;
    float z=-1.f-.022f*gait*std::sin(stride)-.17f*swing;
    Matrix turn=MatrixMultiply(MatrixRotateX((129+17*swing)*DEG2RAD),MatrixRotateY(side*27*DEG2RAD));
    Matrix arm=MatrixMultiply(turn,MatrixTranslate(x,y,z));
    if(authored){
        auto wrist=FirstPersonWristOffset();
        if(wrist.active){
            if(left){
                auto mirror=MatrixScale(-1,1,1);
                wrist.matrix=MatrixMultiply(MatrixMultiply(mirror,wrist.matrix),mirror);
            }
            arm=MatrixMultiply(wrist.matrix,arm);
        }
    }
    auto socket=Vector3Transform({-side*.075f,-.13f,0},arm);
    Matrix palm=MatrixMultiply(MatrixRotateY(PI),MatrixRotateX(-.18f*swing));
    if(authored){
        // Rotate the item with the edited wrist as well as translating its socket.
        auto correction=MatrixMultiply(MatrixInvert(turn),arm);
        correction.m12=correction.m13=correction.m14=0;
        palm=MatrixMultiply(palm,correction);
    }
    palm.m12=socket.x;palm.m13=socket.y;palm.m14=socket.z;
    return {arm,authored?HeldItemPose(type,palm,PI,HeldView::FirstPerson):
        HeldItemPose(type,palm,PI,HeldView::FirstPerson,{MatrixIdentity(),false})};
}
float flameSize(Matrix pose){
    return .38f*Vector3Length({pose.m4,pose.m5,pose.m6});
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
    void Fragments(int form,Cell cell,Color tint,bool cave=false){
        unsigned part=0;
        for(auto box:ModelBoxes(StoneFragments,form)){
            const Vector3 lo{box.x0,box.y0,box.z0},extent{box.x1-box.x0,box.y1-box.y0,box.z1-box.z0};
            for(int f=0;f<6;++f){
                std::array<Vector3,4> pts;
                for(int j=0;j<4;++j){
                    const auto v=Vector3Add(lo,Vector3Multiply(cube[corners[f][j]],extent));
                    pts[j]={cell.x+v.x,cell.y+v.y,cell.z+v.z};
                }
                // Sample each face at the same texel density, inside one of four stone swatches.
                const uint32_t h=Hash(form,f,part+757);
                const int swatch=(form+int(part/2))%4;
                const int width=std::clamp(int(std::round(Vector3Distance(pts[0],pts[3])*112)),1,62);
                const int height=std::clamp(int(std::round(Vector3Distance(pts[0],pts[1])*112)),1,62);
                const int u=64*(swatch%2)+1+int(h%(63-width));
                const int v=64*(swatch/2)+1+int((h>>11)%(63-height));
                QuadColored(pts,WorkshopAssets[1].tile,{tint,tint,tint,tint},false,{1,1,1,1},
                            {u/128.f,v/128.f,width/128.f,height/128.f},cave);
            }
            ++part;
        }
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
    void FoliageCard(const BlockModel& card,int tile,bool leaf=false){
        if(card.empty())return;
        std::vector<Vector3> cardPoints;
        for(const auto& triangle:card)for(const auto& vertex:triangle.vertices){
            auto p=vertex.position;
            if(std::none_of(cardPoints.begin(),cardPoints.end(),[&](Vector3 q){return Vector3DistanceSqr(p,q)<1e-8f;}))
                cardPoints.push_back(p);
        }
        // The grass hinge is its bottom edge. A leaf is attached at the edge nearest the branch.
        auto rank=[&](Vector3 p){return leaf?Vector3DistanceSqr(p,{0,.5f,0}):p.y;};
        std::stable_sort(cardPoints.begin(),cardPoints.end(),[&](Vector3 a,Vector3 b){return rank(a)<rank(b);});
        const Vector3 origin{.5f,0,.5f};
        auto hinge=Vector3Add(origin,Vector3Scale(Vector3Add(cardPoints.front(),cardPoints[std::min<size_t>(1,cardPoints.size()-1)]),.5f));
        size_t start=tangent.size();
        Plant(card,origin,tile,WHITE);
        std::fill(tangent.begin()+start,tangent.end(),Vector4{hinge.x,hinge.y,hinge.z,-.5f});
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
    BlockModel steelBody,steelDoor,steelGlass,firewood;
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
        for(const auto& tool:Tools){
            if(tool.id==DragonStaff||tool.id==KnappingHammer||tool.id==SmithingHammer)continue;
            if(tool.id==StoneAxe||tool.id==WoodenClub){
                auto file=std::filesystem::path("assets/models/mobs/goblin")/(std::string(tool.model)+".mesh");
                items[tool.id]=LoadItemMesh(file,tool.id==StoneAxe?124:125);
            }else items[tool.id]=load(tool.model);
        }
        {
            auto& mesh=items[DragonTreat]=LoadItemMesh("assets/models/items/dragon_treat.mesh",127);
            for(auto& tri:mesh)for(auto& v:tri.vertices){
                v.uv.x=(96.f+v.uv.x*31.f)/127.f;
                v.uv.y=(112.f+v.uv.y*15.f)/127.f;
            }
        }
        for(const auto& egg:SpawnEggs){
            auto& mesh=items[egg.item]=LoadItemMesh("assets/models/items/spawn_egg.mesh",egg.tile);
            int index=int(egg.species);
            for(auto& tri:mesh)for(auto& v:tri.vertices){
                v.uv.x=(index%2*64+v.uv.x*63)/127;
                v.uv.y=(index/2*32+v.uv.y*31)/127;
            }
        }
        for(int idx=0;idx<DragonCount+HatchCount;++idx){
            bool spawn=idx<DragonCount;
            auto path=std::filesystem::path("assets/models/items/spawn_egg.mesh");
            if(!spawn){
                auto egg=std::filesystem::path(HatchTexture(idx-DragonCount)).filename().string();
                path=std::filesystem::path("assets/models/mobs/dragon")/(egg+".mesh");
            }
            auto& model=items[spawn?DragonSpawnItem(idx):DragonHatchItem(idx-DragonCount)]=LoadItemMesh(path,DragonEggTile(idx));
            for(auto& triangle:model)for(auto& v:triangle.vertices){
                v.uv.x=(DragonEggLeft(idx)+std::clamp(v.uv.x,0.f,1.f)*31)/127.f;
                v.uv.y=(DragonEggTop(idx)+std::clamp(v.uv.y,0.f,1.f)*15)/127.f;
            }
        }
        for(auto a:WorkshopAssets)
            items[a.item]=LoadItemMesh(std::filesystem::path("assets/models/items/workshop")/(std::string(a.model)+".mesh"),a.tile);
        auto parts=std::filesystem::path("assets/models/items/workshop");
        items[ForgePlan]=LoadItemMesh(parts/"forge_blueprint.mesh",118);
        for(int i=int(FirstForged);i<=int(LastItem);++i)items[Block(i)]=items.at(ForgeBase(Block(i)));
        steelBody=items.at(SteelFurnace);
        steelDoor=LoadItemMesh(parts/"steel_furnace_door.mesh",117);
        steelGlass=LoadItemMesh(parts/"steel_furnace_glass.mesh",121);
        firewood=LoadItemMesh(parts/"kiln_logs.mesh",114);
        auto& closed=items.at(SteelFurnace);
        closed.insert(closed.end(),steelDoor.begin(),steelDoor.end());
        closed.insert(closed.end(),steelGlass.begin(),steelGlass.end());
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
Color biomeTint(std::array<unsigned char,3> rgb,Color base=WHITE){
    return {static_cast<unsigned char>(base.r*rgb[0]/255),static_cast<unsigned char>(base.g*rgb[1]/255),static_cast<unsigned char>(base.b*rgb[2]/255),base.a};
}
void instanceTint(Matrix& pose,std::array<unsigned char,3> rgb){
    pose.m3=rgb[0]/255.f;pose.m7=rgb[1]/255.f;pose.m11=rgb[2]/255.f;
}
float cactusAngle(Block b){return IsCactusArm(b)?(int(b)-int(CactusArm))*PI*.5f:0.f;}
int plantTile(Block b){return PlantModels[PlantIndex(b)].tile;}
Matrix plantShape(Block type,uint32_t hash){
    const float width=.67f+((hash>>16)%20)*.013f;
    const float height=PlantModels[PlantIndex(type)].authoredHeight>0.f?1.f:width;
    auto turn=MatrixMultiply(MatrixScale(width,height,width),MatrixRotateY((hash%71)*.087f));
    const float dx=(int((hash>>6)&31)-15.5f)*.015f,dz=(int((hash>>23)&31)-15.5f)*.015f;
    return MatrixMultiply(turn,MatrixTranslate(dx,0,dz));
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
        while(top>=w.FloorY()&&passable({x,top,z}))--top;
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
        if(w.recipe.terrain==TerrainPreset::FloatingIslands){
            if(surface<w.FloorY())continue;
            // Open air below an island has no cave floor. Only the underside needs
            // skylight samples, even when the adjacent column is empty to the void.
            const auto& gaps=w.CavesAt(x,z);
            if(!gaps.empty()&&gaps.front().bottom==w.FloorY()){
                const int underside=gaps.front().top;
                if(passable({x,underside,z}))seed({x,underside,z},voxel_light::decrement(skylight));
                lowest=std::max(lowest,underside);
            }
        }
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
    if(KilnPart(b))return SteelPart(b)?117:114;
    if(AnvilPart(b))return 123;
    if(b==Cobblestone)return 120;
    if(BenchPart(b))return WorkshopAssets[0].tile;
    if(b==StoneFragments)return WorkshopAssets[1].tile;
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
void slabGeometry(Batch& batch,Block type,Cell p,Color tint,const VoxelWorld* world=nullptr,std::span<const Cell> appearing={}){
    Vector3 lo{},hi{1,1,1};
    switch(FormOf(type)){
        case SlabForm::Bottom:hi.y=.5f;break;
        case SlabForm::Top:lo.y=.5f;break;
        case SlabForm::West:hi.x=.5f;break;
        case SlabForm::East:lo.x=.5f;break;
        case SlabForm::North:hi.z=.5f;break;
        case SlabForm::South:lo.z=.5f;break;
        default:break;
    }
    for(int f=0;f<6;++f){
        if(world&&!SlabCoversFace(type,f^1)){
            auto d=outward[f];Block other=meshedBlock(*world,{p.x+d.x,p.y+d.y,p.z+d.z},appearing);
            if(IsSlab(other)?(SlabCoversFace(other,f^1)||FormOf(other)==FormOf(type)):
                (PairedSlab(other)||SlabFor(other)!=Block::Air))continue;
        }
        std::array<Vector3,4> points;
        for(int j=0;j<4;++j){
            auto v=cube[corners[f][j]];
            points[j]={p.x+(v.x?hi.x:lo.x),p.y+(v.y?hi.y:lo.y),p.z+(v.z?hi.z:lo.z)};
        }
        float u=f<4?(f==3?1-hi.x:lo.x):(f==4?1-hi.z:lo.z);
        float v=f==0?1-hi.z:f==1?lo.z:1-hi.y;
        Rectangle uv{u,v,f<4?hi.x-lo.x:hi.z-lo.z,f<2?hi.z-lo.z:hi.y-lo.y};
        Color color=f==1?WHITE:tint;
        batch.QuadColored(points,tileFor(type,f),{color,color,color,color},false,{1,1,1,1},uv);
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
Batch landGeometry(const VoxelWorld& w,int ch,Batch& glass,MineralGlowField& oreGlow,std::vector<CanopyCell>& canopy,std::array<std::vector<Matrix>,PlantCount>& vegetation,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,3>& cacti,const DesertModels& desert,const std::optional<Cell>& shaking,std::vector<SceneryProp>* props=nullptr,Batch* moving=nullptr,std::span<const Cell> appearing={},std::map<Block,std::vector<Matrix>>* branches=nullptr){
    for(auto& list:vegetation)list.clear();
    canopy.clear();
    std::unordered_map<VoxelWorld::KeyType,unsigned char> exposure;
    auto exposedSides=[&](Cell p){
        auto [it,inserted]=exposure.try_emplace(VoxelWorld::Key(p.x,p.y,p.z),0);
        if(inserted)for(int f=0;f<6;++f){
            auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            Block n=meshedBlock(w,q,appearing);
            if(shaking==q||(!IsCanopy(n)&&(!BlocksLight(n)||IsSlab(n)||IsStair(n)||IsTrunk(n)||TreePart(n)||IsCactus(n))))
                it->second|=1<<f;
        }
        return it->second;
    };
    Batch b;auto origin=w.ChunkOrigin(ch);int ox=origin.x,oz=origin.z;auto caveLight=caveLightField(w,ch);
    constexpr int habitatSide=Chunk/4+2;
    std::array<Habitat,habitatSide*habitatSide> habitats;
    for(int z=0;z<habitatSide;++z)for(int x=0;x<habitatSide;++x)habitats[z*habitatSide+x]=w.At(ox+4*x,oz+4*z).habitat;
    auto pigment=[&](float x,float z,bool leaves){
        return BlendedVegetation(x,z,leaves,[&](int gx,int gz){
            int i=(gx-ox)/4,j=(gz-oz)/4;
            if(i>=0&&i<habitatSide&&j>=0&&j<habitatSide)return habitats[j*habitatSide+i];
            return w.At(gx,gz).habitat;
        });
    };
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
    auto block=[&](Cell p){auto type=meshedBlock(w,p,appearing);if(type==Block::Air||type==TerrainLava||BuildingMaterial(type)==CrystalIce||(shaking&&p==*shaking))return;
        if(StationPart(type)){
            if(StationIndex(type)==0){
                int facing=StationFacing(type);
                auto rotation=MatrixRotateY(StationFacing(type)*PI*.5f);
                b.Authored(SteelPart(type)?miningAssets().steelBody:miningAssets().items.at(StationItem(type)),{p.x+.5f*StationWidth(type,facing),float(p.y),p.z+.5f*StationDepth(type,facing)},WHITE,false,&rotation);
            }
            return;
        }
        if(type==StoneFragments){
            Vector3 pivot{p.x+.5f,float(p.y),p.z+.5f};
            bool cave=p.y<w.At(p.x,p.z).height;
            b.Fragments(FragmentForm(w.recipe.seed,p),p,cave?caveLightColor(caveLight,pivot):WHITE,cave);return;
        }
        auto hash=Hash(p.x,p.z,uint32_t(w.recipe.seed));float var=.94f+(hash%12)*.006f;
        if(branches&&TreePart(type)){
            (*branches)[type].push_back(MatrixTranslate(float(p.x),float(p.y),float(p.z)));return;
        }
        if(props&&(TreePart(type)||IsTrunk(type)||IsCactus(type)||IsSlab(type)||IsStair(type))){props->push_back({type,p});return;}
        if(IsTorch(type))return;
        if(IsSlab(type)||IsStair(type)){
            Color tint=BuildingMaterial(type)==Block::Grass?biomeTint(pigment(p.x+.5f,p.z+.5f,false)):WHITE;
            auto first=b.positions.size();
            if(IsStair(type))stairGeometry(b,desert.stairs,type,p);
            else slabGeometry(b,type,p,tint,&w,appearing);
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
                b.Timber(treeParts[2],p,meshedBlock(w,{p.x,p.y+1,p.z},appearing)!=type||shaking==Cell{p.x,p.y+1,p.z},meshedBlock(w,{p.x,p.y-1,p.z},appearing)!=type||shaking==Cell{p.x,p.y-1,p.z},type);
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
            instanceTint(pose,pigment(p.x+.5f,p.z+.5f,false));vegetation[kind].push_back(pose);return;
        }
        if(IsCanopy(type)){
            const auto sides=exposedSides(p);
            if(!sides)return;
            const auto variation=Hash(p.x,p.z,uint32_t(p.y));
            const int value=(IsCanopy(w.Get(p.x,p.y+1,p.z))?164:211)+int(hash%22);
            auto tintFor=[&](Block species){
                if(species==ForestPiece(TreeSpecies::Cherry,1))return Color{(unsigned char)value,(unsigned char)(value*.94f),(unsigned char)value,255};
                return biomeTint(pigment(p.x+.5f,p.z+.5f,true),{(unsigned char)(value*.85f),(unsigned char)value,(unsigned char)(value*.84f),255});
            };
            const auto tint=tintFor(type);
            canopy.push_back({p,type,tint,sides,static_cast<unsigned char>(variation&15)});
            for(int f=0;f<6;++f){
                const bool outer=(sides&(1<<f))!=0;
                auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
                if(outer)b.Face(p,f,leafTile(type),tint);
                else{
                    auto inner=w.Get(q.x,q.y,q.z);
                    if(!IsCanopy(inner)||exposedSides(q))continue;
                    b.Face(q,f^1,leafTile(inner),tintFor(inner));
                }
                const Vector4 proxy{p.x+.5f,p.y+.5f,p.z+.5f,outer?-2.f:-3.f};
                std::fill(b.tangent.end()-6,b.tangent.end(),proxy);
            }
            return;
        }
        
        for(int f=0;f<6;++f){auto d=outward[f];int x=p.x+d.x,y=p.y+d.y,z=p.z+d.z;
            if(!VoxelWorld::Inside(x,y,z))continue;
            auto adj=meshedBlock(w,{x,y,z},appearing);if(BlocksLight(adj)&&!IsCanopy(adj)&&!TreePart(adj)&&!IsTrunk(adj)&&!IsCactus(adj)&&!IsStair(adj)&&(!IsSlab(adj)||SlabCoversFace(adj,f^1)))continue;
            unsigned char n=static_cast<unsigned char>(std::clamp(248.f*var,0.f,255.f));
            int tile=tileFor(type,f);
            if(f==0 && type==Block::Flagstone && p==w.FirePit())tile=20;
            bool cave=!BlocksLight(adj)&&y<=w.At(x,z).height;
            crystals(b,p,type,f,cave);
            if(cave)litFace(b,w,caveLight,p,f,tile);
            else{
                Color tint{n,n,n,255};
                auto ao=faceAmbientOcclusion(w,p,f);
                if(type==Block::Grass&&f!=1){
                    std::array<Vector3,4> points;
                    std::array<Color,4> colors;
                    for(int i=0;i<4;++i){
                        const auto v=cube[corners[f][i]];
                        points[i]={p.x+v.x,p.y+v.y,p.z+v.z};
                        colors[i]=biomeTint(pigment(points[i].x,points[i].z,false),tint);
                    }
                    b.QuadColored(points,tile,colors,false,ao);
                }else b.Face(p,f,tile,tint,1.f,0.f,ao);
            }}
    };
    const auto& extras=w.Extras(ch);
    for(int z=oz;z<oz+Chunk;++z)for(int x=ox;x<ox+Chunk;++x){
        auto c=w.At(x,z);int low=c.height;
        for(int f=2;f<6;++f){auto d=outward[f];int nx=x+d.x,nz=z+d.z;if(VoxelWorld::Inside(nx,0,nz))low=std::min(low,1+w.At(nx,nz).height);}
        auto caveFace=[&](int y,int f){
            Cell faceCell{x,y,z};
            if((shaking&&faceCell==*shaking)||y>=low||y<=Bottom||extras.contains(VoxelWorld::Key(x,y,z)))return;
            Block material=meshedBlock(w,faceCell,appearing);if(!IsSolid(material)||BuildingMaterial(material)==CrystalIce)return;
            auto d=outward[f];if(BlocksLight(meshedBlock(w,{x+d.x,y+d.y,z+d.z},appearing)))return;
            litFace(b,w,caveLight,faceCell,f,tileFor(material,f));
            crystals(b,faceCell,material,f,true);
        };
        const auto& own=w.CavesAt(x,z);
        for(auto span:own){
            caveFace(span.bottom-1,0);caveFace(span.top+1,1);
            if(span.bottom<low&&!extras.contains(VoxelWorld::Key(x,span.bottom,z))&&w.Get(x,span.bottom,z)==StoneFragments)block({x,span.bottom,z});
        }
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
            if(IsPlant(above)||IsSlab(above)||above==StoneFragments)block({x,c.height+1,z});
        }
    }
    for(auto k:extras)block(VoxelWorld::Decode(k));
    for(Cell p:w.FluidFaces(ch,true)){
        float height=w.LavaHeight(p);if(height<=0)continue;
        for(int f:{0,2,3,4,5}){
            auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            if(IsSolid(meshedBlock(w,q,appearing)))continue;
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
                Block side=meshedBlock(w,adj,appearing);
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
Batch waterGeometry(const VoxelWorld& w,int ch,ReflectiveSurfaces* surfaceAreas=nullptr,std::span<const Cell> appearing={}){Batch b;
    for(Cell p:w.ReflectiveIceCells(ch)){
        Block ice=meshedBlock(w,p,appearing);
        if(ice==Block::Air)continue;
        int tile=tileFor(BuildingMaterial(ice),0);
        if(!IsStair(ice)&&!IsSlab(ice)){
            for(int face=0;face<6;++face){
                auto d=outward[face];
                Block other=meshedBlock(w,{p.x+d.x,p.y+d.y,p.z+d.z},appearing);
                if(IsSolid(other)&&!IsStair(other)&&(!IsSlab(other)||SlabCoversFace(other,face^1))&&
                   (BuildingMaterial(ice)==CrystalIce?BuildingMaterial(other)==CrystalIce:BuildingMaterial(other)!=CrystalIce))continue;
                b.Face(p,face,tile,WHITE);
                if(surfaceAreas&&face==0)(*surfaceAreas)[float(p.y+1)].ice+=4;
            }
            continue;
        }
        auto occupied=[&](int x,int y,int z){
            int dx=x<0?-1:x/2,dy=y<0?-1:y/2,dz=z<0?-1:z/2;
            Block t=meshedBlock(w,{p.x+dx,p.y+dy,p.z+dz},appearing);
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
                if(surfaceAreas&&f==0)++(*surfaceAreas)[points[0].y].ice;
            }
        }
    }
    for(Cell p:w.FluidFaces(ch)){float h=w.WaterHeight(p.x,p.y,p.z);
        const bool falls=w.recipe.terrain==TerrainPreset::FloatingIslands&&w.Current(p.x,p.y,p.z)[1]<-.5f;
        if(h>0&&!w.Water(p.x,p.y+1,p.z)&&!IsSolid(meshedBlock(w,{p.x,p.y+1,p.z},appearing))){
            b.Face(p,0,16,WHITE,h,0.f,faceAmbientOcclusion(w,p,0));
            if(surfaceAreas)(*surfaceAreas)[p.y+h].water+=4;
        }
        for(int f=2;f<6;++f){auto d=outward[f];float side=w.WaterHeight(p.x+d.x,p.y,p.z+d.z);
            if(side<h&&!IsSolid(meshedBlock(w,{p.x+d.x,p.y,p.z+d.z},appearing)))b.Face(p,f,falls?17:16,WHITE,h,side,faceAmbientOcclusion(w,p,f));}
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
    if(StationPart(item)||item==StoneFragments){DrawPreview(StationItem(item),box,.65f);return;}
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
// Blender reads the same neutral wrist, palm axes and render meshes as gameplay.
static void exportHeldCatalog(const std::filesystem::path& dir,const auto& meshes,const DragonSpear& spear) {
    std::ofstream catalog(dir/"items.tsv");
    catalog.exceptions(std::ios::failbit|std::ios::badbit);
    catalog.precision(9);
    auto matrix=[&](Matrix m){
        for(float x:MatrixToFloatV(m).v)catalog<<' '<<x;
    };
    for(int id=1;id<=int(LastItem);++id){
        if(!KnownItem(id))continue;
        const Block item=Block(id);
        const Mesh& mesh=meshes[id];
        if(mesh.triangleCount==0 && item!=DragonStaff)continue;
        const auto world=HeldItemPose(item,MatrixIdentity(),0,HeldView::World,{MatrixIdentity(),false});
        const auto fp=firstPersonPose(item,16.f/9,0,{},false,false);
        const auto anchor=Vector3Transform({},MatrixInvert(world));
        const auto pivot=MatrixTranslate(anchor.x,anchor.y,anchor.z);
        catalog<<id<<'\t'<<BlockName(item)<<'\t'<<anchor.x<<' '<<anchor.y<<' '<<anchor.z;
        matrix(fp.arm);
        matrix(MatrixMultiply(MatrixMultiply(pivot,fp.item),MatrixInvert(fp.arm)));
        matrix(MatrixMultiply(pivot,world));
        catalog<<'\t';
        auto parts=item==DragonStaff?spear.RestMeshes():std::array<const Mesh*,5>{&mesh};
        if(item==DragonStaff){
            std::filesystem::copy_file("assets/models/items/dragon_spear/dragon_spear.png",dir/"dragon_spear.png",std::filesystem::copy_options::overwrite_existing);
            catalog<<"dragon_spear.png\n";
        }else catalog<<"atlas.png\n";
        std::ofstream out(dir/(std::to_string(id)+".mesh"),std::ios::binary);
        out.exceptions(std::ios::badbit|std::ios::failbit);
        uint32_t count=0;
        for(auto* part:parts)if(part)count+=uint32_t(part->triangleCount)*3;
        out.write(reinterpret_cast<const char*>(&count),sizeof(count));
        for(auto* part:parts)if(part)for(int v=0;v<part->triangleCount*3;++v){
            const int i=part->indices?part->indices[v]:v;
            out.write(reinterpret_cast<const char*>(part->vertices+3*i),3*sizeof(float));
            out.write(reinterpret_cast<const char*>(part->normals+3*i),3*sizeof(float));
            out.write(reinterpret_cast<const char*>(part->texcoords+2*i),2*sizeof(float));
        }
    }
}
void RealmView::Initialize(const BlockModel& leafModel,const std::array<BlockModel,PlantCount>& plants,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,2>& torches,const std::array<BlockModel,3>& cacti,const DesertModels& desert,const std::filesystem::path& catalog){
    if(atlas_.id)return;

    auto field=GenImageColor(35,35,{128,128,128,255});flowMap_=LoadTextureFromImage(field);UnloadImage(field);
    footsteps_.Load();plants_=plants;treeParts_=treeParts;cacti_=cacti;desert_=desert;
    leafExtent_=1;
    for(size_t i=0;i<canopySpecies.size();++i){
        Batch b;for(int f=0;f<6;++f)b.Face({},f,leafTile(canopySpecies[i]),WHITE);
        for(auto& t:b.tangent)t.w=-4.f;
        leafCubes_[i]=b.Upload();
    }
    auto contactShape=[](const BlockModel& card){
        auto lo=card.front().vertices[0].position,hi=lo;
        for(auto& tri:card)for(auto& v:tri.vertices){lo=Vector3Min(lo,v.position);hi=Vector3Max(hi,v.position);}
        return CardContact{Vector3Scale(Vector3Add(lo,hi),.5f),(hi.y-lo.y)*.5f};
    };
    auto cards=foliageCards(leafModel);
    for(const auto& geometry:cards){
        contactShapes_.back().push_back(contactShape(geometry));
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
            Batch b;b.FoliageCard(geometry,leafTile(canopySpecies[i]),true);
            card.species[i]=b.Upload();
        }
    }
    for(int i=0;i<PlantCount;++i){
        if(PlantModels[i].authoredHeight<=0){
            // Flowers and ferns are continuous meshes rather than authored grass cards.
            if(PlantBlock(i)==Block::Flower||PlantBlock(i)==Block::Fern)
                contactShapes_[i].push_back(contactShape(plants[i]));
            continue;
        }
        auto planes=foliageCards(plants[i]);
        for(auto& plane:planes){
            contactShapes_[i].push_back(contactShape(plane));
            Batch single;single.FoliageCard(plane,plantTile(PlantBlock(i)));
            contactPlanes_[i].push_back(single.Upload());
        }
        int levels=std::min(8,int(planes.size()));
        for(int level=0;level+1<levels;++level){
            int count=1+level*(int(planes.size())-1)/(levels-1);
            Batch batch;
            for(int j=0;j<count;++j)
                batch.FoliageCard(planes[j*planes.size()/count],plantTile(PlantBlock(i)));
            grassVariants_[i].push_back(batch.Upload());
        }
    }
    std::vector<float> cardArea;
    for(const auto& geometry:cards){
        float area=0;
        for(const auto& tri:geometry){
            const auto& v=tri.vertices;
            area+=Vector3Length(Vector3CrossProduct(Vector3Subtract(v[1].position,v[0].position),Vector3Subtract(v[2].position,v[0].position)));
        }
        cardArea.push_back(area);
    }
    for(int turn=0;turn<16;++turn)for(int mask=0;mask<64;++mask){
        auto& pair=sparseLeafCards_[turn][mask];
        pair.fill(-1);
        for(int pick=0;pick<2;++pick){
            float best=0;
            for(int j=0;j<int(cards.size());++j){
                if(j==pair[0]||(mask!=63&&!(leafCards_[j].sides[turn]&mask)))continue;
                float score=cardArea[j];
                if(pick==1){
                    const auto first=cards[pair[0]].front().vertices[0].normal;
                    score*=1.01f-std::abs(Vector3DotProduct(first,cards[j].front().vertices[0].normal));
                }
                if(score>best){best=score;pair[pick]=j;}
            }
            if(pair[pick]<0)break;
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
    for(auto a:WorkshopAssets){
        auto path=std::filesystem::path("assets/models/items/workshop")/(std::string(a.model)+".png");
        auto im=LoadImage(path.string().c_str());
        if(im.width!=128||im.height!=128)throw std::runtime_error("Invalid workshop atlas: "+path.string());
        ImageDraw(&map,im,{0,0,128,128},{float(a.tile%4*128),float(a.tile/4*128),128,128},WHITE);UnloadImage(im);
    }
    int treeTile=54;
    for(auto species:{"fir","elder","cherry"})for(auto part:{"bark","endgrain","canopy"})
        loadTile(treeTile++,std::string(species)+"_"+part);
    for(auto name:{"floe_ice","packed_ice","blue_ice","crystal_ice","sole_normal","furrow_normal"})loadTile(treeTile++,name);
    // Smoked glazing uses the crystal ice pattern at a lower transmittance.
    auto glassTile=ImageFromImage(map,{256,2048,128,128});
    ImageDraw(&map,glassTile,{0,0,128,128},{128,3840,128,128},{112,143,159,255});
    UnloadImage(glassTile);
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
        auto id=int(GearItem(Gear(i)));held_[id]=mesh.Upload();itemBounds_[id]=GetMeshBoundingBox(held_[id]);
    }
    UnloadImage(icons);
    for(int i=1;i<=int(LastItem);++i){
        if(!KnownBlock(i))continue;
        auto b=Block(i);int k=b==Block::Water?16:b==Block::Leaves?7:b==Block::Pine?8:tileFor(b,0);

        int red=0,green=0,blue=0,count=0;
        for(int y=2;y<128;y+=7)for(int x=2;x<128;x+=7){auto c=GetImageColor(map,k%4*128+x,k/4*128+y);
            if(c.a<64)continue;red+=c.r;green+=c.g;blue+=c.b;++count;}
        if(count)mapColors_[i]={(unsigned char)(red/count),(unsigned char)(green/count),(unsigned char)(blue/count),255};
    }
    PaintMobItems(map);
    if(!catalog.empty()){
        std::filesystem::create_directories(catalog);
        if(!ExportImage(map,(catalog/"atlas.png").string().c_str()))throw std::runtime_error("Cannot export held-item atlas");
    }
    goblinRenderer_.Load();
    fishRenderer_.Load();
    dragonSpear_.Load();
    reinSegment_=GenMeshCube(1,1,1);
    atlas_=LoadBlockMipmaps(map,128);UnloadImage(map);
    terrain_=LoadMaterialDefault();terrain_.maps[MATERIAL_MAP_DIFFUSE].texture=atlas_;
    handShader_=TitleScene::LoadWorldShader("shaders/held.vs","shaders/held.fs");
    handMaterial_=LoadMaterialDefault();handMaterial_.shader=handShader_;
    Batch bush;bush.Plant(desert.tumbleweed,{},52,WHITE);tumbleweedMesh_=bush.Upload();
    auto uploadPart=[](const BlockModel& model){Batch part;part.Authored(model,{});return part.Upload();};
    kilnWood_=uploadPart(miningAssets().firewood);
    furnaceDoor_=uploadPart(miningAssets().steelDoor);
    furnaceGlass_=uploadPart(miningAssets().steelGlass);
    for(int i=0;i<FragmentForms;++i){
        Batch pile;pile.Fragments(i,{},WHITE);
        fragmentMeshes_[i]=pile.Upload();
        fragmentBounds_[i]=GetMeshBoundingBox(fragmentMeshes_[i]);
        for(auto box:ModelBoxes(StoneFragments,i))for(auto v:cube)
            fragmentRims_[i].push_back({{v.x?box.x1:box.x0,v.y?box.y1:box.y0,v.z?box.z1:box.z0},-1});
    }
    for(int i=1;i<=int(LastItem);++i)if(TreePart(Block(i))){
        int tile=barkTile(Block(i));
        if(branchCubes_.contains(tile))continue;
        Batch proxy;for(int face=0;face<6;++face)proxy.Face({},face,tile,WHITE);
        branchCubes_[tile]=proxy.Upload();
    }
    const auto& authored=miningAssets().items;
    for(int i=1;i<=int(LastItem);++i){
        if(!KnownItem(i)||IsGear(Block(i))||Block(i)==DragonStaff)continue;
        Block item=Block(i);Batch batch;
        if(StationPart(item)&&item!=StationItem(item))continue;
        if(auto m=authored.find(item);m!=authored.end())batch.Authored(m->second,{.5f,0,.5f});
        else if(IsCactus(item))cactusGeometry(batch,cacti,desert,item,{.5f,0,.5f});
        else if(IsStair(item))stairGeometry(batch,desert.stairs,item,{});
        else if(IsSlab(item))slabGeometry(batch,item,{},WHITE);
        else if(IsDesertIngredient(item)){
            const auto& model=item==StickItem?desert.stick:item==CactusFruit?desert.fruit:desert.blossom;
            batch.Plant(model,{.5f,0,.5f},tileFor(item,0),WHITE);
        }
        else if(IsTorch(item))batch.Plant(torches[item!=TorchTop],{.5f,0,.5f},25,WHITE,1,torchAngle(item));
        else if(IsTrunk(item))batch.Timber(treeParts_[2],{},true,true,item);
        else if(IsTimberJoint(item))jointGeometry(batch,item,{});
        else if(TreePart(item)){
            auto shape=BranchMesh(item);int id=int(shape)-int(Block::BranchE);batch.Plant(treeParts_[int(shape)>=FirstTreeLink?3+(int(shape)-FirstTreeLink)/4:id/4],{.5f,0,.5f},barkTile(item),WHITE,1,(id%4)*PI*.5f);
        }else if(IsPlant(item)){
            int kind=PlantIndex(item);
            if(PlantModels[kind].authoredHeight>0){
                for(const auto& card:foliageCards(plants[kind]))batch.FoliageCard(card,plantTile(item));
            }else batch.Plant(plants[kind],{.5f,0,.5f},plantTile(item),WHITE);
        }
        else if(IsCanopy(item))batch.Plant(leafModel,{.5f,0,.5f},leafTile(item),WHITE);
        else for(int f=0;f<6;++f)batch.Face({},f,item==Block::Water?16:tileFor(item,f),WHITE,item==Block::Water?8.f/9.f:1.f);
        if(item==WoodBench)for(auto& p:batch.positions)p={.5f+(p.x-.5f)*.5f,p.y*.5f,.5f+(p.z-.5f)*.5f};
        held_[i]=batch.Upload();
        itemBounds_[i]=GetMeshBoundingBox(held_[i]);
        if(KnownBlock(i))BuildOutline(item);
    }
    itemBounds_[int(DragonStaff)]={{0,0,0},{1,1,1}};
    if(!catalog.empty())exportHeldCatalog(catalog,held_,dragonSpear_);
    cosmic_=LoadShader(nullptr,"shaders/genesis.fs");
    starlight_=starSprite();
    plasmaEffects_.Load();
    forgeEffects_.Load();
    weatherShader_=LoadShader("shaders/weather.vs","shaders/weather.fs");
    Image wound=GenImageColor(256,256,BLANK);auto pixels=static_cast<Color*>(wound.data);
    for(int y=0;y<256;++y)for(int x=0;x<256;++x){
        float u=std::abs((x+.5f)/128-1),v=std::abs((y+.5f)/128-1);
        pixels[y*256+x]={127,11,21,(unsigned char)(255*ease((std::hypot(u*.82f,v*.82f)-.37f)/.72f))};
    }
    wounds_=LoadTextureFromImage(wound);UnloadImage(wound);SetTextureFilter(wounds_,TEXTURE_FILTER_BILINEAR);
}
void RealmView::Reset(){
    foliageBends_.clear();
    benchAnchor_.reset();benchTravel_=false;drawCamera_={};
    goblinRenderer_.ClearCorpses();
    dragonRenderer_.ResetInstances();
    plasmaEffects_.Reset();
    for(auto& canopy:canopies_)canopy.clear();
    for(auto& parts:branches_)parts.clear();
    for(auto& ranges:landRanges_)ranges.clear();
    for(auto& field:oreGlow_)field.Clear();
    dropGlow_.Clear();dropGlowSources_.clear();
    weather_.Reset();ClearMapCache();ClearScenery();if(miningMesh_.vaoId)UnloadMesh(miningMesh_);miningMesh_={};shaking_.reset();chips_.clear();placements_.clear();++rayRevision_;flowAge_=-1;waterBends_={};for(auto& group:vegetation_)for(auto& list:group)list.clear();for(auto* array:{&land_,&water_,&glass_})for(auto& m:*array){if(m.vaoId)UnloadMesh(m);m={};}}
void RealmView::Release(){Reset();dragonRenderer_.Clear();plasmaEffects_.Release();forgeEffects_.Release();goblinRenderer_.Release();fishRenderer_.Release();if(frame_.id)UnloadRenderTexture(frame_);frame_={};if(!atlas_.id)return;
    for(auto& card:leafCards_)for(auto& mesh:card.species)UnloadMesh(mesh);
    for(auto& shapes:contactShapes_)shapes.clear();
    for(auto& parts:contactPlanes_){for(auto mesh:parts)UnloadMesh(mesh);parts.clear();}
    for(auto& parts:grassVariants_){for(auto& mesh:parts)UnloadMesh(mesh);parts.clear();}
    for(auto& [tile,mesh]:branchCubes_)UnloadMesh(mesh);
    branchCubes_.clear();
    leafCards_.clear();leafInstances_.clear();
    for(auto& mesh:leafCubes_){UnloadMesh(mesh);mesh={};}
    for(int i=0;i<FragmentForms;++i){UnloadMesh(fragmentMeshes_[i]);fragmentMeshes_[i]={};fragmentRims_[i].clear();}
    UnloadMesh(reinSegment_);reinSegment_={};
    dragonSpear_.Release();
    UnloadShader(weatherShader_);
    for(auto& arm:viewArms_){for(auto& part:arm)UnloadMesh(part.first);arm.clear();}

    if(mapBlurPass_.id)UnloadRenderTexture(mapBlurPass_);mapBlurPass_={};
    if(backdropBlur_.id)UnloadShader(backdropBlur_);backdropBlur_={};
    if(mapBackdrop_.id)UnloadRenderTexture(mapBackdrop_);mapBackdrop_={};if(mapResolve_.id)UnloadRenderTexture(mapResolve_);mapResolve_={};UnloadTexture(flowMap_);footsteps_.Release();for(auto m:held_)if(m.vaoId)UnloadMesh(m);
    for(auto m:{kilnWood_,furnaceDoor_,furnaceGlass_})if(m.vaoId)UnloadMesh(m);
    kilnWood_=furnaceDoor_=furnaceGlass_={};if(tumbleweedMesh_.vaoId)UnloadMesh(tumbleweedMesh_);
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
        if(!wet&&!w.felledChunks.empty())ch=*w.felledChunks.begin();
        BuildChunk(w,ch,wet);
    }
    return int(w.dirty.size()+w.waterDirty.size());
}
void RealmView::BuildChunk(VoxelWorld& w,int ch,bool wet){
    (wet?w.waterDirty:w.dirty).erase(ch);
    if(!wet){w.lightingDirty.erase(ch);w.felledChunks.erase(ch);}
    auto& m=(wet?water_:land_)[ch];
    const Cell o=w.ChunkOrigin(ch);
    std::vector<Cell> appearing;
    for(const auto& fx:placements_){
        const auto p=fx.cell;
        if(fx.age<PlaceDuration&&fx.type!=Block::Water&&fx.type!=TerrainLava&&
           p.x>=o.x-1&&p.x<=o.x+Chunk&&p.z>=o.z-1&&p.z<=o.z+Chunk&&w.Get(p.x,p.y,p.z)==fx.type)
            appearing.push_back(p);
    }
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
            patch.trees=std::move(branches_[ch]);
            patch.ranges=std::move(landRanges_[ch]);
            if(waterOrigins_[ch]==old){patch.water=water_[ch];water_[ch]={};patch.surfaceAreas=std::move(surfaceAreas_[ch]);}
        }
        if(!m.vaoId||meshOrigins_[ch]!=w.ChunkOrigin(ch)){++residentRevision_;meshOrigins_[ch]=w.ChunkOrigin(ch);}
    }
    if(m.vaoId)UnloadMesh(m);
    if(wet){
        surfaceAreas_[ch].clear();
        m=waterGeometry(w,ch,&surfaceAreas_[ch],appearing).Upload();
    }
    else{
        meshLightVersions_[ch]=w.LightVersion({o.x/Chunk,o.z/Chunk});
        const bool target=shaking_&&shaking_->x>=o.x&&shaking_->x<o.x+Chunk&&shaking_->z>=o.z&&shaking_->z<o.z+Chunk;
        Batch moving,glass;MineralGlowField mineralLight;
        branches_[ch].clear();
        auto land=landGeometry(w,ch,glass,mineralLight,canopies_[ch],vegetation_[ch],treeParts_,cacti_,desert_,shaking_,nullptr,target?&moving:nullptr,appearing,&branches_[ch]);
        landRanges_[ch]=land.SurfaceRanges();m=land.Upload();
        if(glass_[ch].vaoId)UnloadMesh(glass_[ch]);
        glass_[ch]=glass.Upload();oreGlow_[ch].Upload(mineralLight);
        if(target){
            if(miningMesh_.vaoId)UnloadMesh(miningMesh_);
            miningMesh_=moving.Upload();
        }
    }
    if(m.vertexCount)(wet?waterBounds_:landBounds_)[ch]=GetMeshBoundingBox(m);
    if(!wet)for(const auto& [kind,parts]:branches_[ch])for(const auto& pose:parts){
        landBounds_[ch].max.y=std::max(landBounds_[ch].max.y,pose.m13+2);
        landBounds_[ch].min.y=std::min(landBounds_[ch].min.y,pose.m13);
    }
}
void RealmView::MiningPose(VoxelWorld& w,std::optional<Cell> cell,float phase){
    if(cell){
        Block b=w.Get(cell->x,cell->y,cell->z);
        if(StationPart(b)||b==StoneFragments)cell.reset();
    }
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
    const auto eye=ride_?mountedViewEye_:Vector3Add({p.x,p.y,p.z},eyeOffset_.value_or(Vector3{0,p.Eye(),0}));
    const Vector3 dir{std::sin(p.yaw)*std::cos(p.pitch),std::sin(p.pitch),-std::cos(p.yaw)*std::cos(p.pitch)};
    auto up=Vector3CrossProduct({std::cos(p.yaw),0,std::sin(p.yaw)},dir);
    return {eye,Vector3Add(eye,Vector3Scale(dir,64.f)),Vector3RotateByAxisAngle(up,dir,-cameraBank_),viewFov_,CAMERA_PERSPECTIVE};
}
void RealmView::EnterView(float yaw){
    hammerKickAge_=1.f;
    footsteps_.Reset();third_=orbiting_=false;distance_=orbitYaw_=orbitPitch_=poseTime_=0;bodyYaw_=yaw;
    eyeOffset_.reset();ride_.reset();cameraBank_=0;viewFov_=normalFov;releaseTime_=idleTime_=0;placedSlot_=-1;placedItem_=Block::Air;
}
void RealmView::Look(Traveler& p,Vector2 delta,bool change,bool orbit,float dt){
    if(change)third_=!third_;
    orbiting_=third_&&orbit;
    if(orbiting_){
        orbitYaw_=std::remainder(orbitYaw_+delta.x,2*PI);
        orbitPitch_=std::clamp(orbitPitch_+delta.y,-1.42f-p.pitch,1.42f-p.pitch);
    }else{
        if(ride_){
            float c=std::cos(cameraBank_),s=std::sin(cameraBank_);
            delta={delta.x*c-delta.y*s,delta.x*s+delta.y*c};
        }
        p.yaw=std::remainder(p.yaw+delta.x,2*PI);
        p.pitch=std::clamp(p.pitch+delta.y,-1.48f,1.48f);
        float spring=std::exp(-8.f*dt);orbitYaw_*=spring;orbitPitch_*=spring;
    }
    distance_=std::lerp(distance_,third_?3.65f:0.f,1.f-std::exp(-8.8f*dt));
    if(distance_<.015f)distance_=0;
}
namespace {
Vector3 sweepCamera(const VoxelWorld& world,Vector3 start,Vector3 end,float margin){
    const float length=Vector3Distance(start,end);
    const int steps=int(std::ceil(length/.06f));
    auto safe=start;
    for(int i=1;i<=steps;++i){
        auto pos=Vector3Lerp(start,end,float(i)/steps);
        if(!PlayerMotion::ClearBody(world,pos.x,pos.y-margin,pos.z,margin,2*margin))return safe;
        safe=pos;
    }
    return safe;
}
Vector3 clearCollar(const VoxelWorld& world,Vector3 eye,Vector3 up,Vector3 facing){
    const auto& player=world.player;
    const Vector3 look{std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch)};
    const float down=-Vector3DotProduct(look,up);
    const float t=std::clamp((down-.42f)/.57f,0.f,1.f);
    if(t==0)return eye;
    const auto planar=Vector3Add(look,Vector3Scale(up,down));
    // At the nadir there is no horizontal look direction. Use the rider's
    // chest as the reference there, including when the saddle is banked.
    const float weight=std::clamp(Vector3Length(planar)/.22f,0.f,1.f);
    const auto forward=Vector3Lerp(facing,Vector3Normalize(planar),weight);
    const float clearance=.23f*t*t*(3.f-2.f*t);
    return sweepCamera(world,eye,Vector3Add(eye,Vector3Scale(forward,clearance)),.045f);
}
}
void RealmView::UpdateSeat(const TitleScene& scene,const VoxelWorld& w){
    if(auto d=w.Mount()){
        ride_=dragonRenderer_.RidingSockets(w,*d);
        auto hip=scene.RiderHipOffset();
        riderFrame_=MatrixMultiply(MatrixTranslate(-hip.x,-hip.y,-hip.z),ride_->seat);
        mountedEye_=Vector3Transform(scene.TravelerEyeOffset(0).value_or(Vector3{0,w.player.Eye(),0}),riderFrame_);
        mountedViewEye_=clearCollar(w,mountedEye_,Vector3Normalize({riderFrame_.m4,riderFrame_.m5,riderFrame_.m6}),
            Vector3Normalize({-riderFrame_.m8,-riderFrame_.m9,-riderFrame_.m10}));
        cameraBank_=d->bank;
    }else{
        ride_.reset();cameraBank_=0;
    }
}
void RealmView::SyncRider(const TitleScene& scene,VoxelWorld& w){
    if(!w.mountedDragon&&!ride_)return;
    UpdateSeat(scene,w);
    if(ride_){
        // Interaction and sound use the current saddle even before the next rider pose.
        w.player.x=mountedEye_.x;w.player.y=mountedEye_.y-w.player.Eye();w.player.z=mountedEye_.z;
    }else eyeOffset_=scene.TravelerEyeOffset(bodyYaw_);
}
void RealmView::UpdatePlayerCamera(const TitleScene& scene,const VoxelWorld& w,bool running,float dt){
    UpdateSeat(scene,w);
    const auto& p=w.player;
    const Vector3 feet{p.x,p.y,p.z},safeEye{p.x,p.y+p.Eye(),p.z};
    Vector3 eye=ride_?mountedViewEye_:safeEye;
    if(!ride_){
        eyeOffset_=scene.TravelerEyeOffset(bodyYaw_);
        if(eyeOffset_){
            eye=Vector3Add(feet,*eyeOffset_);
            if(PlayerMotion::ClearBody(w,safeEye.x,safeEye.y-.045f,safeEye.z,.045f,.09f))
                eye=sweepCamera(w,safeEye,eye,.045f);
            else if(!PlayerMotion::ClearBody(w,eye.x,eye.y-.045f,eye.z,.045f,.09f))
                eye=safeEye;
            eye=clearCollar(w,eye,{0,1,0},{std::sin(bodyYaw_),0,-std::cos(bodyYaw_)});
            eyeOffset_=Vector3Subtract(eye,feet);
        }
    }
    const bool submerged=PlayerMotion::Underwater(w,eye.x,eye.y,eye.z);
    const float target=normalFov+(submerged?-5.f:running?5.f:0.f);
    viewFov_=std::lerp(viewFov_,target,1.f-std::exp(-7.f*dt));
}
Camera3D RealmView::Follow(const VoxelWorld& w) const{
    const auto& p=w.player;auto cam=Camera(p);
    if(distance_<=0)return cam;
    float yaw=p.yaw+orbitYaw_,pitch=std::clamp(p.pitch+orbitPitch_,-1.49f,1.49f);
    Vector3 dir{std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
    const float follow=ride_?distance_*2.1f:distance_;
    auto focus=cam.position;
    if(ride_)focus=Vector3Lerp(focus,ride_->torsoCenter,std::clamp(distance_/3.65f,0.f,1.f));
    cam.position=sweepCamera(w,focus,Vector3Subtract(focus,Vector3Scale(dir,follow)),.105f);
    auto up=Vector3CrossProduct({std::cos(yaw),0,std::sin(yaw)},dir);
    cam.up=Vector3RotateByAxisAngle(up,dir,-cameraBank_);
    cam.target=Vector3Add(cam.position,Vector3Scale(dir,64.f));return cam;
}
static Vector3 forgeStockScale(const WorkbenchGrid& grid){
    float t=std::clamp(float(grid.hits)/grid.Blows(),0.f,1.f);
    if(grid.pattern==2)return {.52f+.23f*t,.65f-.06f*t,.55f-.13f*t};
    if(grid.pattern==1)t=t*t*(2.f-t);
    return {.48f+.31f*t,.65f-.46f*t,.49f+.34f*t};
}
static Matrix forgeHammerPose(const Traveler& player,float yaw){
    const auto& grid=*player.forging;
    auto contact=grid.Contact();
    float lift=grid.stroke>.24f?(grid.stroke-.24f)/.21f:1.f-std::clamp(grid.stroke/.20f,0.f,1.f);
    lift=std::clamp(lift,0.f,1.f);lift=lift*lift*(3.f-2.f*lift);
    // Rest one flat striking face on the stock; the haft points back toward the right shoulder.
    const Vector3 towardHand{.56f,0,.8285f},up{0,1,0};
    const float angle=lift*1.16f;
    auto x=Vector3Add(Vector3Scale(towardHand,std::sin(angle)),Vector3Scale(up,std::cos(angle)));
    auto y=Vector3Add(Vector3Scale(towardHand,-std::cos(angle)),Vector3Scale(up,std::sin(angle)));
    auto z=Vector3CrossProduct(x,y);
    Matrix axes=MatrixIdentity();
    axes.m0=x.x;axes.m1=x.y;axes.m2=x.z;
    axes.m4=y.x;axes.m5=y.y;axes.m6=y.z;
    axes.m8=z.x;axes.m9=z.y;axes.m10=z.z;
    auto pose=MatrixMultiply(MatrixTranslate(-(.5f-3.f/16.f),-10.65f/16.f,-.5f),MatrixScale(.70f,.70f,.70f));
    pose=MatrixMultiply(MatrixMultiply(pose,axes),MatrixRotateY(-yaw));
    auto arc=Vector3Transform({.30f*lift,.28f*lift,.04f*lift},MatrixRotateY(-yaw));
    float top=contact[1]+forgeStockScale(grid).y*3.4f/16.f;
    return MatrixMultiply(pose,MatrixTranslate(contact[0]+arc.x,top+arc.y,contact[2]+arc.z));
}
void RealmView::StepFoliage(const VoxelWorld& w,float dt){
    for(auto& [key,plant]:foliageBends_)for(auto& bend:plant.cards)bend.target={};
    auto press=[&](float x,float y,float z,float radius,float height,float yaw){
        if(y>w.TopY()+2||y+height<w.FloorY()||std::hypot(x-w.player.x,z-w.player.z)>64.f+radius)return;
        const float search=radius+1.4f;
        for(int bx=int(std::floor(x-search));bx<=int(std::floor(x+search));++bx)
        for(int bz=int(std::floor(z-search));bz<=int(std::floor(z+search));++bz)
        for(int by=int(std::floor(y-2));by<=int(std::floor(y+height+.45f));++by){
            const auto type=w.Get(bx,by,bz);
            const bool leaf=IsCanopy(type);
            if(!leaf&&!IsPlant(type))continue;
            if(leaf&&w.BodyMaterial(bx,by,bz)!=Block::Air)continue;
            auto& shapes=contactShapes_[leaf?PlantCount:PlantIndex(type)];
            if(shapes.empty())continue;
            auto form=leaf?MatrixRotateY(float(Hash(bx,bz,uint32_t(by))&15)*PI/8.f):
                           plantShape(type,Hash(bx,bz,uint32_t(w.recipe.seed)));
            for(size_t i=0;i<shapes.size();++i){
                auto at=Vector3Transform(shapes[i].center,form);
                float cy=by+at.y,halfHeight=.08f+shapes[i].halfHeight*form.m5;
                if(y>=cy+halfHeight||y+height<=cy-halfHeight)continue;
                Vector2 delta{bx+.5f+at.x-x,bz+.5f+at.z-z};
                float distance=Vector2Length(delta);
                float t=std::clamp((radius+.48f-distance)/.48f,0.f,1.f);
                if(t<=0)continue;
                auto& plant=foliageBends_[VoxelWorld::Key(bx,by,bz)];
                if(plant.type!=type){plant.type=type;plant.cards.assign(shapes.size(),{});}
                auto& bend=plant.cards[i];
                Vector2 push=distance>.035f?Vector2Scale(delta,1.f/distance):Vector2{std::sin(yaw),-std::cos(yaw)};
                float strength=t*t*(3-2*t);
                if(strength*strength>Vector2LengthSqr(bend.target))bend.target=Vector2Scale(push,strength);
            }
        }
    };
    auto& p=w.player;
    press(p.x,p.y,p.z,PlayerMotion::BodyRadius,p.Height(),p.yaw);
    for(const auto& g:w.goblins)if(g.health>0)press(g.x,g.y,g.z,g.Radius,g.Height,g.yaw);
    for(const auto& d:w.dragons)if(d.health>0)press(d.x,d.y,d.z,d.BodyRadius(),d.BodyHeight(),d.yaw);
    for(const auto& [id,a]:w.animals)if(a.health>0)press(a.x,a.y,a.z,.4f,1.1f,0);
    dt=std::clamp(dt,0.f,.12f);
    int steps=std::max(1,int(std::ceil(dt*120)));
    float h=dt/steps;
    for(auto it=foliageBends_.begin();it!=foliageBends_.end();){
        bool active=false;
        for(auto& b:it->second.cards){
            bool touching=Vector2LengthSqr(b.target)>0;
            for(int i=0;i<steps;++i){
                Vector2 force=Vector2Subtract(Vector2Scale(Vector2Subtract(b.target,b.tilt),touching?150.f:95.f),
                                              Vector2Scale(b.velocity,touching?20.f:8.5f));
                b.velocity=Vector2Add(b.velocity,Vector2Scale(force,h));
                b.tilt=Vector2Add(b.tilt,Vector2Scale(b.velocity,h));
            }
            active|=touching||Vector2LengthSqr(b.tilt)+Vector2LengthSqr(b.velocity)>.000004f;
        }
        if(!active)it=foliageBends_.erase(it);
        else ++it;
    }
}
void RealmView::ApplyFoliageBend(Matrix& pose,const FoliageBend& bend){
    // The instance shader uses xyz only for positions. Its spare homogeneous
    // component carries two signed spring components without another vertex stream.
    auto pack=[](float v){return int(std::lround(std::clamp(v,-1.24f,1.24f)*400))+512;};
    pose.m15=float(2+pack(bend.tilt.x)+1024*pack(bend.tilt.y));
}
void RealmView::StepTraveler(TitleScene& renderer,VoxelWorld& w,const PlayerMotion& motion,const MoveInput& input,
                             BlockGesture gesture,Block usedItem,float dt){
    hammerKickAge_=std::min(1.f,hammerKickAge_+dt);
    const auto& p=w.player;
    StepFoliage(w,dt);
    const float speed=motion.speed;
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
    if(auto d=w.Mount()){
        clip="Mounted";bodyYaw_=-d->yaw;
    }else if(p.flying||atmosphere::spaceFraction(p.y)>=.99f){
        if(input.jump!=input.sneak)clip=input.jump?"FlyUp":"FlyDown";
        else if(speed<=.45f)clip="FlyIdle";
        else if(std::abs(input.side)>std::abs(input.forward))clip=input.side<0?"FlyLeft":"FlyRight";
        else clip=input.forward<-.1f?"FlyBackward":"Fly";
    }
    else if(motion.Swimming()!=WaterMotion::Dry){
        switch(motion.Swimming()){
            case WaterMotion::Dive: clip="DiveDown";break;
            case WaterMotion::Fast: clip="SwimFast";break;
            case WaterMotion::Slow: clip=input.jump?"SwimUp":input.forward<-.1f?"SwimBack":"SwimSlow";break;
            default: clip="TreadWater";break;
        }
    }else if(!motion.Grounded()&&!PlayerMotion::Underwater(w,p.x,p.y+.09f,p.z)&&!PlayerMotion::InLava(w,p.x,p.y+.09f,p.z))clip=motion.VerticalSpeed()>0?"Jump":"Fall";
    else if(p.stance==Stance::Crouching)clip=speed>.3f?"CrouchWalk":"Crouch";
    else if(motion.Sprinting()&&speed>.35f)clip="RunForward";
    else if(speed>.35f)clip=input.forward<-.1f?"WalkBackward":"WalkForward";
    if(std::string_view(clip)=="Idle" && gesture==BlockGesture::None){
        idleTime_=std::fmod(idleTime_+dt,14.f);
        if(idleTime_>=10.f)clip="Idle_LookAround";
    }else idleTime_=0;
    releaseTime_=std::max(0.f,releaseTime_-dt);
    if(gesture!=BlockGesture::None){
        releaseTime_=gesture==BlockGesture::Place?.17f:0;
        placedItem_=usedItem;placedSlot_=p.selected;
    }
    Vector3 hand{};
    bool forging=p.ForgeInReach();
    if(forging){
        bodyYaw_+=std::remainder(p.yaw-bodyYaw_,2*PI)*(1.f-std::exp(-10.f*dt));
        hand=Vector3Subtract(Vector3Transform({.5f,.14f,.5f},forgeHammerPose(p,bodyYaw_)),{p.x,p.y,p.z});
    }
    renderer.PoseTraveler(clip,gesture,poseTime_,dt,bodyYaw_,std::remainder(p.yaw-bodyYaw_,2*PI),p.pitch,p.belt[p.selected].amount>0||(releaseTime_>0&&placedSlot_==p.selected),p.Offhand().amount>0,
        motion.Grounded()&&!p.flying&&!w.mountedDragon&&motion.Swimming()==WaterMotion::Dry?&w:nullptr,forging?&hand:nullptr);
    const bool running=w.mountedDragon?w.riderInput.fast&&w.riderInput.forward>.2f:motion.Sprinting()&&speed>.35f&&!p.flying&&motion.Swimming()==WaterMotion::Dry&&p.stance==Stance::Standing;
    UpdatePlayerCamera(renderer,w,running,dt);
    if(ride_){
        // Keep interaction, audio and damage at the animated rider, including during inversion.
        w.player.x=mountedEye_.x;w.player.y=mountedEye_.y-p.Eye();w.player.z=mountedEye_.z;
    }
    for(auto& chip:chips_)chip.age+=dt;
    std::erase_if(chips_,[](const auto& chip){return chip.age>.48f;});
    footsteps_.Step(w,renderer.FeetOnGround({p.x,p.y,p.z},bodyYaw_),speed,motion.Grounded(),dt);
}

namespace {
bool shaped(Block type){
    return StationPart(type)||type==StoneFragments||MineralIndex(type)>=0||IsStair(type)||IsSlab(type)||IsCactus(type)||IsTorch(type)||IsPlant(type)||IsCanopy(type)||TreePart(type)||IsTrunk(type);
}
Matrix blockPose(const VoxelWorld& world,Cell cell,Block type){
    auto at=MatrixTranslate(float(cell.x),float(cell.y),float(cell.z));
    if(StationPart(type)){
        Cell a=BenchAnchor(cell,type);
        int facing=StationFacing(type);float size=BenchPart(type)?2.f:1.f;
        auto local=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixScale(size,size,size));
        return MatrixMultiply(MatrixMultiply(local,MatrixRotateY(StationFacing(type)*PI*.5f)),MatrixTranslate(a.x+StationWidth(type,facing)*.5f,float(a.y),a.z+StationDepth(type,facing)*.5f));
    }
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
    std::set<std::array<int,4>> seen;
    for(int i=0;i<mesh.vertexCount;i+=3){
        Vector3 p[3];
        for(int j=0;j<3;++j){const float* v=mesh.vertices+3*(i+j);p[j]={v[0],v[1],v[2]};}
        int face=-1;
        if(MineralIndex(type)>=0){
            auto uv=mesh.texcoords+2*i;
            int tile=int(uv[0]*4)+4*int(uv[1]*32);
            if(tile>=70)face=mineralFace(Vector3Subtract(Vector3Scale(Vector3Add(Vector3Add(p[0],p[1]),p[2]),1.f/3.f),{.5f,.5f,.5f}));
        }
        for(auto v:p)
            if(seen.insert({int(std::round(v.x*4096)),int(std::round(v.y*4096)),int(std::round(v.z*4096)),face}).second)
                outlines_[int(type)].push_back({v,face});
    }
}
Matrix RealmView::DisplayPose(const VoxelWorld& w,Cell cell,Block type) const{
    auto pose=blockPose(w,cell,type);
    Cell anchor=StationPart(type)?BenchAnchor(cell,type):cell;
    for(const auto& fx:placements_){
        if(fx.cell!=anchor||fx.age>=PlaceDuration||StationItem(fx.type)!=StationItem(type))continue;
        float t=fx.age/PlaceDuration;
        float size=.65f+.35f*ease(t)+.09f*std::sin(PI*t);
        Matrix local=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixScale(size,size,size));
        local=MatrixMultiply(local,MatrixTranslate(.5f,.13f*(1-t),.5f));
        pose=MatrixMultiply(local,pose);
        break;
    }
    return pose;
}
void RealmView::DrawSelection(const VoxelWorld& w,const Camera3D& camera,Cell cell)const{
    const auto type=w.Get(cell.x,cell.y,cell.z);
    const Color ink{238,209,150,189};
    const Matrix pose=DisplayPose(w,cell,type);
    if(!shaped(type)){
        DrawCubeWires(Vector3Transform({.5f,.5f,.5f},pose),pose.m0*1.004f,pose.m5*1.004f,pose.m10*1.004f,ink);
        return;
    }
    // One projected envelope for the whole model, including disconnected pieces.
    // Keep world coordinates on its rim so the terrain still occludes the line.
    const auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    const auto right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
    const auto up=Vector3CrossProduct(right,forward);
    struct Projected { float u,v,depth;Vector3 world; };
    std::vector<Projected> points;
    std::array<Vector3,6> shifts{};
    if(MineralIndex(type)>=0)for(int f=0;f<6;++f)shifts[f]=mineralOffset(w.recipe.seed,cell,f);
    for(auto sample:type==StoneFragments?fragmentRims_[FragmentForm(w.recipe.seed,cell)]:outlines_[int(StationItem(type))]){
        if(sample.face>=0)sample.position=Vector3Add(sample.position,shifts[sample.face]);
        auto world=Vector3Transform(sample.position,pose),offset=Vector3Subtract(world,camera.position);
        float depth=Vector3DotProduct(offset,forward);
        if(depth<=.001f)continue;
        float divisor=camera.projection==CAMERA_ORTHOGRAPHIC?1.f:depth;
        points.push_back({Vector3DotProduct(offset,right)/divisor,Vector3DotProduct(offset,up)/divisor,depth,world});
    }
    std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){
        return std::tie(a.u,a.v,a.depth)<std::tie(b.u,b.v,b.depth);
    });
    points.erase(std::unique(points.begin(),points.end(),[](const auto& a,const auto& b){return a.u==b.u&&a.v==b.v;}),points.end());
    if(points.size()<3)return;
    std::vector<Projected> rim;
    auto append=[&](const Projected& p,size_t start){
        while(rim.size()>=start+2){
            const auto& a=rim[rim.size()-2];const auto& b=rim.back();
            if((b.u-a.u)*(p.v-a.v)>(b.v-a.v)*(p.u-a.u))break;
            rim.pop_back();
        }
        rim.push_back(p);
    };
    for(const auto& p:points)append(p,0);
    const auto start=rim.size()-1;
    for(auto it=points.rbegin()+1;it!=points.rend();++it)append(*it,start);
    for(size_t i=1;i<rim.size();++i)
        DrawLine3D(Vector3MoveTowards(rim[i-1].world,camera.position,.009f),Vector3MoveTowards(rim[i].world,camera.position,.009f),ink);
}
std::optional<CreatureAim> RealmView::AimedCreature(const VoxelWorld& w,float reach,bool includeAnimals) const{
    auto cam=Follow(w);
    Ray ray{cam.position,Vector3Normalize(Vector3Subtract(cam.target,cam.position))};
    float nearest=reach+Vector3Distance(cam.position,{w.player.x,w.player.y+w.player.Eye(),w.player.z});
    std::optional<CreatureAim> result;
    auto test=[&](CreatureAim mob,Vector3 feet,float radius,float height,const Dragon* dragon=nullptr){
        float limit=reach+(mob.dragon?radius:0.f);
        if(Vector3DistanceSqr({w.player.x,w.player.y,w.player.z},feet)>limit*limit)return;
        auto hit=GetRayCollisionBox(ray,{{feet.x-radius,feet.y,feet.z-radius},{feet.x+radius,feet.y+height,feet.z+radius}});
        if(dragon)if(auto precise=dragonRenderer_.Intersect(*dragon,ray))hit=*precise;
        if(!hit.hit||hit.distance>=nearest)return;
        if(!w.ClearDropPath({cam.position.x,cam.position.y,cam.position.z},{hit.point.x,hit.point.y,hit.point.z}))return;
        if(!w.ClearDropPath({w.player.x,w.player.y+w.player.Eye(),w.player.z},{feet.x,feet.y+height*.5f,feet.z}))return;
        mob.distance=hit.distance;
        if(dragon)mob.label=dragonRenderer_.HeadLabel(*dragon).value_or(mob.label);
        result=mob;nearest=hit.distance;
    };
    if(includeAnimals)for(auto& [id,a]:w.animals)if(a.health>0){
        CreatureAim info{uint32_t(id),false,"Animal",a.health,a.health,{a.x,a.y+1.f,a.z}};
        info.animal=true;test(info,{a.x,a.y,a.z},.4f,1.1f);
    }
    if(!includeAnimals)for(const auto& f:w.fish){
        const auto& kind=FishKinds[f.species];
        float size=f.Growth(),rear=(kind.tail-.02f)*.5f*size;
        float horizontal=rear*std::cos(f.pitch);
        Vector3 center{f.x-horizontal*std::sin(f.yaw),f.y-rear*std::sin(f.pitch),f.z+horizontal*std::cos(f.yaw)};
        CreatureAim info{f.id,false,kind.name,f.health,f.MaxHealth(),center};
        info.fish=true;info.female=f.female;info.stage=f.age<180?"Fry":"Adult";
        info.activity=f.stranded?"Stranded":f.flee>0?"Fleeing":"Swimming";
        float halfHeight=(.12f+.28f*std::abs(std::sin(f.pitch)))*size;
        test(info,{center.x,center.y-halfHeight,center.z},kind.halfWidth*size,2*halfHeight);
    }
    static constexpr const char* activities[]={"Roaming","Noticing a target","Hunting","Attacking","Parrying","Dodging","Stepping back","Rolling","Fleeing","Seeking shelter","Dancing"};
    for(const auto& g:w.goblins){
        CreatureAim info{g.id,false,"Goblin",g.health,Goblin::MaxHealth,{g.x,g.y+1.52f,g.z}};
        info.icon=GoblinEgg;info.weapon=g.weapon;info.activity=activities[int(g.state)];
        test(info,{g.x,g.y,g.z},Goblin::Radius,Goblin::Height);
    }
    for(const auto& d:w.dragons){
        float height=d.BodyHeight();
        static constexpr const char* movement[]={"Resting","Walking","Flapping","Gliding","Diving","Taking off","Landing","Climbing","Hovering","Running","Sitting","Sleeping"};
        CreatureAim info{d.id,true,DragonBreeds[d.breed].name,d.health,Dragon::MaxHealth,{d.x,d.y+height+.15f,d.z}};
        if(d.id==w.mountedDragon)continue;
        info.speeds=d.Speeds(w.recipe.seed);
        info.tamed=d.tamed;info.rideable=d.CanCarry();info.trust=d.trust;info.meals=d.TreatsNeeded(w.recipe.seed);
        info.icon=DragonSpawnItem(d.breed);info.activity=movement[int(d.motion)];info.age=d.age;info.female=d.female;info.stage=d.LifeStage();info.disposition=DragonTemperName(DragonBreeds[d.breed].temper);
        if(d.gaze.focus==DragonFocus::Goblin&&d.age>=12)info.activity="Hunting";
        test(info,{d.x,d.y,d.z},d.BodyRadius(),height,&d);
    }
    return result;
}
std::optional<Vector2> RealmView::DamageLabel(const VoxelWorld& w,const DamageNumber& hit,int width,int height) const{
    Vector3 origin{hit.x,hit.y,hit.z};
    auto offset=Vector3Subtract(origin,drawCamera_.position);
    auto forward=Vector3Subtract(drawCamera_.target,drawCamera_.position);
    if(Vector3LengthSqr(offset)>24.f*24.f||Vector3DotProduct(offset,forward)<=0)return {};
    auto eye=drawCamera_.position;
    if(!w.ClearDropPath({eye.x,eye.y,eye.z},{origin.x,origin.y-.12f,origin.z}))return {};
    origin.y+=.19f+.85f*hit.age;
    auto p=GetWorldToScreenEx(origin,drawCamera_,width,height);
    p.x+=height*.065f*hit.drift*(.3f+hit.age);
    if(p.x<0||p.x>width||p.y<0||p.y>height)return {};
    return p;
}
namespace {
// The board in WoodBench.bbmodel spans (1, 11.3, -7) to (10, 11.3, 2).
// Its 46-texel UV island has a two-texel border around the six-by-six grid.
Vector3 benchWorld(const WorkbenchGrid& grid,float x,float y,float z){
    float unit=grid.kiln||grid.anvil?16.f:12.f;
    Block station=grid.anvil?StoneAnvil:grid.kiln?EarthenKiln:WoodBench;
    if(grid.kiln)y=grid.steel?(y+.2f)*1.3322455f:(y+.1f)*1.2178735f;
    auto p=Vector3Transform({x/unit,y/unit,z/unit},MatrixRotateY(grid.facing*PI*.5f));
    return Vector3Add(p,{grid.anchor.x+StationWidth(station,grid.facing)*.5f,float(grid.anchor.y),grid.anchor.z+StationDepth(station,grid.facing)*.5f});
}
Vector3 benchSurface(const WorkbenchGrid& grid,int index,float u,float v){
    if(grid.anvil){
        if(index==0)return benchWorld(grid,12.6f-5.f*u,16.03f,2.5f-5.f*v);
        if(index==36)return benchWorld(grid,-8.2f-5.5f*u,16.03f,2.75f-5.5f*v);
        int slot=index-1;
        return benchWorld(grid,4.6f-(slot%3+u)*3.1f,16.03f,4.5f-(slot/3+v)*2.9f);
    }
    if(grid.kiln){
        // Both picking and the items follow the horizontal shelf and firebox floors.
        const float shelf=grid.steel?9.f:9.6f;
        if(index==36)return benchWorld(grid,1.2f-u*2.4f,shelf+.025f,-6.45f-v*1.7f);
        int inputs=grid.InputCount();
        if(index<inputs){
            int columns=inputs/2;
            float side=grid.steel?3.45f:3.2f;
            return benchWorld(grid,(columns*.5f-(index%columns+u))*side,shelf+.025f,-.4f-(index/columns+v)*2.9f);
        }
        return benchWorld(grid,(1.f-(index-inputs+u))*3.65f,2.025f,-3.1f-v*3.5f);
    }
    if(index==36)return benchWorld(grid,-4.6f-3.4f*u,11.04f,-3.1f-3.4f*v);
    // Invert Batch::Authored's half-texel inset at the centers of the painted grid lines.
    auto face=[](float texel){return ((texel-.5f)*128.f/127.f-77.f)/46.f;};
    float x=1+9*face(121.5f-7*(index%6+u));
    float z=2-9*face(79.5f+7*(index/6+v));
    return benchWorld(grid,x,11.3f,z);
}
Matrix furnaceOrientation(const WorkbenchGrid& grid){
    const auto& p=grid.anchor;
    return MatrixMultiply(MatrixRotateY(grid.facing*PI*.5f),MatrixTranslate(p.x+.5f,float(p.y),p.z+.5f));
}
Matrix furnaceDoorPose(const WorkbenchGrid& grid){
    constexpr float x=7.f/16,z=-7.4f/16;
    float ease=grid.door*grid.door*(3.f-2.f*grid.door);
    auto swing=MatrixMultiply(MatrixTranslate(-x,0,-z),MatrixRotateY(-104*DEG2RAD*ease));
    return MatrixMultiply(MatrixMultiply(swing,MatrixTranslate(x,0,z)),furnaceOrientation(grid));
}
Vector3 benchEyePosition(const WorkbenchGrid& grid){return grid.anvil?benchWorld(grid,-4.f,43,-12):grid.kiln?benchWorld(grid,-2.2f,19.5f,-42):benchWorld(grid,-1.6f,25.5f,-6.1f);}
Camera3D benchCamera(const WorkbenchGrid& grid,float aspect){
    auto target=grid.anvil?benchWorld(grid,-4.f,16,0):grid.kiln?benchWorld(grid,-2.2f,8.5f,-5.5f):benchWorld(grid,-1.6f,11.3f,-2.5f);
    auto eye=benchEyePosition(grid);
    float span=std::max(1.38f,2.45f/aspect);
    float fov=2*RAD2DEG*std::atan(span/(2*Vector3Distance(eye,target)));
    return {eye,target,{0,1,0},fov,CAMERA_PERSPECTIVE};
}
}
Camera3D RealmView::WorkbenchCamera(const VoxelWorld& w,float aspect,float time){
    const auto& station=w.player.station;
    auto player=Follow(w);
    std::optional<Cell> anchor=station?std::optional<Cell>{station->anchor}:std::nullopt;
    if(anchor!=benchAnchor_){
        benchAnchor_=anchor;
        benchCameraFrom_=drawCamera_.fovy>0?drawCamera_:player;
        benchTravel_=true;
        benchTravelStart_=time;
    }
    auto destination=station?benchCamera(*station,aspect):player;
    if(!benchTravel_)return destination;
    float t=ease((time-benchTravelStart_)/(station?.72f:.55f));
    if(t>=1){benchTravel_=false;return destination;}
    if(t<=0)return benchCameraFrom_;
    auto orientation=[](Camera3D c){
        return QuaternionNormalize(QuaternionFromMatrix(MatrixInvert(GetCameraMatrix(c))));
    };
    auto facing=QuaternionSlerp(orientation(benchCameraFrom_),orientation(destination),t);
    auto eye=Vector3Lerp(benchCameraFrom_.position,destination.position,t);
    eye.y+=.35f*4*t*(1-t);
    return {eye,Vector3Add(eye,Vector3RotateByQuaternion({0,0,-1},facing)),
            Vector3RotateByQuaternion({0,1,0},facing),std::lerp(benchCameraFrom_.fovy,destination.fovy,t),CAMERA_PERSPECTIVE};
}
std::array<Vector2,4> RealmView::WorkbenchSlot(const WorkbenchGrid& grid,int index,int width,int height)const{
    std::array<Vector2,4> points;
    for(int i=0;i<4;++i)points[i]=GetWorldToScreenEx(benchSurface(grid,index,i==1||i==2,i>=2),drawCamera_,width,height);
    return points;
}
std::optional<Vector2> RealmView::WorkbenchLabel(const VoxelWorld& w,Cell anchor,int width,int height)const{
    Block part=w.Get(anchor.x,anchor.y,anchor.z);
    if(!StationPart(part))return {};
    const auto& bounds=itemBounds_[int(StationItem(part))];
    Vector3 top{(bounds.min.x+bounds.max.x)*.5f,bounds.max.y,(bounds.min.z+bounds.max.z)*.5f};
    // Snap to a real corner of the upper surface, even on a slanted chimney or offset shelf.
    const auto& rim=outlines_[int(StationItem(part))];
    if(!rim.empty()){
        auto score=[&](const auto& v){
            Vector3 d=Vector3Subtract(v.position,top);
            return d.x*d.x+d.z*d.z+8.f*d.y*d.y;
        };
        top=std::min_element(rim.begin(),rim.end(),[&](const auto& a,const auto& b){return score(a)<score(b);})->position;
    }
    auto point=Vector3Transform(top,blockPose(w,anchor,part));
    Vector3 delta=Vector3Subtract(point,drawCamera_.position);
    if(Vector3LengthSqr(delta)>12*12||Vector3DotProduct(delta,Vector3Subtract(drawCamera_.target,drawCamera_.position))<=0)return {};
    auto eye=drawCamera_.position;
    if(!w.ClearDropPath({eye.x,eye.y,eye.z},{point.x,point.y,point.z},anchor))return {};
    auto screen=CreatureLabel(point,width,height);
    if(screen.x<0||screen.y<0||screen.x>width||screen.y>height)return {};
    return screen;
}
Vector2 RealmView::CreatureLabel(Vector3 anchor,int width,int height) const{
    return GetWorldToScreenEx(anchor,drawCamera_,width,height);
}
std::optional<Aim> RealmView::Target(const VoxelWorld& w,bool liquids) const {
    const auto c=Follow(w);
    Ray ray{c.position,Vector3Normalize(Vector3Subtract(c.target,c.position))};
    const auto eye=Camera(w.player).position;
    // Pick along the screen center from the player's depth, including during free orbit.
    const float eyeDepth=Vector3DotProduct(Vector3Subtract(eye,ray.position),ray.direction);
    const auto eyePlane=Vector3Add(ray.position,Vector3Scale(ray.direction,eyeDepth));
    const float reachSquared=36.f-Vector3DistanceSqr(eyePlane,eye);
    if(reachSquared<=0.f)return {};
    float nearest=std::sqrt(reachSquared)+std::min(0.f,eyeDepth);
    if(nearest<=0.f)return {};
    if(eyeDepth>0.f)ray.position=eyePlane;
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
            Block meshType=StationItem(b);
            const int form=b==StoneFragments?FragmentForm(w.recipe.seed,q):-1;
            auto bounds=form>=0?fragmentBounds_[form]:itemBounds_[int(meshType)];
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
                hit=GetRayCollisionMesh(ray,form>=0?fragmentMeshes_[form]:held_[int(meshType)],pose);
            }else hit.point=Vector3Transform(hit.point,pose);
            if(!hit.hit)continue;
            float distance=Vector3Distance(ray.position,hit.point);
            if(distance>=nearest)continue;
            if(StationPart(b)){
                auto inside=Vector3Subtract(hit.point,Vector3Scale(hit.normal,.005f));
                Cell part{int(std::floor(inside.x)),int(std::floor(inside.y)),int(std::floor(inside.z))};
                if(StationItem(w.Get(part.x,part.y,part.z))==StationItem(b)&&BenchAnchor(part,w.Get(part.x,part.y,part.z))==BenchAnchor(q,b))q=part;
            }
            Cell adjacent=q;
            auto n=hit.normal;
            if(std::abs(n.y)>=std::max(std::abs(n.x),std::abs(n.z)))adjacent.y+=n.y>0?1:-1;
            else if(std::abs(n.x)>std::abs(n.z))adjacent.x+=n.x>0?1:-1;
            else adjacent.z+=n.z>0?1:-1;
            nearest=distance;aim=Aim{q,adjacent,-1,std::clamp(hit.point.y-q.y,0.f,1.f),hit.point.x-q.x,hit.point.z-q.z};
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
    if(aim&&Vector3DistanceSqr(ray.position,eye)>.01f){
        const auto before=Vector3Add(ray.position,Vector3Scale(ray.direction,std::max(0.f,nearest-.02f)));
        if(!w.ClearDropPath({eye.x,eye.y,eye.z},{before.x,before.y,before.z}))return {};
    }
    return aim;
}
Cell Aim::PlacementCell(const VoxelWorld& w) const{
    Block target=w.Get(solid.x,solid.y,solid.z);
    if(IsPlant(target))return solid;
    if(!BenchPart(target))return adjacent;
    // The tabletop, shelves and legs share a two-cell-wide footprint.
    Cell a=BenchAnchor(solid,target);
    Cell result=adjacent;
    if(result.x>=a.x&&result.x<a.x+2&&result.y>=a.y&&result.y<a.y+2&&result.z>=a.z&&result.z<a.z+2){
        result.x+=adjacent.x-solid.x;result.y+=adjacent.y-solid.y;result.z+=adjacent.z-solid.z;
    }
    return result;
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
    ReflectiveSurfaces surfaceAreas;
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
        if(IsSlab(type)&&SlabBase(type)==Block::Grass)instanceTint(pose,BlendedVegetation(p.x+.5f,p.z+.5f,false,[&](int x,int z){return snapshot.At(x,z).habitat;}));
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
    if(terrainFence_)gfx::Release(terrainFence_);terrainFence_=nullptr;uploadedTerrain_=false;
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
    if(terrainFence_&&gfx::Ready(terrainFence_)){
        gfx::Release(terrainFence_);terrainFence_=nullptr;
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
            if(patch.survey)RememberSurvey(w,it->pos,*patch.survey);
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

void RealmView::Landscape(TitleScene& renderer,const VoxelWorld& w,float time,const GraphicsSettings& settings,bool highlight,Vector4 handMotion,int passage,float age,bool showSelection,Block benchPreview,bool placeFirst){
    GoblinRagdoll::Contacts contacts;
    if(w.goblinCorpses.size()+w.dragonCorpses.size()>1){
        goblinRenderer_.GatherCorpseContacts(contacts);dragonRenderer_.GatherCorpseContacts(contacts);
    }
    goblinRenderer_.UpdateCorpses(w,&contacts);
    dragonRenderer_.UpdateCorpses(w,&contacts);
    dragonRenderer_.Collect(w.dragons,w.player.x,w.player.z);
    if(settings.rayShadows&&renderer.Hardware().NeedsGeometry(rayRevision_)){
        std::vector<float> surface;
        for(const auto& mesh:land_)for(int i=0;i<mesh.vertexCount;i+=3){
            int tile=int(mesh.texcoords[i*2]*4)+4*int(mesh.texcoords[i*2+1]*32);
            if(mesh.tangents[i*4+3]<0||(tile>=7&&tile<=11)||tile==23||tile==24||(tile>=26&&tile<=36))continue;
            const float* v=mesh.vertices+i*3;surface.insert(surface.end(),v,v+9);
        }
        renderer.Hardware().Geometry(rayRevision_,surface);
    }
    auto viewportSize=settings.Viewport();
    auto camera=WorkbenchCamera(w,viewportSize.width/viewportSize.height,time);
    auto& p=w.player;Vector3 feet{p.x,p.y,p.z};
    if(passage>0){
        float t=1-ease((age-1.68f)/(genesis::Arrival-1.68f));
        Vector3 away{-std::sin(p.yaw),0,std::cos(p.yaw)};
        Vector3 anchor=Vector3Add(feet,{0,1.04f,0});
        Vector3 wanted=Vector3Add(anchor,Vector3Add(Vector3Scale(away,3.8f),{1.25f,1.32f,.1f}));
        Vector3 safe=anchor;
        for(int i=1;i<=45;++i){auto q=Vector3Lerp(anchor,wanted,i/45.f);
            if(IsSolid(w.BodyMaterial(int(std::floor(q.x)),int(std::floor(q.y)),int(std::floor(q.z)))))break;safe=q;}
        const auto gaze=Vector3Add(camera.position,Vector3Normalize(Vector3Subtract(camera.target,camera.position)));
        camera.position=Vector3Lerp(camera.position,safe,t);camera.target=Vector3Lerp(gaze,anchor,t);
    }else if(passage<0){
        float lift=ease(age/genesis::DeathSky),pull=ease(age/.95f);
        Vector3 start=deathCamera_.position;
        Vector3 end=Vector3Add(feet,{-std::sin(p.yaw+.32f)*3.3f,2.8f,std::cos(p.yaw+.32f)*3.3f});
        camera.position=Vector3Lerp(start,end,pull);camera.position.y+=lift*14.f;
        auto gaze=Vector3Lerp(Vector3Add(start,Vector3Normalize(Vector3Subtract(deathCamera_.target,start))),Vector3Add(feet,{0,.62f,0}),pull);
        gaze=Vector3Lerp(gaze,Vector3Add(camera.position,{.28f,2,-.39f}),ease((age-1.85f)/1.55f));
        camera.target=gaze;
    }
    if(passage==0&&hammerKickAge_<.22f){
        const float t=hammerKickAge_,fade=1.f-t/.22f;
        const float kick=hammerKickStrength_*fade*fade;
        const auto forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        const auto right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
        const auto offset=Vector3Add(Vector3Scale(camera.up,-.040f*kick*std::sin(72.f*t)),
                                     Vector3Scale(right,.012f*kick*std::sin(111.f*t)));
        camera.position=Vector3Add(camera.position,offset);
        camera.target=Vector3Add(camera.position,Vector3RotateByAxisAngle(forward,right,-.014f*kick*std::sin(72.f*t)));
    }
    if(!w.plasmaBursts.empty()){
        Vector3 offset{};
        for(const auto& burst:w.plasmaBursts){
            float fade=std::max(0.f,1-burst.age/.58f);
            float strength=.045f*burst.radius*fade*fade*std::max(0.f,1-Vector3Distance(camera.position,{burst.x,burst.y,burst.z})/30);
            offset.x+=strength*std::sin(burst.age*86);offset.y+=strength*std::sin(burst.age*111);
        }
        camera.position=Vector3Add(camera.position,offset);camera.target=Vector3Add(camera.target,offset);
    }
    bool bodyView=!p.station&&(settings.bodyView||ride_.has_value()||p.ForgeInReach())&&passage==0&&distance_<.4f;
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
    bool burning=w.FirePitLit();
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
    const Block handItems[]={p.belt[p.selected].type,p.Offhand().type};
    const bool twoTorches=IsTorch(handItems[0])&&IsTorch(handItems[1]);
    const int placedTorches=std::min<int>(twoTorches?7:8,int(torchCells.size()));
    int torches=placedTorches;
    TitleScene::LocalLights lights{};
    auto plasmaLights=plasmaEffects_.Lights(w,dragonRenderer_,camera.position);
    std::copy(plasmaLights.begin(),plasmaLights.end(),lights.begin()+TitleScene::PlasmaLightSlot);
    for(int i=0;i<torches;++i){
        const auto source=Vector3Add(torchWick(w,torchCells[i]),{0,.1f,0});
        lights[i]={source.x,source.y,source.z,8};
    }
    std::vector<std::pair<float,Vector3>> kilns;
    for(const auto& [key,grid]:w.Workbenches())if(grid->kiln&&grid->remaining>0){
        auto mouth=benchWorld(*grid,0,5,-8.1f);
        float distance=Vector3DistanceSqr(camera.position,mouth);
        if(distance<24*24)kilns.emplace_back(distance,mouth);
    }
    std::sort(kilns.begin(),kilns.end(),[](auto& a,auto& b){return a.first<b.first;});
    for(auto& [distance,mouth]:kilns){
        if(torches>=(twoTorches?7:8))break;
        lights[torches++]={mouth.x,mouth.y,mouth.z,4.3f};
    }
    const float eyeDistance=Vector3Distance(camera.position,Camera(p).position);
    const bool closeHandView=highlight&&!bodyView&&eyeDistance<.42f;
    const bool external=eyeDistance>.77f;
    struct LitHand{bool foreground=false,flame=false;int lightSlot=-1;FirstPersonPose pose{};Vector3 wick{};};
    LitHand lit[2]{};
    for(int side=0;side<2;++side){
        Block item=handItems[side];
        if(!worldLitHand(item))continue;
        auto& hand=lit[side];
        hand.foreground=closeHandView;
        if(external||bodyView){
            Matrix grip{};
            if(!renderer.TravelerGrip(ride_?Vector3{}:feet,ride_?0:bodyYaw_,grip,side==1))continue;
            hand.pose.item=HeldItemPose(item,grip,ride_?PI:PI-bodyYaw_);
            if(ride_)hand.pose.item=MatrixMultiply(hand.pose.item,riderFrame_);
        }else{
            auto view=settings.Viewport();
            auto pose=firstPersonPose(item,view.width/view.height,time,handMotion,side==1);
            const float spread=std::tan(camera.fovy*.5f*DEG2RAD)/std::tan(25*DEG2RAD);
            auto world=MatrixInvert(GetCameraMatrix(camera));
            auto wick=Vector3Transform({.5f,.79f,.5f},pose.item);
            auto projected=Vector3Subtract(Vector3Transform({wick.x*spread,wick.y*spread,wick.z},world),camera.position);
            float size=.55f;
            for(int i=1;i<=12;++i){
                auto q=Vector3Add(camera.position,Vector3Scale(projected,.55f*i/12));
                if(IsSolid(w.BodyMaterial(int(std::floor(q.x)),int(std::floor(q.y)),int(std::floor(q.z))))){size=std::max(.06f,(i-1)*.55f/12);break;}
            }
            world=MatrixMultiply(MatrixScale(size*spread,size*spread,size),world);
            hand.pose={MatrixMultiply(pose.arm,world),MatrixMultiply(pose.item,world)};
        }
        hand.wick=Vector3Transform({.5f,.79f,.5f},hand.pose.item);
        hand.flame=IsTorch(item)&&!PlayerMotion::Underwater(w,hand.wick.x,hand.wick.y,hand.wick.z);
        if(hand.flame){
            const Vector4 flameLight{hand.wick.x,hand.wick.y+.08f,hand.wick.z,8.f};
            hand.lightSlot=lights[8].w>0?torches++:8;
            lights[hand.lightSlot]=flameLight;
        }
    }
    ReflectionAreas reflectionWeights;
    bool visibleWater=immersion>0;
    if(immersion<=0){
        auto viewport=settings.Viewport();
        float aspect=viewport.width/viewport.height;
        Frustum clip(MatrixMultiply(GetCameraMatrix(camera),MatrixPerspective(camera.fovy*DEG2RAD,aspect,.01,1000.)));
        auto weigh=[&](const ReflectiveSurfaces& areas,BoundingBox bounds){
            if(!visible(bounds,clip))return;
            visibleWater=true;
            for(auto [height,surface]:areas){
                int area=surface.ice+(settings.waterReflection?surface.water:0);
                if(!area||height>=camera.position.y)continue;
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
        if(settings.puddleRadius&&settings.puddleReflection)weather_.AddReflectionWeights(camera,aspect,reflectionWeights);
    }
    TitleScene::WaterGeometry drawWater;
    if(visibleWater||(settings.puddleRadius&&weather_.HasPuddles())||!reflectionWeights.empty()||weather_.NeedsDepthCopy())drawWater=[&](Shader shader){
        Material mat=terrain_;mat.shader=shader;rlDisableBackfaceCulling();
        Frustum clip(MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection()));
        for(auto& [pos,patch]:distant_){
            auto wanted=sceneryWanted_.find(pos);
            if(wanted!=sceneryWanted_.end()&&patch.water.vaoId&&visible(patch.bounds,clip))DrawMesh(patch.water,mat,MatrixIdentity());
        }
        for(int i=0;i<Grid*Grid;++i)if(nearby(i)&&waterOrigins_[i]==w.ChunkOrigin(i)&&water_[i].vaoId&&visible(waterBounds_[i],clip))DrawMesh(water_[i],mat,MatrixIdentity());
        rlEnableBackfaceCulling();
    };
    const float leafRange=settings.leafDensity?float(settings.leafRadius):0.f;
    const Vector4 canopyLod{camera.position.x,camera.position.y,camera.position.z,leafRange};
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
    std::vector<Matrix> spearCores;
    auto drawItemMesh=[&](Block item,Material mat,Matrix pose,TitleScene::Pass pass){
        if(item!=DragonStaff){DrawMesh(held_[int(item)],mat,pose);return;}
        dragonSpear_.Draw(mat.shader,pose,time);
        if(pass==TitleScene::Pass::Opaque)spearCores.push_back(pose);
    };
    std::function<void()> bloomOnly;
    struct LitKiln{const WorkbenchGrid* grid;Vector3 chimney,wind;float clock;uint32_t seed;};
    std::vector<LitKiln> visibleKilns;
    Frustum kilnClip(MatrixMultiply(GetCameraMatrix(camera),MatrixPerspective(camera.fovy*DEG2RAD,viewportSize.width/viewportSize.height,.01,1000.)));
    for(const auto& [id,grid]:w.Workbenches()){
        if(!grid->kiln||grid->remaining<=0)continue;
        auto chimney=benchWorld(*grid,grid->steel?-1.f:0.f,24,grid->steel?3.f:0.f);
        if(Vector3DistanceSqr(chimney,camera.position)>64*64||!kilnClip.intersects(chimney,6))continue;
        auto air=w.AirVelocity(chimney.x,chimney.y,chimney.z);
        visibleKilns.push_back({grid.get(),chimney,{air[0],air[1],air[2]},time+float(id%113),uint32_t(id)});
    }
    std::function<void(bool)> drawSmoke;
    if(!visibleKilns.empty())drawSmoke=[&](bool layer){
        std::vector<ForgeEffects::Puff> puffs;
        for(const auto& k:visibleKilns)forgeEffects_.AppendSmoke(puffs,camera,k.chimney,k.wind,renderer.SceneDaylight(),k.clock,k.seed);
        forgeEffects_.DrawSmoke(puffs,camera,layer);
    };
    if(handItems[0]==DragonStaff||handItems[1]==DragonStaff||(releaseTime_>0&&placedItem_==DragonStaff)||
       std::any_of(w.drops.begin(),w.drops.end(),[](const auto& drop){return drop.kind==DragonStaff;})){
        bloomOnly=[&]{for(const auto& pose:spearCores)dragonSpear_.DrawGlow(pose,time);};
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
                integer(shader,"distantTorchLight",int(torchCells.size())>placedTorches);
                SetShaderValue(shader,GetShaderLocation(shader,"carriedLight"),&lights[8],SHADER_UNIFORM_VEC4);
                integer(shader,"torchLightCount",torches);
                if(torches)SetShaderValueV(shader,GetShaderLocation(shader,"torchLights"),lights.data(),SHADER_UNIFORM_VEC4,torches);
            }
            const Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
            Frustum clip(vp);
            rlDisableBackfaceCulling();
            const Matrix identity=MatrixIdentity();
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MVP],vp);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_PROJECTION],rlGetMatrixProjection());
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MODEL],identity);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_NORMAL],identity);
            const Vector4 white{1,1,1,1};
            SetShaderValue(shader,shader.locs[SHADER_LOC_COLOR_DIFFUSE],&white,SHADER_UNIFORM_VEC4);
            integer(shader,"texture0",0);
            rlActiveTextureSlot(0);rlEnableTexture(atlas_.id);
            std::vector<int> starts;
            std::vector<int> counts;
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
                gfx::Ranges(starts,counts,mesh.indices!=nullptr);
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
            SetShaderValue(shader,GetShaderLocation(shader,"canopyLod"),&canopyLod,SHADER_UNIFORM_VEC4);
            for(const auto& surface:surfaces){
                bindOre(*surface.glow);drawSurface(*surface.mesh,*surface.bounds,*surface.ranges);
            }
            rlDisableVertexArray();rlActiveTextureSlot(0);rlDisableTexture();rlDisableShader();
            bindOre(emptyGlow);
            for(auto q:torchCells){
                Vector3 center{q.x+.5f,q.y+.5f,q.z+.5f};
                if(!clip.intersects(center,1)||!nearSource(center,1))continue;
                if(shaking_&&q==*shaking_)continue;
                Block torch=w.Get(q.x,q.y,q.z);
                DrawMesh(held_[int(torch)],mat,DisplayPose(w,q,torch));
            }
            for(const auto& d:w.dragons){
                Vector3 center{d.x,d.y+1,d.z};
                if(Vector3DistanceSqr(center,camera.position)<280.f*280.f&&clip.intersects(center,14)&&nearSource(center,14))
                    dragonRenderer_.Draw(d,mat,w);
            }
            for(const auto& c:w.dragonCorpses){
                auto center=dragonRenderer_.CorpseCenter(c.pose.id);
                if(clip.intersects(center,16)&&nearSource(center,16))dragonRenderer_.DrawCorpse(c,mat);
            }
            for(const auto& nest:w.nests){
                Vector3 center{nest.x+.5f,nest.y+.5f,nest.z+.5f};
                if(clip.intersects(center,1)&&nearSource(center,1))
                    dragonRenderer_.DrawNest(nest,mat);
            }
            for(const auto& f:w.fish){
                Vector3 center{f.x,f.y,f.z};
                if(Vector3DistanceSqr(center,camera.position)<80*80&&clip.intersects(center,1.2f)&&nearSource(center,1.2f))
                    fishRenderer_.Draw(f,mat);
            }
            for(const auto& eggs:w.fishRoe){
                Vector3 center{eggs.x,eggs.y,eggs.z};
                if(Vector3DistanceSqr(center,camera.position)<32*32&&clip.intersects(center,.2f)&&nearSource(center,.2f))
                    fishRenderer_.DrawRoe(eggs,mat);
            }
            for(const auto& goblin:w.goblins){
                Vector3 center{goblin.x,goblin.y+.8f,goblin.z};
                if(Vector3DistanceSqr(center,camera.position)>85.f*85.f||!clip.intersects(center,1.6f)||!nearSource(center,1.6f))continue;
                const Mesh* weapon=goblin.weapon==Block::Air?nullptr:&held_[int(goblin.weapon)];
                goblinRenderer_.Draw(goblin,mat,weapon);
            }
            for(const auto& corpse:w.goblinCorpses){
                auto center=goblinRenderer_.CorpseCenter(corpse.pose.id);
                if(clip.intersects(center,1.7f)&&nearSource(center,1.7f))goblinRenderer_.DrawCorpse(corpse.pose.id,mat);
            }
            if(!depth)for(const auto& orb:w.experienceOrbs)
                if(clip.intersects({orb.x,orb.y,orb.z},.3f))goblinRenderer_.DrawOrb(orb,mat);
            for(const auto& bush:w.Tumbleweeds()){
                Vector3 center{bush.x,bush.y+.4f,bush.z};
                if(Vector3DistanceSqr(center,camera.position)<90.f*90.f&&clip.intersects(center,1.f)&&nearSource(center,1.f))
                    DrawMesh(tumbleweedMesh_,mat,tumbleweedPose(bush));
            }
            for(const auto& b:w.debris){
                // Release time encodes a stable random byte from the source block, including in saved worlds.
                int seed=int(std::lround((b.release-1.1f)/.012f));
                unsigned rank=(unsigned(seed)*149u+37u)&255u;
                if(!settings.debrisEffects||rank*100u>=unsigned(settings.debrisDensity)*256u)continue;
                if(!clip.intersects({b.x,b.y,b.z},2)||!nearSource({b.x,b.y,b.z},1)||std::hypot(b.x-p.x,b.z-p.z)>range+3)continue;
                auto spin=MatrixRotateXYZ({b.age*1.8f,b.age*2.5f,b.age*.65f});
                auto pose=MatrixMultiply(MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),spin),MatrixTranslate(b.x,b.y,b.z));
                DrawMesh(held_[int(b.type)],mat,pose);
            }
            for(const auto& f:w.plasmaFragments){
                Vector3 at{f.position[0],f.position[1],f.position[2]};
                if(!clip.intersects(at,f.size)||!nearSource(at,f.size)||Vector3DistanceSqr(at,camera.position)>100.f*100.f)continue;
                float scale=f.size*std::clamp((f.lifetime-f.age)*5.f,0.f,1.f);
                auto chunk=MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),MatrixScale(scale,scale*.81f,scale*.9f));
                auto spin=MatrixRotateXYZ({f.spin*f.age,.64f*f.spin*f.age,.37f*f.spin*f.age});
                DrawMesh(held_[int(f.material)],mat,MatrixMultiply(MatrixMultiply(chunk,spin),MatrixTranslate(at.x,at.y,at.z)));
            }
            for(const auto& fx:placements_){
                if(fx.age>=PlaceDuration||IsTorch(fx.type)||shaking_==fx.cell)continue;
                auto [x,y,z]=fx.cell;
                if(fx.type==Block::Water?w.Water(x,y,z)<=0:fx.type==TerrainLava?w.Lava(fx.cell)<=0:w.Get(x,y,z)!=fx.type)continue;
                Block meshType=StationItem(fx.type);
                if(PairedSlab(fx.type)&&IsSlab(fx.previous)){
                    DrawMesh(held_[int(fx.previous)],mat,blockPose(w,fx.cell,fx.previous));
                    meshType=SlabState(fx.previous,SlabForm(int(FormOf(fx.previous))^1));
                }
                if(!held_[int(meshType)].vaoId)continue;
                DrawMesh(fx.type==StoneFragments?fragmentMeshes_[FragmentForm(w.recipe.seed,fx.cell)]:held_[int(meshType)],mat,DisplayPose(w,fx.cell,fx.type));
            }
            for(const auto& [key,grid]:w.Workbenches()){
                auto center=benchSurface(*grid,grid->anvil?5:grid->kiln?0:15,.5f,.5f);
                if(!clip.intersects(center,2)||!nearSource(center,2))continue;
                if(grid->kiln){
                    bool placing=std::any_of(placements_.begin(),placements_.end(),[&](const auto& fx){return fx.cell==grid->anchor&&fx.age<PlaceDuration;});
                    if(grid->steel&&!placing)DrawMesh(furnaceDoor_,mat,furnaceDoorPose(*grid));
                    if(grid->remaining>0){
                        auto logs=furnaceOrientation(*grid);
                        if(grid->steel){
                            float ratio=1.3322455f/1.2178735f;
                            logs=MatrixMultiply(MatrixMultiply(MatrixScale(1,ratio,1),MatrixTranslate(0,.1f*1.3322455f/16,0)),logs);
                        }
                        DrawMesh(kilnWood_,mat,logs);
                    }
                }
                if(Vector3DistanceSqr(center,camera.position)>32*32)continue;
                const auto benchEye=benchEyePosition(*grid);
                if(grid->anvil&&grid->pattern>=0){
                    auto pos=grid->Contact();
                    auto size=forgeStockScale(*grid);
                    auto blank=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixScale(size.x,size.y,size.z));
                    blank=MatrixMultiply(blank,MatrixRotateY(grid->facing*PI*.5f));
                    DrawMesh(held_[int(IronIngot)],mat,MatrixMultiply(blank,MatrixTranslate(pos[0],pos[1],pos[2])));
                }
                for(int i=0;i<=36;++i){
                    if(!grid->Visible(i))continue;
                    const Stack& slot=grid->slots[i];
                    bool output=i==36;
                    Block item=slot.amount?slot.type:(output&&grid==p.station?benchPreview:Block::Air);
                    if(item==Block::Air||(output&&grid->remaining>0))continue;
                    auto at=benchSurface(*grid,i,.5f,.5f);
                    const auto bounds=itemBounds_[int(item)];
                    auto extent=Vector3Subtract(bounds.max,bounds.min);
                    auto midpoint=Vector3Scale(Vector3Add(bounds.min,bounds.max),.5f);
                    bool flat=extent.y>1.35f*std::max(extent.x,extent.z);
                    auto pose=MatrixTranslate(-midpoint.x,-midpoint.y,-midpoint.z);
                    if(flat){pose=MatrixMultiply(pose,MatrixRotateX(PI*.5f));std::swap(extent.y,extent.z);}
                    const float turn=output?time*.72f:.12f;
                    const float slotWidth=Vector3Distance(benchSurface(*grid,i,0,0),benchSurface(*grid,i,1,0));
                    const float slotDepth=Vector3Distance(benchSurface(*grid,i,0,0),benchSurface(*grid,i,0,1));
                    const float c=std::abs(std::cos(turn)),sn=std::abs(std::sin(turn));
                    // Fit the projected footprint. The rotating result keeps the same scale throughout its turn.
                    float footprintX=output?std::hypot(extent.x,extent.z):c*extent.x+sn*extent.z;
                    float footprintZ=output?std::hypot(extent.x,extent.z):sn*extent.x+c*extent.z;
                    if(output)footprintZ=footprintZ*std::cos(26*DEG2RAD)+extent.y*std::sin(26*DEG2RAD);
                    const float scale=.91f*std::min(slotWidth/std::max(.001f,footprintX),slotDepth/std::max(.001f,footprintZ));
                    pose=MatrixMultiply(pose,MatrixScale(scale,scale,scale));
                    float height=.002f+scale*.5f*extent.y;
                    pose=MatrixMultiply(pose,MatrixRotateY(turn));
                    if(output){
                        constexpr float tilt=26*DEG2RAD;
                        pose=MatrixMultiply(pose,MatrixRotateX(tilt));
                        float depth=std::abs(std::sin(turn))*extent.x+std::abs(std::cos(turn))*extent.z;
                        height=.018f+.008f*std::sin(time*2.8f)+scale*.5f*(extent.y*std::cos(tilt)+depth*std::sin(tilt));
                    }
                    pose=MatrixMultiply(pose,MatrixRotateY(grid->facing*PI*.5f));
                    // Center the elevated mesh on the same viewing ray as the painted slot.
                    if(grid->kiln||grid->anvil)at.y+=height;
                    else at=Vector3Lerp(at,benchEye,height/(benchEye.y-at.y));
                    drawItemMesh(item,mat,MatrixMultiply(pose,MatrixTranslate(at.x,at.y,at.z)),pass);
                }
            }
            for(const auto& d:w.drops){
                if(!clip.intersects({d.x,d.y,d.z},1)||!nearSource({d.x,d.y,d.z},1))continue;
                if(std::hypot(d.x-p.x,d.z-p.z)>range+2)continue;
                float bob=.028f*std::sin(d.age*2.8f);
                auto local=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),MatrixScale(.29f,.29f,.29f));
                auto at=MatrixMultiply(MatrixRotateY(d.age*.85f),MatrixTranslate(d.x,d.y+.043f+bob,d.z));
                drawItemMesh(d.kind,mat,MatrixMultiply(local,at),pass);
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
            // Only touched plants need per-card instance transforms. The entire
            // field still uses the combined density mesh for undisturbed plants.
            std::map<std::pair<int,size_t>,std::vector<Matrix>> pressedGrass;
            leafInstances_.resize(leafCards_.size());
            for(auto& card:leafInstances_)for(auto& poses:card)poses.clear();
            auto addLeafCards=[&](float distance,int turn,int mask,int species,const Matrix& pose,const BentPlant* contact=nullptr){
                float proximity=std::clamp(2.f*(1.f-distance/std::max(1.f,leafRange)),0.f,1.f);
                float fraction=proximity*settings.leafDensity*.01f;
                auto primary=sparseLeafCards_[turn][mask];
                for(size_t j=0;j<leafCards_.size();++j){
                    if(fraction<1.f&&mask!=63&&!(leafCards_[j].sides[turn]&mask))continue;
                    if(int(j)!=primary[0]&&!(int(j)==primary[1]&&settings.leafDensity>=50)&&
                       (Hash(int(j),turn,87)&65535)>=65536.f*fraction)continue;
                    auto& instance=leafInstances_[j][species].emplace_back(pose);
                    if(contact)ApplyFoliageBend(instance,contact->cards[j]);
                }
            };
            auto addCanopy=[&](const std::vector<CanopyCell>& cells){
                if(leafRange<=0)return;
                for(const auto& leaf:cells){
                    auto cell=leaf.pos;Vector3 center{cell.x+.5f,cell.y+.5f,cell.z+.5f};
                    float distance=Vector3Distance(center,camera.position);if(distance>=leafRange)continue;
                    if(!clip.intersects(center,leafExtent_*1.733f)||!nearSource(center,leafExtent_*1.733f))continue;
                    auto pose=canopyRotation(leaf.turn);
                    pose.m12+=center.x;pose.m13+=float(cell.y);pose.m14+=center.z;
                    pose.m3=leaf.tint.r/255.f;pose.m7=leaf.tint.g/255.f;pose.m11=leaf.tint.b/255.f;
                    auto species=canopySpeciesIndex(leaf.type);
                    auto bend=foliageBends_.find(VoxelWorld::Key(cell.x,cell.y,cell.z));
                    addLeafCards(distance,leaf.turn,leaf.exposed,species,pose,
                                 bend!=foliageBends_.end()&&bend->second.type==leaf.type?&bend->second:nullptr);
                }
            };
            auto addInstances=[&](auto& out,const auto& poses,Block type){
                const auto& b=itemBounds_[int(type)];
                Vector3 extent{std::max(std::abs(b.min.x),std::abs(b.max.x)),std::max(std::abs(b.min.y),std::abs(b.max.y)),std::max(std::abs(b.min.z),std::abs(b.max.z))};
                float radius=Vector3Length(extent)+.9f;
                for(const auto& pose:poses){
                    Vector3 at{pose.m12,pose.m13,pose.m14};
                    if(!clip.intersects(at,radius)||!nearSource(at,radius))continue;
                    if(IsPlant(type)&&!foliageBends_.empty()){
                        auto root=Vector3Transform({.5f,0,.5f},pose);
                        auto bend=foliageBends_.find(VoxelWorld::Key(int(std::floor(root.x)),int(std::floor(root.y)),int(std::floor(root.z))));
                        if(bend!=foliageBends_.end()&&bend->second.type==type){
                            int kind=PlantIndex(type);
                            size_t total=contactPlanes_[kind].size(),levels=grassVariants_[kind].size();
                            if(total==0){
                                auto& instance=out.emplace_back(pose);
                                ApplyFoliageBend(instance,bend->second.cards.front());
                                continue;
                            }
                            size_t level=(levels*settings.grassDensity+50)/100;
                            size_t count=level<levels?1+level*(total-1)/levels:total;
                            for(size_t j=0;j<count;++j){
                                size_t index=j*total/count;
                                auto& instance=pressedGrass[{kind,index}].emplace_back(pose);
                                ApplyFoliageBend(instance,bend->second.cards[index]);
                            }
                            continue;
                        }
                    }
                    out.push_back(pose);
                }
            };
            std::map<Block,std::vector<Matrix>> visibleTrees;
            for(int i=0;i<Grid*Grid;++i){
                auto bounds=landBounds_[i];bounds.max.y+=2.f;
                if(!nearby(i)||meshOrigins_[i]!=w.ChunkOrigin(i)||!land_[i].vaoId||!visible(bounds,clip,leafExtent_+1.f))continue;
                addCanopy(canopies_[i]);
                for(const auto& [type,parts]:branches_[i])addInstances(visibleTrees[type],parts,type);
                for(int kind=0;kind<PlantCount;++kind){
                    addInstances(visiblePlants[kind],vegetation_[i][kind],PlantBlock(kind));
                }
            }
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
                    float distance=Vector3Distance(center,camera.position);
                    const auto mask=fallingExposure[t][i-tree.first];
                    bool detailed=canopy&&mask&&distance<leafRange;
                    if(detailed)local=MatrixMultiply(MatrixMultiply(canopyRotation(cell),MatrixTranslate(0,-.5f,0)),MatrixScale(size,size,size));
                    Matrix pose=MatrixMultiply(MatrixMultiply(local,rotation),MatrixTranslate(center.x,center.y,center.z));
                    if(!canopy){visibleTrees[type].push_back(pose);continue;}
                    if(type==ForestPiece(TreeSpecies::Cherry,1))pose.m3=pose.m7=pose.m11=1;
                    else instanceTint(pose,BlendedVegetation(cell.x+.5f,cell.z+.5f,true,[&](int x,int z){return w.At(x,z).habitat;}));
                    const auto species=canopySpeciesIndex(type);
                    if(detailed){
                        addLeafCards(distance,variation&15,mask,species,pose);
                    }else if(mask||distance<leafRange)fallingCubes[species].push_back(pose);
                }
            }
            for(const auto* patch:visibleScenery){
                addCanopy(patch->canopy);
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
            for(int kind=0;kind<PlantCount;++kind)if(!visiblePlants[kind].empty()){
                auto& variants=grassVariants_[kind];
                size_t level=(variants.size()*settings.grassDensity+50)/100;
                auto mesh=level<variants.size()?variants[level]:held_[int(PlantBlock(kind))];
                DrawMeshInstanced(mesh,instanced,visiblePlants[kind].data(),int(visiblePlants[kind].size()));
            }
            for(auto& [card,instances]:pressedGrass)
                DrawMeshInstanced(contactPlanes_[card.first][card.second],instanced,instances.data(),int(instances.size()));
            for(size_t j=0;j<leafInstances_.size();++j)for(size_t species=0;species<canopySpecies.size();++species){
                auto& poses=leafInstances_[j][species];
                if(!poses.empty())DrawMeshInstanced(leafCards_[j].species[species],instanced,poses.data(),int(poses.size()));
            }
            std::map<int,std::vector<Matrix>> coarseBranches;
            for(auto& [type,items]:visibleTrees){
                if(TreePart(type)){
                    auto split=std::partition(items.begin(),items.end(),[&](const Matrix& pose){
                        return Vector3DistanceSqr(Vector3Transform({.5f,.5f,.5f},pose),camera.position)<settings.branchRadius*settings.branchRadius;
                    });
                    auto& cubes=coarseBranches[barkTile(type)];
                    cubes.insert(cubes.end(),split,items.end());items.erase(split,items.end());
                }
                if(!items.empty())DrawMeshInstanced(held_[int(type)],instanced,items.data(),int(items.size()));
            }
            for(auto& [tile,items]:coarseBranches)if(!items.empty())
                DrawMeshInstanced(branchCubes_.at(tile),instanced,items.data(),int(items.size()));
            for(size_t i=0;i<fallingCubes.size();++i)if(!fallingCubes[i].empty())
                DrawMeshInstanced(leafCubes_[i],instanced,fallingCubes[i].data(),int(fallingCubes[i].size()));
            integer(shader,"instancedPlants",0);
            rlEnableBackfaceCulling();
            Vector3 feet{w.player.x,w.player.y,w.player.z};
            bool external=Vector3Distance(camera.position,Camera(w.player).position)>.77f;
            const int casterLight=pointDepth?renderer.ShadowSourceSlot():-1;
            const bool viewTorch=casterLight>=0&&closeHandView&&
                (casterLight==lit[0].lightSlot||casterLight==lit[1].lightSlot);
            if(!p.station&&(pass!=TitleScene::Pass::Opaque || external || bodyView)&&nearSource({feet.x,feet.y+1,feet.z},1.6f)){
                bool clipBody=pass==TitleScene::Pass::Opaque&&bodyView;
                if(clipBody)integer(shader,"insideBody",1);
                integer(shader,"tileAtlas",0);integer(shader,"foliage",0);
                if(!depth)integer(shader,"worldSurface",0);
                if(!depth)integer(shader,"travelerSkin",1);
                // The first-person flame can be inside the hidden third-person avatar.
                if(!viewTorch)renderer.DrawTraveler(shader,ride_?Vector3{}:feet,ride_?0:bodyYaw_,clipBody,ride_?&riderFrame_:nullptr);
                if(!depth)integer(shader,"travelerSkin",0);
                if(ride_)DrawReins(renderer,shader);
                for(int side=0;side<2;++side){
                    if(casterLight>=0&&casterLight==lit[side].lightSlot)continue;
                    Block item=handItems[side];
                    if(side==0&&item==Block::Air&&releaseTime_>0&&placedSlot_==w.player.selected)item=placedItem_;
                    Matrix grip{};
                    if(item==Block::Air||!renderer.TravelerGrip(ride_?Vector3{}:feet,ride_?0:bodyYaw_,grip,side==1))continue;
                    integer(shader,"tileAtlas",1);
                    Matrix shape=side==0&&p.ForgeInReach()?forgeHammerPose(p,bodyYaw_):HeldItemPose(item,grip,ride_?PI:PI-bodyYaw_);
                    if(ride_)shape=MatrixMultiply(shape,riderFrame_);
                    if(IsCanopy(item)||IsPlant(item))rlDisableBackfaceCulling();
                    drawItemMesh(item,mat,depth&&lit[side].foreground?lit[side].pose.item:shape,pass);
                    if(IsCanopy(item)||IsPlant(item))rlEnableBackfaceCulling();
                }
            }
            if(bodyView&&!depth)integer(shader,"insideBody",0);
            integer(shader,"tileAtlas",1);
            if(!depth)integer(shader,"worldSurface",1);
            if(!depth)rlDisableDepthMask();
            for(const auto& [id,grid]:w.Workbenches()){
                if(!grid->steel)continue;
                auto center=benchWorld(*grid,0,8,-8);
                if(!clip.intersects(center,2)||!nearSource(center,2))continue;
                if(std::any_of(placements_.begin(),placements_.end(),[&](const auto& fx){return fx.cell==grid->anchor&&fx.age<PlaceDuration;}))continue;
                DrawMesh(furnaceGlass_,mat,furnaceDoorPose(*grid));
            }
            for(const auto* patch:visibleScenery)if(patch->glass.vaoId){bindOre(patch->oreGlow);DrawMesh(patch->glass,mat,MatrixIdentity());}
            for(int i=0;i<Grid*Grid;++i)
                if(glass_[i].vaoId&&nearby(i)&&meshOrigins_[i]==w.ChunkOrigin(i)&&visible(landBounds_[i],clip))
                    {bindOre(oreGlow_[i]);DrawMesh(glass_[i],mat,MatrixIdentity());}
            bindOre(emptyGlow);if(!depth)emptyGlow.Bind(shader,true);
            if(!depth)rlEnableDepthMask();
            if(pass!=TitleScene::Pass::Opaque)return;
            footsteps_.Draw(w,camera);DrawChips(camera);
            DrawPlacementDust();
            if(highlight&&StationPart(p.belt[p.selected].type)&&!w.mountedDragon)DrawBenchGhost(w,camera,placeFirst);
            for(auto& effect:w.summonEffects){
                Vector3 origin{effect.x,effect.y,effect.z};
                if(Vector3DistanceSqr(camera.position,origin)>90*90)continue;
                float t=effect.age/1.35f,fade=std::sin(PI*t);
                for(int k=0;k<32;++k){
                    float angle=k*(2*PI/16)+t*4,r=(.45f+1.5f*fade)*(k<16?1.f:.72f);
                    Vector3 p{origin.x+r*std::cos(angle),origin.y+.1f+t*2.75f+(k%4)*.09f,origin.z+r*std::sin(angle)};
                    float size=.035f+.075f*fade;
                    DrawCubeV(p,{size,size*2,size},k%3?Color{111,235,224,235}:Color{255,213,132,245});
                }
                DrawCircle3D(Vector3Add(origin,{0,.06f+t*.4f,0}),.3f+1.9f*fade,{1,0,0},90,Fade(SKYBLUE,fade));
            }
            dragonRenderer_.DrawWingTrails(w,camera);
            plasmaEffects_.Draw(w,dragonRenderer_,camera,time);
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
            for(const auto& [id,grid]:w.Workbenches()){
                if(grid->anvil&&grid->sparkAge<.76f){
                    auto impact=grid->Contact();
                    Vector3 point{impact[0],impact[1]+forgeStockScale(*grid).y*3.4f/16.f,impact[2]};
                    forgeEffects_.HammerSparks(camera,point,grid->sparkAge,Hash(grid->hits,grid->anchor.y,uint32_t(id)),grid->onMark);
                }
            }
            for(const auto& k:visibleKilns){
                const auto* grid=k.grid;
                for(int jet=-1;jet<=1;++jet){
                    auto base=benchWorld(*grid,jet*1.7f,2.6f,-4.0f+.65f*std::abs(jet));
                    renderer.DrawFire(camera,base,k.clock+jet*1.9f,(grid->steel?.59f:.46f)*(1-.19f*std::abs(jet)));
                }
                forgeEffects_.KilnEmbers(camera,k.chimney,benchWorld(*grid,0,3.4f,-5.4f),k.wind,k.clock,k.seed);
            }
            if(shrineFire)renderer.DrawFire(camera,hearth,time,w.player.beacon?1.85f:1.22f);
            if(burning)renderer.DrawFire(camera,camp,time+.8f,1.25f);
            for(auto q:torchCells){
                auto flame=torchWick(w,q);
                if(Vector3DistanceSqr(flame,camera.position)<10000)renderer.DrawFire(camera,flame,time+float((q.x^q.z)&7)*.19f,.38f);
            }
            for(int side=0;side<2;++side){
                const auto& hand=lit[side];
                if(hand.foreground){
                    BindViewArm(renderer);
                    integer(shader,"insideBody",0);integer(shader,"worldSurface",0);integer(shader,"tileAtlas",0);
                    integer(shader,"travelerSkin",1);DrawViewArm(renderer.PlayerModel(),shader,hand.pose.arm,side);integer(shader,"travelerSkin",0);
                    integer(shader,"tileAtlas",1);integer(shader,"worldSurface",1);
                    drawItemMesh(handItems[side],mat,hand.pose.item,pass);
                }
                if(hand.flame&&(hand.foreground||external||bodyView))
                    renderer.DrawFire(camera,hand.wick,time,flameSize(hand.pose.item));
            }
            if(highlight&&showSelection&&!AimedCreature(w,4))if(auto aim=Target(w);aim&&aim->tumbleweed<0)DrawSelection(w,camera,aim->solid);
        },w.OrbitalDay(),immersion,drawWater,reflectionWeights,lights,rayRevision_,weather_.look,[&](Texture2D depth){weather_.Draw(camera,weatherShader_,depth,renderer.FogColor(),renderer.FogRange());},&weather_,inLava,bloomOnly,drawSmoke);
    if(uploadedTerrain_){terrainFence_=gfx::InsertFence();uploadedTerrain_=false;}
    if(closeHandView&&(!worldLitHand(handItems[0])||(handItems[1]!=Block::Air&&!worldLitHand(handItems[1]))))FirstPerson(renderer,w,settings,time,handMotion,plasmaLights);
}
void RealmView::BindViewArm(const TitleScene& renderer){
    if(!viewArms_[0].empty()&&armRevision_==renderer.PlayerRevision())return;
    for(auto& arm:viewArms_){for(auto& part:arm)UnloadMesh(part.first);arm.clear();}
    armRevision_=renderer.PlayerRevision();
    for(int side=0;side<2;++side)BuildViewArm(renderer,side);
}
void RealmView::BuildViewArm(const TitleScene& renderer,int side){
    auto& armMeshes=viewArms_[side];
    const Model& player=renderer.PlayerModel();
    std::vector<std::pair<Batch,int>> parts;
    int root=-1,hand=-1;
    for(int i=0;i<player.boneCount;++i){
        if(std::strcmp(player.bones[i].name,side?"forearm.L":"forearm.R")==0)root=i;
        if(std::strcmp(player.bones[i].name,side?"hand.L":"hand.R")==0)hand=i;
    }
    auto axis=QuaternionIdentity();
    if(!renderer.CanDress() && root>=0 && hand>=0){
        auto dir=Vector3Subtract(player.bindPose[root].translation,player.bindPose[hand].translation);
        if(Vector3LengthSqr(dir)>.000001f)axis=QuaternionFromVector3ToVector3(Vector3Normalize(dir),{0,1,0});
    }
    Vector3 lo{1e10f,1e10f,1e10f},hi=Vector3Negate(lo);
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
            for(auto& v:arm.positions){
                v=Vector3RotateByQuaternion(v,axis);
                lo=Vector3Min(lo,v);hi=Vector3Max(hi,v);
            }
            for(auto& n:arm.normals)n=Vector3RotateByQuaternion(n,axis);
            parts.emplace_back(std::move(arm),player.meshMaterial[j]);
        }
    }
    Vector3 wrist{(lo.x+hi.x)*.5f,std::lerp(lo.y,hi.y,.31f),(lo.z+hi.z)*.5f};
    for(auto& [batch,material]:parts){
        for(auto& v:batch.positions)v=Vector3Scale(Vector3Subtract(v,wrist),.57f/std::max(.001f,hi.y-lo.y));
        TraceLog(LOG_INFO,"PLAYER: first-person %s arm, %d textured triangles",side?"left":"right",int(batch.positions.size()/3));
        armMeshes.emplace_back(batch.Upload(),material);
    }
    if(armMeshes.empty())armMeshes.emplace_back(GenMeshCube(.15f,.51f,.16f),-1);
}

void RealmView::DrawViewArm(const Model& player,Shader shader,Matrix transform,int side) const{
    for(const auto& [mesh,index]:viewArms_[side]){
        Material material=index>=0?player.materials[index]:handMaterial_;
        auto& map=material.maps[MATERIAL_MAP_ALBEDO];auto original=map;
        if(index<0){map.color={224,165,121,255};map.texture={rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};}
        material.shader=shader;DrawMesh(mesh,material,transform);map=original;
    }
}
void RealmView::FirstPerson(const TitleScene& renderer,const VoxelWorld& w,const GraphicsSettings& settings,float time,Vector4 motion,const std::array<Vector4,2>& plasma){
    auto view=settings.Viewport();const auto& player=renderer.PlayerModel();
    BindViewArm(renderer);
    const auto& p=w.player;
    const Camera3D camera{{0,0,0},{0,0,-1},{0,1,0},50,CAMERA_PERSPECTIVE};
    BeginMode3D(camera);
    float sx=float(GetRenderWidth())/GetScreenWidth(),sy=float(GetRenderHeight())/GetScreenHeight();
    rlViewport(int(view.x*sx),int((GetScreenHeight()-view.y-view.height)*sy),int(view.width*sx),int(view.height*sy));
    float aspect=view.width/view.height;
    rlSetMatrixProjection(MatrixPerspective(50*DEG2RAD,aspect,.015,5));
    const float day=renderer.SceneDaylight();
    const auto viewCamera=Camera(p);
    const auto key=Vector3RotateByQuaternion(renderer.DirectionalLight(),QuaternionFromMatrix(GetCameraMatrix(viewCamera)));
    const auto eye=viewCamera.position;
    Vector3 medium=PlayerMotion::InLava(w,eye.x,eye.y,eye.z)?Vector3{1.f,.42f,.13f}:PlayerMotion::Underwater(w,eye.x,eye.y,eye.z)?Vector3{.43f,.78f,.86f}:Vector3{1,1,1};
    SetShaderValue(handShader_,GetShaderLocation(handShader_,"medium"),&medium,SHADER_UNIFORM_VEC3);
    const auto& storm=weather_.look;
    scalar(handShader_,"stormDark",storm.SolarDimming());
    scalar(handShader_,"flash",storm.flash);
    SetShaderValueV(handShader_,GetShaderLocation(handShader_,"plasmaLights"),plasma.data(),SHADER_UNIFORM_VEC4,2);
    if(storm.flash>0||plasma.front().w>0){
        auto light=storm.BoltSource();
        SetShaderValue(handShader_,GetShaderLocation(handShader_,"boltSource"),&light,SHADER_UNIFORM_VEC4);
        SetShaderValueMatrix(handShader_,GetShaderLocation(handShader_,"cameraToWorld"),MatrixInvert(GetCameraMatrix(viewCamera)));
        renderer.BindPointShadows(handShader_,settings);
    }
    scalar(handShader_,"daylight",day);SetShaderValue(handShader_,GetShaderLocation(handShader_,"key"),&key,SHADER_UNIFORM_VEC3);
    const Block items[]={p.belt[p.selected].type,p.Offhand().type};
    for(int side=0;side<2;++side){
        const auto type=items[side];
        if(worldLitHand(type)||(side==1&&type==Block::Air))continue;
        auto pose=firstPersonPose(type,aspect,time,motion,side==1);
        integer(handShader_,"tileAtlas",0);
        DrawViewArm(player,handShader_,pose.arm,side);
        if(type!=Block::Air){
            handMaterial_.maps[MATERIAL_MAP_ALBEDO].color=WHITE;handMaterial_.maps[MATERIAL_MAP_ALBEDO].texture=atlas_;
            integer(handShader_,"tileAtlas",1);
            if(IsCanopy(type)||IsPlant(type))rlDisableBackfaceCulling();
            DrawMesh(held_[int(type)],handMaterial_,pose.item);
            if(IsCanopy(type)||IsPlant(type))rlEnableBackfaceCulling();
        }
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
void RealmView::Placed(Cell p,Block b,Block previous){
    std::erase_if(placements_,[&](const auto& fx){return fx.cell==p;});
    placements_.push_back({p,b,0,previous});
}
void RealmView::StepPlacement(VoxelWorld& w,float dt){
    std::set<int> settled;
    for(auto& fx:placements_){
        float before=fx.age;fx.age+=dt;
        if(before<PlaceDuration&&fx.age>=PlaceDuration&&fx.type!=Block::Water&&fx.type!=TerrainLava)
            w.Dirty(fx.cell,settled);
    }
    // Hand the whole shared boundary to the static meshes in the same frame.
    for(int ch:settled){
        BuildChunk(w,ch,false);
        BuildChunk(w,ch,true);
    }
    std::erase_if(placements_,[](const auto& fx){return fx.age>=.62f;});
}
void RealmView::DrawPlacementDust()const{
    for(auto& fx:placements_){
        float t=fx.age/.62f;
        float half=BenchPart(fx.type)?1.f:.5f;
        for(int i=0;i<10;++i){
            auto h=Hash(fx.cell.x+i,fx.cell.z,37);
            float angle=(i+(h%19)*.025f)*2*PI/10;
            float r=half*(.68f+.67f*t);
            Vector3 p{fx.cell.x+half+r*std::cos(angle),fx.cell.y+.06f+t*(.43f+(h%11)*.034f),fx.cell.z+half+r*std::sin(angle)};
            float s=(.075f+.08f*std::sin(PI*t))*(1-t);
            DrawCubeV(p,{s,s,s},Fade({179,166,144,255},.62f*(1-t)));
        }
    }
}
void RealmView::DrawBenchGhost(const VoxelWorld& w,const Camera3D& cam,bool placeFirst)const{
    Block item=w.player.belt[w.player.selected].type;int facing=(FacingDirection(w.player.yaw)+1)%4;
    float width=float(StationWidth(item,facing)),depth=float(StationDepth(item,facing));
    auto aim=Target(w);Cell a{};bool valid=false;
    if(aim&&aim->tumbleweed<0){
        a=aim->PlacementCell(w);
        Block target=w.Get(aim->solid.x,aim->solid.y,aim->solid.z);
        valid=(placeFirst||(!StationPart(target)&&target!=Block::Shrine))&&w.CanPlaceBench(a,item,facing);
    }else{
        auto point=Vector3Add(cam.position,Vector3Scale(Vector3Normalize(Vector3Subtract(cam.target,cam.position)),3.8f));
        a={int(std::floor(point.x)),int(std::floor(point.y)),int(std::floor(point.z))};
    }
    auto type=Block(int(item)+(BenchPart(item)?8:2)*facing);
    Matrix transform=blockPose(w,a,type);
    Color ink=valid?Color{93,232,152,115}:Color{245,88,79,115};
    const auto& mesh=held_[int(item)];
    rlDrawRenderBatchActive();rlDisableDepthMask();rlBegin(RL_TRIANGLES);
    for(int i=0;i<mesh.vertexCount;++i){
        auto normal=mesh.normals+i*3;float light=.72f+.28f*std::max(0.f,normal[1]);
        rlColor4ub(static_cast<unsigned char>(ink.r*light),static_cast<unsigned char>(ink.g*light),static_cast<unsigned char>(ink.b*light),ink.a);
        auto v=mesh.vertices+i*3;auto p=Vector3Transform({v[0],v[1],v[2]},transform);rlVertex3f(p.x,p.y,p.z);
    }
    rlEnd();DrawCubeWires({a.x+width*.5f,a.y+.018f,a.z+depth*.5f},width,.028f,depth,ink);rlDrawRenderBatchActive();rlEnableDepthMask();
}
void RealmView::DrawReins(const TitleScene& scene,Shader shader) const{
    auto leather=handMaterial_;
    leather.shader=shader;
    auto& map=leather.maps[MATERIAL_MAP_DIFFUSE];
    auto old=map.color;
    map.color={92,54,33,255};
    for(int side=0;side<2;++side){
        Matrix hand;
        if(!scene.TravelerGrip({},0,hand,side==0))continue;
        auto start=Vector3Transform({hand.m12,hand.m13,hand.m14},riderFrame_);
        auto end=ride_->bridle[side];
        auto previous=start;
        float slack=std::min(.19f,Vector3Distance(start,end)*.09f);
        for(int i=1;i<=6;++i){
            float t=i/6.f;
            auto point=Vector3Lerp(start,end,t);
            point.y-=4*t*(1-t)*slack;
            auto delta=Vector3Subtract(point,previous);
            float length=Vector3Length(delta);
            if(length>.001f){
                auto mid=Vector3Lerp(point,previous,.5f);
                auto q=QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(delta,1/length));
                auto rod=MatrixMultiply(MatrixScale(.021f,length+.009f,.021f),QuaternionToMatrix(q));
                rod.m12=mid.x;rod.m13=mid.y;rod.m14=mid.z;
                DrawMesh(reinSegment_,leather,rod);
            }
            previous=point;
        }
    }
    map.color=old;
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
    scene.PoseTraveler(world.mountedDragon?"Mounted":"Idle",BlockGesture::None,poseTime_,dt,bodyYaw_,0,0,world.player.belt[world.player.selected].amount>0,world.player.Offhand().amount>0);
    UpdatePlayerCamera(scene,world,false,dt);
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
