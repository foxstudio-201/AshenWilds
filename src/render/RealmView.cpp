#include "render/ItemContact.h"
#include "config.h"
#include "world/Weather.h"
#include "world/Atmosphere.h"
#include "world/Ecology.h"
#include "render/RealmView.h"
#include "render/HorizonData.h"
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
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <span>
#include <limits>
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
constexpr float carriedBlockScale=.46f;
Matrix carriedBlock(const TitleScene& renderer,Vector3 feet,float yaw,float scale=carriedBlockScale){
    Matrix right{},left{};
    renderer.TravelerGrip(feet,yaw,right,false);
    renderer.TravelerGrip(feet,yaw,left,true);
    Vector3 middle{(right.m12+left.m12)*.5f,(right.m13+left.m13)*.5f,(right.m14+left.m14)*.5f};
    const auto centered=MatrixMultiply(MatrixTranslate(-.5f,-.68f,-.24f),MatrixScale(scale,scale,scale));
    return MatrixMultiply(MatrixMultiply(centered,MatrixRotateY(PI-yaw)),MatrixTranslate(middle.x,middle.y,middle.z));
}
FirstPersonPose animatedHand(const TitleScene& renderer,Block item,bool left){
    // Frame the same skinned arm and socket below the camera centre.
    const float side=left?-1.f:1.f;
    const float size=renderer.PlayerScale();
    // A fixed camera-space framing per hand preserves the authored movement.
    Matrix framing=MatrixMultiply(MatrixTranslate(-side*.34f,-.84f,0),
        MatrixMultiply(MatrixRotateZ(-side*108.f*DEG2RAD),MatrixRotateX(28.f*DEG2RAD)));
    framing=MatrixMultiply(framing,MatrixTranslate(side*.54f,-.26f,-.96f));
    Matrix palm{};
    renderer.TravelerGrip({},0,palm,left);
    const Matrix blockFrame=MatrixMultiply(MatrixScale(.48f,.48f,.48f),MatrixTranslate(0,-1.145f,-1.28f));
    Matrix model=MatrixMultiply(MatrixScale(size,size,size),MatrixRotateY(PI));
    Matrix arm=MatrixMultiply(MatrixMultiply(model,MatrixTranslate(0,renderer.FootOffset(),0)),framing);
    Matrix held=CarryBlock(item)?MatrixMultiply(carriedBlock(renderer,{},0,1.f),blockFrame):
        MatrixMultiply(item==IronShortSword?renderer.SwordTransform({},0,left):HeldItemPose(item,palm,PI),framing);
    return {arm,held};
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
    // Add a middle span so bending a two-triangle blade changes its silhouette.
    static BlockModel bendableMesh(const BlockModel& mesh){
        BlockModel result;
        result.reserve(mesh.size()*4);
        auto midpoint=[](BlockVertex a,BlockVertex b){
            return BlockVertex{Vector3Lerp(a.position,b.position,.5f),
                Vector3Normalize(Vector3Add(a.normal,b.normal)),Vector2Lerp(a.uv,b.uv,.5f)};
        };
        for(const auto& tri:mesh){
            const auto& [a,b,c]=tri.vertices;
            const auto ab=midpoint(a,b),bc=midpoint(b,c),ca=midpoint(c,a);
            result.push_back({{a,ab,ca},tri.face,tri.material});
            result.push_back({{ab,b,bc},tri.face,tri.material});
            result.push_back({{ca,bc,c},tri.face,tri.material});
            result.push_back({{ab,bc,ca},tri.face,tri.material});
        }
        return result;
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
        Plant(bendableMesh(card),origin,tile,WHITE);
        // Distance from the attachment edge gives both root vertices zero bend.
        const Vector3 axis=Vector3Normalize(Vector3Subtract(cardPoints[std::min<size_t>(1,cardPoints.size()-1)],cardPoints[0]));
        auto reach=[&](Vector3 p){return Vector3Length(Vector3CrossProduct(Vector3Subtract(p,hinge),axis));};
        float span=.001f;
        for(size_t i=start;i<positions.size();++i)span=std::max(span,reach(positions[i]));
        for(size_t i=start;i<positions.size();++i)color[i].a=static_cast<unsigned char>(255*reach(positions[i])/span);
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
    std::vector<float> RaySurface()const{
        std::vector<float> triangles;
        for(size_t i=0;i+2<positions.size();i+=3){
            int tile=int(tex[i].x*4)+4*int(tex[i].y*32);
            if(tangent[i].w<0||(tile>=7&&tile<=11)||tile==23||tile==24||(tile>=26&&tile<=36))continue;
            for(size_t j=i;j<i+3;++j){
                const auto p=positions[j];
                triangles.insert(triangles.end(),{p.x,p.y,p.z});
            }
        }
        return triangles;
    }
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
            if(tool.id==IronShortSword){
                items[tool.id]=LoadItemMesh("assets/models/items/iron_short_sword.mesh",125);
                for(auto& tri:items[tool.id])for(auto& v:tri.vertices)v.uv.x=(64.f+63.f*v.uv.x)/127.f;
            }else if(tool.id==StoneAxe||tool.id==WoodenClub){
                auto file=std::filesystem::path("assets/models/mobs/goblin")/(std::string(tool.model)+".mesh");
                items[tool.id]=LoadItemMesh(file,tool.id==StoneAxe?124:125);
                if(tool.id==WoodenClub)for(auto& tri:items[tool.id])for(auto& v:tri.vertices)v.uv.x*=63.f/127.f;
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
template<class Occupied>
float cornerOcclusion(Cell p,int face,int i,const Occupied& occupied){
    Cell a{},b{};
    if(face<2){a={1,0,0};b={0,0,1};}
    else if(face<4){a={1,0,0};b={0,1,0};}
    else {a={0,1,0};b={0,0,1};}
    const Cell normal=outward[face];
    auto c=cube[corners[face][i]];
    int sa=(face<4?c.x:c.y)>.5f?1:-1,sb=(face<2?c.z:face<4?c.y:c.z)>.5f?1:-1;
    Cell sideA{p.x+normal.x+a.x*sa,p.y+normal.y+a.y*sa,p.z+normal.z+a.z*sa};
    Cell sideB{p.x+normal.x+b.x*sb,p.y+normal.y+b.y*sb,p.z+normal.z+b.z*sb};
    Cell corner{sideA.x+b.x*sb,sideA.y+b.y*sb,sideA.z+b.z*sb};
    int oa=occupied(sideA),ob=occupied(sideB),oc=occupied(corner);
    int value=oa&&ob?0:3-oa-ob-oc;
    return .76f+.24f*value/3.f;
}
float worldCornerOcclusion(const VoxelWorld& w,Cell p,int face,int corner){
    return cornerOcclusion(p,face,corner,[&](Cell q){return VoxelWorld::Inside(q.x,q.y,q.z)&&BlocksLight(w.Get(q.x,q.y,q.z));});
}
std::array<float,4> faceAmbientOcclusion(const VoxelWorld& w,Cell p,int face){
    std::array<float,4> result{};
    for(int i=0;i<4;++i)result[i]=worldCornerOcclusion(w,p,face,i);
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
Batch landGeometry(const VoxelWorld& w,int ch,Batch& glass,MineralGlowField& oreGlow,std::vector<CanopyCell>& canopy,std::array<std::vector<Matrix>,PlantCount>& vegetation,const std::array<BlockModel,3+TreeLinkCount>& treeParts,const std::array<BlockModel,3>& cacti,const DesertModels& desert,const std::optional<Cell>& shaking,std::vector<SceneryProp>* props=nullptr,Batch* moving=nullptr,std::span<const Cell> appearing={},std::map<Block,std::vector<Matrix>>* branches=nullptr,TerrainDetail detail=TerrainDetail::Full){
    const bool exterior=detail!=TerrainDetail::Full,horizon=detail>=TerrainDetail::Horizon;
    const bool suspended=exterior&&w.recipe.terrain!=TerrainPreset::FloatingIslands&&w.SceneryHasSkyIslands();
    // At long range, two-block leaf clusters approximate the original crown.
    // Positions are aligned to world space, including at negative coordinates.
    std::map<std::array<int,3>,Block> canopyClusters;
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
    Batch b;auto origin=w.ChunkOrigin(ch);int ox=origin.x,oz=origin.z;auto caveLight=exterior?CaveLightField{}:caveLightField(w,ch);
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
            if(horizon)return;
            Vector3 pivot{p.x+.5f,float(p.y),p.z+.5f};
            bool cave=p.y<w.At(p.x,p.z).height;
            b.Fragments(FragmentForm(w.recipe.seed,p),p,cave?caveLightColor(caveLight,pivot):WHITE,cave);return;
        }
        auto hash=Hash(p.x,p.z,uint32_t(w.recipe.seed));float var=.94f+(hash%12)*.006f;
        if(horizon&&(TreePart(type)||IsTrunk(type))){
            for(int f=0;f<6;++f){
                const auto d=outward[f];
                const auto next=w.Get(p.x+d.x,p.y+d.y,p.z+d.z);
                if(!TreePart(next)&&!IsTrunk(next)&&!IsCanopy(next))b.Face(p,f,tileFor(type,f),WHITE);
            }
            return;
        }
        if(horizon&&IsSlab(type)){
            const Color tint=BuildingMaterial(type)==Block::Grass?biomeTint(pigment(p.x+.5f,p.z+.5f,false)):WHITE;
            slabGeometry(b,type,p,tint,&w,appearing);
            return;
        }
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
            if(horizon)return;
            int kind=PlantIndex(type);
            auto transform=MatrixMultiply(MatrixTranslate(-.5f,0,-.5f),plantShape(type,hash));
            auto pose=MatrixMultiply(transform,MatrixTranslate(p.x+.5f,float(p.y),p.z+.5f));
            instanceTint(pose,pigment(p.x+.5f,p.z+.5f,false));vegetation[kind].push_back(pose);return;
        }
        if(IsCanopy(type)){
            if(detail==TerrainDetail::DistantCanopy){
                canopyClusters.try_emplace({p.x&~1,p.y&~1,p.z&~1},type);
                return;
            }
            const auto sides=exposedSides(p);
            if(!sides)return;
            const auto variation=Hash(p.x,p.z,uint32_t(p.y));
            const int value=(IsCanopy(w.Get(p.x,p.y+1,p.z))?164:211)+int(hash%22);
            auto tintFor=[&](Block species){
                if(species==ForestPiece(TreeSpecies::Cherry,1))return Color{(unsigned char)value,(unsigned char)(value*.94f),(unsigned char)value,255};
                return biomeTint(pigment(p.x+.5f,p.z+.5f,true),{(unsigned char)(value*.85f),(unsigned char)value,(unsigned char)(value*.84f),255});
            };
            const auto tint=tintFor(type);
            if(!horizon)canopy.push_back({p,type,tint,sides,static_cast<unsigned char>(variation&15)});
            for(int f=0;f<6;++f){
                const bool outer=(sides&(1<<f))!=0;
                auto d=outward[f];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
                if(outer)b.Face(p,f,leafTile(type),tint);
                else{
                    if(horizon)continue;
                    auto inner=w.Get(q.x,q.y,q.z);
                    if(!IsCanopy(inner)||exposedSides(q))continue;
                    b.Face(q,f^1,leafTile(inner),tintFor(inner));
                }
                const Vector4 proxy{p.x+.5f,p.y+.5f,p.z+.5f,horizon?-4.f:outer?-2.f:-3.f};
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
    struct GroundTop {int height;Block material;};
    std::array<GroundTop,Chunk*Chunk> tops{};
    for(int z=oz;z<oz+Chunk;++z)for(int x=ox;x<ox+Chunk;++x){
        auto c=w.At(x,z);int low=suspended?w.MainlandHeight(x,z):c.height;
        for(int f=2;f<6;++f){auto d=outward[f];int nx=x+d.x,nz=z+d.z;if(VoxelWorld::Inside(nx,0,nz))low=std::min(low,1+(suspended?w.MainlandHeight(nx,nz):w.At(nx,nz).height));}
        // Beyond the foliage detail radius merge coplanar natural ground.
        // Preserve cliffs, shoreline heights and the silhouettes of individual trees.
        if(horizon){
            const auto ground=w.Get(x,c.height,z),above=w.Get(x,c.height+1,z);
            if((ground==Block::Grass||ground==Block::Stone||ground==Block::Sand||ground==Block::Soil||ground==Block::Snow)
               &&low==c.height&&!IsSolid(above)&&!extras.contains(VoxelWorld::Key(x,c.height,z))){
                // A top-only quad is valid only when all four sides are buried.
                bool buried=true;
                for(int f=2;f<6;++f){auto d=outward[f];if(!BlocksLight(w.Get(x+d.x,c.height,z+d.z))){buried=false;break;}}
                if(buried){
                    tops[(z-oz)*Chunk+x-ox]={c.height,ground};
                    if(IsSlab(above)||IsPlant(above))block({x,c.height+1,z});
                    continue;
                }
            }
        }
        auto caveFace=[&](int y,int f){
            Cell faceCell{x,y,z};
            if((exterior&&y<low-8)||(shaking&&faceCell==*shaking)||y>=low||y<=Bottom||extras.contains(VoxelWorld::Key(x,y,z)))return;
            Block material=meshedBlock(w,faceCell,appearing);if(!IsSolid(material)||BuildingMaterial(material)==CrystalIce)return;
            auto d=outward[f];if(BlocksLight(meshedBlock(w,{x+d.x,y+d.y,z+d.z},appearing)))return;
            litFace(b,w,caveLight,faceCell,f,tileFor(material,f));
            crystals(b,faceCell,material,f,true);
        };
        const auto& own=w.CavesAt(x,z);
        const int caveBottom=exterior?low-8:Bottom;
        for(auto span:own){
            if(span.top<caveBottom)continue;
            caveFace(span.bottom-1,0);caveFace(span.top+1,1);
            if(span.bottom<low&&!extras.contains(VoxelWorld::Key(x,span.bottom,z))&&w.Get(x,span.bottom,z)==StoneFragments)block({x,span.bottom,z});
        }
        for(int f=2;f<6;++f){auto d=outward[f];
            for(auto span:w.CavesAt(x+d.x,z+d.z)){
                int y=std::max<int>(span.bottom,caveBottom),end=std::min<int>(span.top,low-1);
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
    if(horizon)for(int z=0;z<Chunk;++z)for(int x=0;x<Chunk;++x){
        auto [height,material]=tops[z*Chunk+x];
        if(material==Block::Air)continue;
        auto same=[&](int i,int j){auto cell=tops[j*Chunk+i];return cell.height==height&&cell.material==material;};
        int width=1,depth=1;
        while(width<4&&x+width<Chunk&&same(x+width,z))++width;
        while(depth<4&&z+depth<Chunk){
            int i=0;while(i<width&&same(x+i,z+depth))++i;
            if(i<width)break;
            ++depth;
        }
        for(int j=0;j<depth;++j)for(int i=0;i<width;++i)tops[(z+j)*Chunk+x+i].material=Block::Air;
        const float x0=float(ox+x),z0=float(oz+z),y=float(height+1);
        std::array<Vector3,4> points{{{x0,y,z0},{x0,y,z0+depth},{x0+width,y,z0+depth},{x0+width,y,z0}}};
        std::array<Color,4> colors;colors.fill(WHITE);
        if(material==Block::Grass)for(size_t i=0;i<points.size();++i)colors[i]=biomeTint(pigment(points[i].x,points[i].z,false));
        std::array<float,4> ao;
        for(int k=0;k<4;++k){
            const auto v=cube[corners[0][k]];
            ao[k]=worldCornerOcclusion(w,{ox+x+(v.x?width-1:0),height,oz+z+(v.z?depth-1:0)},0,k);
        }
        b.QuadColored(points,tileFor(material,0),colors,false,ao);
        if(width>1||depth>1)for(auto it=b.tangent.end()-6;it!=b.tangent.end();++it)*it={1.f-it->w,0,0,-6};
    }
    for(auto k:extras)block(VoxelWorld::Decode(k));
    for(const auto& [base,species]:canopyClusters){
        const auto [x,y,z]=base;
        const Color green=biomeTint(pigment(x+1.f,z+1.f,true),{179,211,177,255});
        const Color tint=species==ForestPiece(TreeSpecies::Cherry,1)?Color{212,199,212,255}:green;
        for(int f=0;f<6;++f){
            const auto step=outward[f];
            if(canopyClusters.contains({x+2*step.x,y+2*step.y,z+2*step.z}))continue;
            std::array<Vector3,4> points;
            for(int j=0;j<4;++j){
                const auto corner=cube[corners[f][j]];
                points[j]={x+2*corner.x,y+2*corner.y,z+2*corner.z};
            }
            b.Quad(points,leafTile(species),tint);
            std::fill(b.tangent.end()-6,b.tangent.end(),Vector4{x+1.f,y+1.f,z+1.f,-4.f});
        }
    }
    for(Cell p:w.FluidFaces(ch,true)){
        if(exterior&&p.y<w.MainlandHeight(p.x,p.z)-8)continue;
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
Batch waterGeometry(const VoxelWorld& w,int ch,ReflectiveSurfaces* surfaceAreas=nullptr,std::span<const Cell> appearing={},bool exterior=false){Batch b;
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
    static_assert(Chunk<=32);
    std::map<float,std::array<uint32_t,Chunk>> planes;
    const Cell origin=w.ChunkOrigin(ch);
    auto fullOpaque=[&](Cell c){
        Block t=meshedBlock(w,c,appearing);
        return IsSolid(t)&&!IsStair(t)&&!IsSlab(t)&&!IsTimberJoint(t)&&t!=StoneFragments&&!StationPart(t)&&!IsCactus(t);
    };
    auto cornerHeight=[&](int vx,int y,int vz){
        float sum=0.f,weight=0.f,peak=0.f;
        int dryOpen=0,dropOpen=0;
        for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=0;++dx){
            const int qx=vx+dx,qz=vz+dz;
            if(w.Water(qx,y,qz)>0&&w.Water(qx,y+1,qz)>0)return 1.f;
            const float hq=w.WaterHeight(qx,y,qz);
            if(hq>0.f){
                sum+=hq;weight+=1.f;peak=std::max(peak,hq);
            }else if(!IsSolid(meshedBlock(w,{qx,y,qz},appearing))){
                if(y>w.FloorY()&&(w.Water(qx,y-1,qz)>0||!IsSolid(meshedBlock(w,{qx,y-1,qz},appearing))))++dropOpen;
                else ++dryOpen;
            }
        }
        if(weight<=0.f)return 0.f;
        if(dropOpen>0){sum+=.05f*dropOpen;weight+=.70f*dropOpen;}
        if(dryOpen>0&&peak<FullSurface-.01f){sum+=.03f*dryOpen;weight+=.45f*dryOpen;}
        return std::clamp(sum/weight,.04f,1.f);
    };
    auto cellCorners=[&](Cell c){
        std::array<std::array<float,2>,2> out{};
        if(w.Water(c.x,c.y,c.z)<=0)return out;
        if(w.Water(c.x,c.y+1,c.z)>0||fullOpaque({c.x,c.y+1,c.z})){
            const float cap=w.Water(c.x,c.y+1,c.z)>0?1.f:w.WaterHeight(c.x,c.y,c.z);
            out[0]={cap,cap};out[1]={cap,cap};
            return out;
        }
        for(int cx=0;cx<2;++cx)for(int cz=0;cz<2;++cz)
            out[cx][cz]=cornerHeight(c.x+cx,c.y,c.z+cz);
        return out;
    };
    for(Cell p:w.FluidFaces(ch)){
        if(exterior&&p.y<w.MainlandHeight(p.x,p.z)-8)continue;
        const float h=w.WaterHeight(p.x,p.y,p.z);
        if(h<=0.f)continue;
        const auto cornersP=cellCorners(p);
        const float c00=cornersP[0][0],c01=cornersP[0][1],c11=cornersP[1][1],c10=cornersP[1][0];
        const bool falls=w.recipe.terrain==TerrainPreset::FloatingIslands&&w.Current(p.x,p.y,p.z)[1]<-.5f;
        if(!w.Water(p.x,p.y+1,p.z)&&!fullOpaque({p.x,p.y+1,p.z})){
            if(std::abs(c01-c00)<1e-4f&&std::abs(c11-c00)<1e-4f&&std::abs(c10-c00)<1e-4f){
                planes[p.y+c00][p.z-origin.z]|=1u<<(p.x-origin.x);
                if(surfaceAreas)(*surfaceAreas)[p.y+c00].water+=4;
            }else{
                const float x0=float(p.x),x1=x0+1.f,z0=float(p.z),z1=z0+1.f;
                b.Quad({Vector3{x0,p.y+c00,z0},{x0,p.y+c01,z1},{x1,p.y+c11,z1},{x1,p.y+c10,z0}},16,WHITE);
                if(surfaceAreas)(*surfaceAreas)[p.y+.25f*(c00+c01+c11+c10)].water+=4;
            }
        }
        if(p.y>w.FloorY()&&w.Water(p.x,p.y-1,p.z)<=0&&!fullOpaque({p.x,p.y-1,p.z}))
            b.Face(p,1,16,WHITE,1.f,0.f,faceAmbientOcclusion(w,p,1));
        for(int f=2;f<6;++f){
            const auto d=outward[f];
            const Cell q{p.x+d.x,p.y,p.z+d.z};
            if(fullOpaque(q))continue;
            const auto v0=cube[corners[f][0]],v1=cube[corners[f][1]],v2=cube[corners[f][2]],v3=cube[corners[f][3]];
            const int lx=int(v0.x),lz=int(v0.z),rx=int(v3.x),rz=int(v3.z);
            const float topL=cornersP[lx][lz],topR=cornersP[rx][rz];
            float botL=0.f,botR=0.f;
            if(w.Water(q.x,q.y,q.z)>0){
                if(w.Water(q.x,q.y+1,q.z)>0)continue;
                if(fullOpaque({q.x,q.y+1,q.z})){
                    botL=botR=w.WaterHeight(q.x,q.y,q.z);
                }else{
                    if(!w.Water(p.x,p.y+1,p.z)&&!fullOpaque({p.x,p.y+1,p.z}))continue;
                    botL=cornerHeight(p.x+lx,p.y,p.z+lz);
                    botR=cornerHeight(p.x+rx,p.y,p.z+rz);
                }
            }
            if(topL>botL+1e-4f||topR>botR+1e-4f){
                const float bL=std::min(botL,topL),bR=std::min(botR,topR);
                const std::array<Vector3,4> side{{{p.x+v0.x,p.y+bL,p.z+v0.z},{p.x+v1.x,p.y+topL,p.z+v1.z},
                                                  {p.x+v2.x,p.y+topR,p.z+v2.z},{p.x+v3.x,p.y+bR,p.z+v3.z}}};
                b.Quad(side,falls?17:16,WHITE,false,faceAmbientOcclusion(w,p,f));
            }
        }
    }
    for(auto& [y,rows]:planes)for(int z=0;z<Chunk;++z)while(rows[z]){
        const int x=std::countr_zero(rows[z]),width=std::countr_one(rows[z]>>x);
        const uint32_t mask=(~0u>>(32-width))<<x;
        int end=z+1;
        while(end<Chunk&&(rows[end]&mask)==mask)++end;
        for(int row=z;row<end;++row)rows[row]&=~mask;
        const float x0=float(origin.x+x),x1=x0+width,z0=float(origin.z+z),z1=float(origin.z+end);
        b.Quad({Vector3{x0,y,z0},{x0,y,z1},{x1,y,z1},{x1,y,z0}},16,WHITE);
    }
    return b;
}
void scalar(Shader s,const char* name,float n){SetShaderValue(s,GetShaderLocation(s,name),&n,SHADER_UNIFORM_FLOAT);}
void integer(Shader s,const char* name,int n){SetShaderValue(s,GetShaderLocation(s,name),&n,SHADER_UNIFORM_INT);}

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
            }else if(item==Block::Flower||item==Block::Fern)
                batch.Plant(Batch::bendableMesh(plants[kind]),{.5f,0,.5f},plantTile(item),WHITE);
            else batch.Plant(plants[kind],{.5f,0,.5f},plantTile(item),WHITE);
        }
        else if(IsCanopy(item))batch.Plant(leafModel,{.5f,0,.5f},leafTile(item),WHITE);
        else for(int f=0;f<6;++f)batch.Face({},f,item==Block::Water?16:tileFor(item,f),WHITE,item==Block::Water?8.f/9.f:1.f);
        if(item==WoodBench)for(auto& p:batch.positions)p={.5f+(p.x-.5f)*.5f,p.y*.5f,.5f+(p.z-.5f)*.5f};
        held_[i]=batch.Upload();
        itemBounds_[i]=GetMeshBoundingBox(held_[i]);
        if(KnownBlock(i))BuildOutline(item);
    }
    itemBounds_[int(DragonStaff)]={{0,0,0},{1,1,1}};
    for(size_t i=0;i<leafCards_.size();++i)for(auto& mesh:leafCards_[i].species){
        rlEnableVertexArray(mesh.vaoId);for(unsigned k=0;k<4;++k)rlEnableVertexAttribute(8+k);rlDisableVertexArray();
    }
    for(auto& parts:contactPlanes_)for(auto& mesh:parts){
        rlEnableVertexArray(mesh.vaoId);for(unsigned k=0;k<4;++k)rlEnableVertexAttribute(8+k);rlDisableVertexArray();
    }
    for(auto& parts:grassVariants_)for(auto& mesh:parts){
        rlEnableVertexArray(mesh.vaoId);for(unsigned k=0;k<4;++k)rlEnableVertexAttribute(8+k);rlDisableVertexArray();
    }
    for(auto& [tile,mesh]:branchCubes_){
        rlEnableVertexArray(mesh.vaoId);for(unsigned k=0;k<4;++k)rlEnableVertexAttribute(8+k);rlDisableVertexArray();
    }
    for(auto& mesh:leafCubes_){
        rlEnableVertexArray(mesh.vaoId);for(unsigned k=0;k<4;++k)rlEnableVertexAttribute(8+k);rlDisableVertexArray();
    }
    if(!catalog.empty())exportHeldCatalog(catalog,held_,dragonSpear_);
    cosmic_=LoadShader(nullptr,"shaders/genesis.fs");
    starlight_=starSprite();
    descentArt_=LoadTexture("assets/ui/soul_descent.png");SetTextureFilter(descentArt_,TEXTURE_FILTER_BILINEAR);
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
    for(auto& triangles:raySurfaces_)triangles={};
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

    if(mapBlurPass_.id)UnloadRenderTexture(mapBlurPass_);mapBlurPass_={};
    if(backdropBlur_.id)UnloadShader(backdropBlur_);backdropBlur_={};
    if(mapBackdrop_.id)UnloadRenderTexture(mapBackdrop_);mapBackdrop_={};if(mapResolve_.id)UnloadRenderTexture(mapResolve_);mapResolve_={};UnloadTexture(flowMap_);footsteps_.Release();for(auto m:held_)if(m.vaoId)UnloadMesh(m);
    for(auto m:{kilnWood_,furnaceDoor_,furnaceGlass_})if(m.vaoId)UnloadMesh(m);
    kilnWood_=furnaceDoor_=furnaceGlass_={};if(tumbleweedMesh_.vaoId)UnloadMesh(tumbleweedMesh_);
    MemFree(handMaterial_.maps);UnloadShader(handShader_);
    system_.Release();UnloadTexture(descentArt_);UnloadTexture(starlight_);UnloadTexture(wounds_);UnloadTexture(gearIcons_);UnloadTexture(atlas_);atlas_={};MemFree(terrain_.maps);UnloadShader(cosmic_);}
int RealmView::Build(VoxelWorld& w,int budget,bool streaming){
    if(streaming)return StreamMeshes(w,budget);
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
void RealmView::RelocateLand(const VoxelWorld& w,int ch){
    auto& m=land_[ch];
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
        RelocateLand(w,ch);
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
        landRanges_[ch]=land.SurfaceRanges();raySurfaces_[ch]=land.RaySurface();m=land.Upload();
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
    swingRemaining_=0;airborne_=lastRunning_=false;runJump_=0;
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
                             BlockGesture gesture,Block usedItem,float dt,bool guard){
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
    const bool right=p.belt[p.selected].amount>0;
    const bool left=p.Offhand().amount>0&&(!right||(!CarryBlock(p.belt[p.selected].type)&&!CarryBlock(p.Offhand().type)));
    const bool carry=CarryBlock(p.belt[p.selected].type)||(!right&&CarryBlock(p.Offhand().type));
    const char* upper=carry?"BlockCarry":p.stance==Stance::Crouching?(speed>.3f?"SwordCrouchWalk":"SwordCrouch"):"SwordIdle";
    const char* clip="Idle";
    if(auto mount=w.Mount()){clip="Mounted";bodyYaw_=-mount->yaw;}
    else if(motion.Swimming()!=WaterMotion::Dry){
        clip=motion.Swimming()==WaterMotion::Tread?"SwimIdle":
             motion.Swimming()==WaterMotion::Fast?"SwimFreestyle":"SwimBreaststroke";
    }else if(!motion.Grounded()&&!p.flying){
        if(!airborne_)runJump_=lastRunning_&&motion.VerticalSpeed()>0?(leftFootAhead_?2:1):0;
        clip=runJump_==1?"RunJump1":runJump_==2?"RunJump2":motion.VerticalSpeed()>0?"Jump":"Fall";
    }else if(p.stance==Stance::Crouching)clip=speed>.3f?"CrouchWalk":"CrouchIdle";
    else if(motion.Sprinting()&&speed>.35f)clip="Run";
    else if(speed>.35f)clip="Walk";
    if(guard)upper=right?(left?"SwordGuardDual":"SwordGuardRight"):
        left?"SwordGuardLeft":(input.sneak?"UnarmedGuardLeft":"UnarmedGuardRight");
    airborne_=!motion.Grounded();
    if(!airborne_){
        lastRunning_=motion.Sprinting()&&speed>.35f;
        auto soles=renderer.FeetOnGround({},0);
        leftFootAhead_=soles[0].point.z<soles[1].point.z;
    }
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
    bool slash=gesture==BlockGesture::SlashLeft||gesture==BlockGesture::SlashRight;
    if(slash||(gesture==BlockGesture::Break&&usedItem!=Block::Air)){
        swingLeft_=gesture==BlockGesture::SlashLeft;hitThisSwing_=false;
        swingItem_=slash?IronShortSword:usedItem;
        const auto* tool=ToolFor(swingItem_);
        swingRemaining_=tool?1.f/tool->attacksPerSecond:.42f;
    }
    if(guard||w.mountedDragon||(swingLeft_?p.Offhand().type:p.belt[p.selected].type)!=swingItem_)swingRemaining_=0;
    const int samples=swingRemaining_>0?std::max(1,int(std::ceil(dt*120.f))):1;
    for(int step=0;step<samples;++step){
        const float delta=dt/samples;
        renderer.PoseTraveler(clip,step==0?gesture:BlockGesture::None,poseTime_,delta,bodyYaw_,
            std::remainder(p.yaw-bodyYaw_,2*PI),p.pitch,p.belt[p.selected].amount>0||(releaseTime_>0&&placedSlot_==p.selected),left,
            motion.Grounded()&&!p.flying&&!w.mountedDragon&&motion.Swimming()==WaterMotion::Dry?&w:nullptr,forging?&hand:nullptr,gesture==BlockGesture::Break&&ToolFor(usedItem)?ToolFor(usedItem)->attacksPerSecond:0.f,upper);
        if(swingRemaining_>0&&!hitThisSwing_&&ItemTouchesMob(renderer,w,swingItem_,swingLeft_)){
            hitThisSwing_=true;
            if(w.recipe.mode!=Mode::Creative&&ToolFor(swingItem_))w.player.Slot(swingLeft_?OffhandSlot:p.selected).Wear();
        }
        swingRemaining_=std::max(0.f,swingRemaining_-delta);
    }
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
bool RealmView::ItemTouchesMob(const TitleScene& renderer,VoxelWorld& w,Block item,bool left) const{
    const auto& p=w.player;
    Vector3 feet{p.x,p.y,p.z},eye{p.x,p.y+p.Eye(),p.z};
    Matrix grip{};
    if(!renderer.TravelerGrip(feet,bodyYaw_,grip,left))return false;
    const auto shape=CarryBlock(item)?carriedBlock(renderer,feet,bodyYaw_):item==IronShortSword?renderer.SwordTransform(feet,bodyYaw_,left):HeldItemPose(item,grip,PI-bodyYaw_);
    const Mesh& mesh=item==DragonStaff?*dragonSpear_.RestMeshes()[0]:held_[int(item)];
    std::optional<ItemContact> geometry;
    const auto center=Vector3Transform({},shape);
    auto near=[&](Vector3 point,float radius){
        float extent=2.f+radius;
        if(Vector3DistanceSqr(center,point)>extent*extent)return false;
        if(!w.ClearDropPath({eye.x,eye.y,eye.z},{center.x,center.y,center.z}))return false;
        if(!geometry)geometry.emplace(mesh,shape);
        return true;
    };
    for(auto& g:w.goblins)if(g.health>0&&near({g.x,g.y+.75f,g.z},1.4f)&&
        goblinRenderer_.Touches(g,*geometry))return w.StrikeGoblin(g.id,item);
    for(auto& f:w.fish)if(f.health>0&&near({f.x,f.y,f.z},1.5f*f.Growth())&&
        fishRenderer_.Touches(f,*geometry))return w.StrikeFish(f.id,item);
    for(auto& d:w.dragons)if(d.health>0&&near({d.x,d.y,d.z},d.BodyHeight()+d.BodyRadius()*3)&&
        dragonRenderer_.Touches(d,*geometry))return w.StrikeDragon(d.id,item);
    return false;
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
struct TerrainVertex {Vector3 position,normal;Vector2 uv;Color color;Vector4 tangent;};
struct SceneryGeometry {
    Batch solid,water,glass;
    std::vector<TerrainVertex> packedLand,packedWater;
    std::vector<float> raySurface;
    BoundingBox waterBounds{};
    MineralGlowField oreGlow;
    ReflectiveSurfaces surfaceAreas;
    std::shared_ptr<SurfaceSheet> survey;
    std::array<Color,Chunk*Chunk> painting;
    unsigned paintingDay=0;
    std::array<std::vector<Matrix>,PlantCount> plants;
    std::vector<CanopyCell> canopy;
    std::vector<TerrainRange> ranges;
    std::map<Block,std::vector<Matrix>> trees;
    float low=Ceiling,high=Bottom;
    void Measure(){
        for(auto p:solid.positions){low=std::min(low,p.y);high=std::max(high,p.y);}
        if(!water.positions.empty()){
            waterBounds.min=waterBounds.max=water.positions.front();
            for(auto p:water.positions){
                low=std::min(low,p.y);high=std::max(high,p.y);
                waterBounds.min=Vector3Min(waterBounds.min,p);
                waterBounds.max=Vector3Max(waterBounds.max,p);
            }
        }
        for(const auto& [type,poses]:trees)for(const auto& pose:poses){
            low=std::min(low,pose.m13);high=std::max(high,pose.m13+2.f);
        }
    }
};
class HorizonColumns {
    using Key=VoxelWorld::ChunkPos;
    std::mutex mutex_;
    std::map<Key,std::shared_future<std::shared_ptr<LodChunk>>> chunks_,coarseChunks_;
    std::deque<Key> order_,coarseOrder_;
public:
    const std::filesystem::path directory;
    std::atomic_uint diskHits{0},written{0};
    explicit HorizonColumns(std::filesystem::path path):directory(std::move(path)){}
    std::shared_ptr<LodChunk> get(const VoxelWorld& world,Key key,bool coarse=false){
        const bool natural=!world.HasTrackedTerrain()||(!world.Explored(key.first*Chunk,key.second*Chunk)&&world.Extras(key).empty());
        if(!natural)return world.ScenerySnapshot(key).MakeLodChunk();
        std::promise<std::shared_ptr<LodChunk>> producer;
        {
            std::unique_lock lock(mutex_);
            auto& table=coarse?coarseChunks_:chunks_;
            if(auto it=table.find(key);it!=table.end()){
                auto result=it->second;lock.unlock();return result.get();
            }
            if(!coarse){
                if(auto it=chunks_.find(key);it!=chunks_.end()){
                    auto result=it->second;lock.unlock();return result.get();
                }
            }else if(auto it=chunks_.find(key);it!=chunks_.end()){
                auto result=it->second;lock.unlock();return result.get();
            }
            table.emplace(key,producer.get_future().share());
        }
        try{
            auto data=coarse?world.MakeCoarseLodChunk(key):world.ScenerySnapshot(key).MakeLodChunk();
            producer.set_value(data);
            std::lock_guard lock(mutex_);
            auto& table=coarse?coarseChunks_:chunks_;
            auto& queue=coarse?coarseOrder_:order_;
            queue.push_back(key);
            const size_t limit=coarse?6144:3072;
            if(queue.size()>limit){table.erase(queue.front());queue.pop_front();}
            return data;
        }catch(...){
            producer.set_exception(std::current_exception());
            std::lock_guard lock(mutex_);
            (coarse?coarseChunks_:chunks_).erase(key);throw;
        }
    }
};
namespace {
void packTerrain(Batch& batch,std::vector<TerrainVertex>& out){
    out.reserve(batch.positions.size());
    for(size_t i=0;i<batch.positions.size();++i)
        out.push_back({batch.positions[i],batch.normals[i],batch.tex[i],batch.color[i],batch.tangent[i]});
    auto indices=std::move(batch.indices);
    batch={};
    batch.indices=std::move(indices);
}
std::shared_ptr<SceneryGeometry> bakeScenery(VoxelWorld snapshot,TerrainDetail detail){
    auto result=std::make_shared<SceneryGeometry>();
    if(detail!=TerrainDetail::Full&&snapshot.SceneryHasSkyIslands())detail=snapshot.recipe.terrain==TerrainPreset::FloatingIslands?TerrainDetail::Full:TerrainDetail::Surface;
    else if(detail>=TerrainDetail::Horizon&&snapshot.HasSceneryEdits())detail=TerrainDetail::Surface;
    snapshot.GenerateScenery();
    auto origin=snapshot.ChunkOrigin(0);
    result->survey=std::make_shared<SurfaceSheet>(snapshot.SurveySurface({origin.x/Chunk,origin.z/Chunk}));
    static const std::array<BlockModel,3+TreeLinkCount> unusedModels{};
    std::vector<SceneryProp> props;
    result->solid=landGeometry(snapshot,0,result->glass,result->oreGlow,result->canopy,result->plants,unusedModels,{}, {}, {},&props,nullptr,{},nullptr,detail);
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
    result->water=waterGeometry(snapshot,0,&result->surfaceAreas,{},detail!=TerrainDetail::Full);
    result->ranges=result->solid.SurfaceRanges();
    result->solid.CompactQuads();result->water.CompactQuads();
    result->Measure();
    packTerrain(result->solid,result->packedLand);packTerrain(result->water,result->packedWater);
    return result;
}

std::shared_ptr<SceneryGeometry> bakeColumnHorizon(const VoxelWorld& world,HorizonColumns& cache,
                                                    int cx,int cz,int span,const std::atomic_bool& cancelled){
    auto geometry=std::make_shared<SceneryGeometry>();
    const int step=std::max(4,span*Chunk/8),cells=span*Chunk/step,pitch=cells+2;
    std::vector<LodColumn> columns(pitch*pitch);
    const int sample=step>=8?step/2:step;
    bool pristine=!world.HasSceneryEdits()&&!cache.directory.empty();
    if(pristine&&world.HasTrackedTerrain()){
        for(int z=-step;pristine&&z<span*Chunk+step;z+=sample)for(int x=-step;x<span*Chunk+step;x+=sample)
            if(world.Explored(cx*Chunk+x+sample/2,cz*Chunk+z+sample/2)){pristine=false;break;}
    }
    auto path=cache.directory/std::to_string(span)/(std::to_string(cx)+"_"+std::to_string(cz)+".awd");
    if(pristine&&horizon::readSection(path,columns))++cache.diskHits;
    else{
        const bool coarse=span>=16&&world.recipe.terrain!=TerrainPreset::FloatingIslands;
        std::map<VoxelWorld::ChunkPos,std::shared_ptr<LodChunk>> sources;
        auto sampleAt=[&](int wx,int wz)->const LodColumn*{
            VoxelWorld::ChunkPos key{int(std::floor(wx/16.)),int(std::floor(wz/16.))};
            auto& data=sources[key];if(!data)data=cache.get(world,key,coarse);
            return &data->columns[((wz&15)/4)*4+(wx&15)/4];
        };
        for(int j=-1;j<=cells;++j)for(int i=-1;i<=cells;++i){
            if(cancelled)return geometry;
            const int x=cx*Chunk+i*step+sample/2,z=cz*Chunk+j*step+sample/2;
            auto& c=columns[(j+1)*pitch+i+1];
            if(sample==step)c=*sampleAt(x,z);
            else c=horizon::reduce({sampleAt(x,z),sampleAt(x+sample,z),sampleAt(x,z+sample),sampleAt(x+sample,z+sample)});
        }
        if(pristine&&!cancelled&&horizon::writeSection(path,columns))++cache.written;
    }
    for(int j=0;j<cells;++j)for(int i=0;i<cells;++i){
        const int index=(j+1)*pitch+1+i;
        const auto& column=columns[index];
        const float x=float(cx*Chunk+i*step),z=float(cz*Chunk+j*step);
        for(size_t n=0;n<column.spans.size();++n){
            const auto& s=column.spans[n];
            const auto m=s.material;
            bool wet=m==Block::Water;
            Color color=WHITE;
            if(m==Block::Grass||IsCanopy(m))color=biomeTint(VegetationTint(column.habitat,IsCanopy(m)));
            if(m==ForestPiece(TreeSpecies::Cherry,1))color={212,199,212,255};
            auto face=[&](int f,int low,int high){
                auto& batch=wet?geometry->water:geometry->solid;
                std::array<Vector3,4> points;
                const float roof=float(high)-(wet&&high==s.high?1.f-FullSurface:0.f);
                for(int k=0;k<4;++k){
                    auto corner=cube[corners[f][k]];
                    points[k]={x+step*corner.x,corner.y?roof:float(low),z+step*corner.z};
                }
                std::array<float,4> ao{1,1,1,1};
                if(!wet)for(int k=0;k<4;++k){
                    const auto corner=cube[corners[f][k]];
                    ao[k]=cornerOcclusion({i,corner.y?high-1:low,j},f,k,[&](Cell q){
                        const auto& spans=columns[(q.z+1)*pitch+q.x+1].spans;
                        auto it=std::lower_bound(spans.begin(),spans.end(),q.y,[](const LodSpan& a,int y){return a.high<=y;});
                        return it!=spans.end()&&it->low<=q.y&&BlocksLight(it->material);
                    });
                }
                batch.Quad(points,wet?16:tileFor(m,f),color,false,ao);
                if(!wet)for(auto it=batch.tangent.end()-6;it!=batch.tangent.end();++it)*it={1.f-it->w,0,0,-6};
            };
            if(n+1==column.spans.size()||column.spans[n+1].low>s.high||
               (!wet&&column.spans[n+1].material==Block::Water))face(0,s.low,s.high);
            if(s.low>world.FloorY()&&(n==0||column.spans[n-1].high<s.low))face(1,s.low,s.high);
            for(int f=2;f<6;++f){
                auto d=outward[f];
                const auto& neighbor=columns[index+d.x+d.z*pitch].spans;
                int y=s.low;
                auto it=std::lower_bound(neighbor.begin(),neighbor.end(),y,[](const LodSpan& a,int h){return a.high<=h;});
                for(;it!=neighbor.end()&&it->low<s.high;++it){
                    if(!wet&&it->material==Block::Water)continue;
                    if(it->low>y)face(f,y,std::min<int>(s.high,it->low));
                    y=std::max<int>(y,it->high);
                    if(y>=s.high)break;
                }
                if(y<s.high)face(f,y,s.high);
            }
        }
    }
    geometry->solid.CompactQuads();geometry->water.CompactQuads();geometry->Measure();
    return geometry;
}
std::shared_ptr<SceneryGeometry> bakeHorizon(VoxelWorld snapshot,int x,int z,int span){
    auto result=std::make_shared<SceneryGeometry>();
    const int resolution=span>=2?32:16,step=span*Chunk/resolution;
    const int ox=x*Chunk,oz=z*Chunk,floor=snapshot.FloorY();
    const bool floating=snapshot.recipe.terrain==TerrainPreset::FloatingIslands;
    const auto samples=snapshot.Horizon(ox,oz,span*Chunk/8);
    // Keep distant contours on an integral voxel grid. Flat runs share faces
    // so the finer silhouette does not require a quad for every column.
    std::array<int,81> underside{};
    if(floating)for(int j=0;j<9;++j)for(int i=0;i<9;++i){
        int bottom=samples[j*9+i].ground;
        while(bottom>floor&&IsSolid(snapshot.Get(ox+i*span*Chunk/8,bottom-1,oz+j*span*Chunk/8)))--bottom;
        underside[j*9+i]=bottom;
    }
    struct Top {int height,water,bottom;Block material;Color color;};
    std::vector<Top> tops;
    tops.reserve(resolution*resolution);
    for(int j=0;j<resolution;++j)for(int i=0;i<resolution;++i){
        const float u=(i+.5f)*8/resolution,v=(j+.5f)*8/resolution;
        const int a=int(u),b=int(v);
        auto ground=[&](int dx,int dz){return float(samples[(b+dz)*9+a+dx].ground);};
        const float h=std::lerp(std::lerp(ground(0,0),ground(1,0),u-a),
                               std::lerp(ground(0,1),ground(1,1),u-a),v-b);
        const auto& sample=samples[int(std::round(v))*9+int(std::round(u))];
        const bool wet=sample.block==Block::Water;
        const Block material=sample.ground<floor?Block::Air:wet?(sample.surface>snapshot.SeaCell()+2?RiverClay:Block::Sand):sample.block;
        const int bottom=floating?underside[int(std::round(v))*9+int(std::round(u))]:floor;
        // Preserve the surveyed river/lake bed below the water surface.
        // A fixed depth produces an artificial underwater shelf at LOD joins.
        const int height=material==Block::Air?floor:floating?sample.ground:
            wet?std::min(sample.surface-1,int(std::lround(h))):int(std::lround(h));
        const Color tint=material==Block::Grass?biomeTint(VegetationTint(sample.habitat,false)):WHITE;
        tops.push_back({height,wet?sample.surface:floor,bottom,material,tint});
    }
    auto rectangles=[&](int plane){
        const bool water=plane==1,bottom=plane==2;
        std::vector<unsigned char> used(tops.size());
        for(int j=0;j<resolution;++j)for(int i=0;i<resolution;++i){
            const auto& top=tops[j*resolution+i];
            if(used[j*resolution+i]||top.material==Block::Air||(water&&top.water<=top.height))continue;
            auto same=[&](int x,int z){
                const auto& other=tops[z*resolution+x];
                if(used[z*resolution+x])return false;
                if(water)return other.water==top.water&&other.water>other.height;
                if(bottom)return other.material!=Block::Air&&other.bottom==top.bottom;
                return other.height==top.height&&other.material==top.material&&ColorIsEqual(other.color,top.color);
            };
            int width=1,depth=1;
            while(i+width<resolution&&same(i+width,j))++width;
            while(j+depth<resolution){
                int k=0;while(k<width&&same(i+k,j+depth))++k;
                if(k<width)break;
                ++depth;
            }
            for(int z=0;z<depth;++z)for(int x=0;x<width;++x)used[(j+z)*resolution+i+x]=1;
            const float x0=float(ox+i*step),z0=float(oz+j*step);
            const float y=water?top.water+FullSurface-.03f:bottom?float(top.bottom):top.height+.875f;
            const std::array<Vector3,4> points{{{x0,y,z0},{x0,y,z0+depth*step},
                {x0+width*step,y,z0+depth*step},{x0+width*step,y,z0}}};
            if(water)result->water.Quad(points,16,WHITE);
            else result->solid.Quad(points,tileFor(bottom?Block::Stone:top.material,0),bottom?WHITE:top.color,bottom);
        }
    };
    rectangles(0);rectangles(1);
    if(floating){
        rectangles(2);
        for(int j=0;j<resolution;++j)for(int i=0;i<resolution;++i){
            const auto& top=tops[j*resolution+i];if(top.material==Block::Air)continue;
            const float x0=float(ox+i*step),z0=float(oz+j*step),y=top.height+.875f,low=float(top.bottom);
            const std::array<Vector3,4> points{{{x0,y,z0},{x0,y,z0+step},{x0+step,y,z0+step},{x0+step,y,z0}}};
            for(int edge=0;edge<4;++edge){
                const auto a=points[edge],b=points[(edge+1)%4];
                const std::array<Vector3,4> side{{a,{a.x,low,a.z},{b.x,low,b.z},b}};
                result->solid.Quad(side,tileFor(Block::Stone,3),WHITE);
            }
        }
    }
    // Tiles share terrain samples along their edges. Join the outermost cell
    // to that edge elevation just as we join adjacent cells inside the tile.
    auto walls=[&](bool alongX,int edge){
        auto heights=[&](int u){
            auto height=[&](int index){
                if(index<0||index>=resolution){
                    const int border=index<0?0:8;
                    const float t=(u+.5f)*8/resolution;
                    const int k=int(t);
                    const int first=alongX?k*9+border:border*9+k;
                    const int second=first+(alongX?9:1);
                    return float(std::lround(std::lerp(float(samples[first].ground),
                                                      float(samples[second].ground),t-k)))+.875f;
                }
                const auto& top=alongX?tops[u*resolution+index]:tops[index*resolution+u];
                return top.material==Block::Air?float(floor):top.height+.875f;
            };
            const float a=height(edge-1),b=height(edge);
            return std::tuple{std::min(a,b),std::max(a,b),alongX?a>b:a<b};
        };
        for(int u=0;u<resolution;){
            const auto [low,high,reverse]=heights(u);
            int end=u+1;
            while(end<resolution&&heights(end)==std::tuple{low,high,reverse})++end;
            if(high>low){
                const Vector3 a=alongX?Vector3{float(ox+edge*step),high,float(oz+u*step)}:
                                          Vector3{float(ox+u*step),high,float(oz+edge*step)};
                const Vector3 b=alongX?Vector3{a.x,high,float(oz+end*step)}:Vector3{float(ox+end*step),high,a.z};
                const std::array<Vector3,4> side{{a,{a.x,low,a.z},{b.x,low,b.z},b}};
                result->solid.Quad(side,tileFor(Block::Stone,3),WHITE,reverse);
            }
            u=end;
        }
    };
    if(!floating)for(int edge=0;edge<=resolution;++edge){walls(true,edge);walls(false,edge);}
    result->solid.CompactQuads();result->water.CompactQuads();result->Measure();
    return result;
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
Mesh sceneryMesh(const std::vector<TerrainVertex>& vertices,const std::vector<unsigned short>& indices){
    Mesh mesh{};
    if(vertices.empty())return mesh;
    mesh.vertexCount=int(vertices.size());
    mesh.triangleCount=int(indices.empty()?vertices.size():indices.size())/3;
    // Raylib owns the VAO and frees each populated vboId exactly once.
    mesh.vboId=static_cast<unsigned*>(MemAlloc(MAX_MESH_VERTEX_BUFFERS*sizeof(unsigned)));
    std::fill_n(mesh.vboId,MAX_MESH_VERTEX_BUFFERS,0u);
    mesh.vaoId=rlLoadVertexArray();rlEnableVertexArray(mesh.vaoId);
    mesh.vboId[0]=rlLoadVertexBuffer(vertices.data(),int(vertices.size()*sizeof(TerrainVertex)),false);
    rlEnableVertexBuffer(mesh.vboId[0]);
    auto attribute=[](int slot,int components,int type,int offset){
        rlSetVertexAttribute(slot,components,type,type==RL_UNSIGNED_BYTE,sizeof(TerrainVertex),offset);
        rlEnableVertexAttribute(slot);
    };
    attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION,3,RL_FLOAT,offsetof(TerrainVertex,position));
    attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL,3,RL_FLOAT,offsetof(TerrainVertex,normal));
    attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD,2,RL_FLOAT,offsetof(TerrainVertex,uv));
    attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR,4,RL_UNSIGNED_BYTE,offsetof(TerrainVertex,color));
    attribute(RL_DEFAULT_SHADER_ATTRIB_LOCATION_TANGENT,4,RL_FLOAT,offsetof(TerrainVertex,tangent));
    if(!indices.empty()){
        mesh.indices=static_cast<unsigned short*>(copy(indices));
        mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES]=rlLoadVertexBufferElement(indices.data(),int(indices.size()*sizeof(unsigned short)),false);
    }
    rlDisableVertexArray();rlDisableVertexBuffer();
    return mesh;
}
}
class TerrainBaker {
    using Work=std::packaged_task<std::shared_ptr<SceneryGeometry>()>;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Work> resident_,scenery_;
    unsigned residentStreak_=0;
    bool stopping_=false;
    std::vector<std::thread> threads_;
    void Run(){
        for(;;){
            Work work;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock,[&]{return stopping_||!resident_.empty()||!scenery_.empty();});
                if(stopping_)return;
                const bool near=!resident_.empty()&&(scenery_.empty()||residentStreak_<2);
                auto& queue=near?resident_:scenery_;
                work=std::move(queue.front());queue.pop_front();
                residentStreak_=near?std::min(residentStreak_+1,2u):0;
            }
            work();
        }
    }
public:
    TerrainBaker(){
        unsigned count=std::clamp(std::thread::hardware_concurrency()/2,1u,6u);
        for(unsigned i=0;i<count;++i)threads_.emplace_back([this]{Run();});
    }
    ~TerrainBaker(){
        {std::lock_guard lock(mutex_);stopping_=true;}
        wake_.notify_all();
        for(auto& thread:threads_)thread.join();
    }
    template<class F> auto Submit(F work,bool near=false){
        Work job(std::move(work));
        auto future=job.get_future();
        {std::lock_guard lock(mutex_);(near?resident_:scenery_).emplace_back(std::move(job));}
        wake_.notify_one();return future;
    }
};
// Keep interaction feedback synchronous, but compile streamed terrain on private
// world snapshots. Only the render thread owns Mesh and mineral-light textures.
int RealmView::StreamMeshes(VoxelWorld& w,int budget){
    auto interactive=[&](int ch){
        auto o=w.ChunkOrigin(ch);
        auto touches=[&](Cell p){return p.x>=o.x-1&&p.x<=o.x+Chunk&&p.z>=o.z-1&&p.z<=o.z+Chunk;};
        return w.felledChunks.contains(ch)||(shaking_&&touches(*shaking_))||
            std::any_of(placements_.begin(),placements_.end(),[&](const auto& fx){return touches(fx.cell);});
    };
    // An older asynchronous result must never replace an immediate player edit.
    for(auto it=w.dirty.begin();it!=w.dirty.end();){
        int ch=*it++;
        if(!interactive(ch))continue;
        for(auto& job:residentJobs_)if(job.slot==ch)job.land=false;
        BuildChunk(w,ch,false);
    }
    const double deadline=GetTime()+.002;
    for(auto it=residentJobs_.begin();it!=residentJobs_.end()&&GetTime()<deadline;){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        const int ch=it->slot;
        auto data=it->result.get();
        if(w.ChunkOrigin(ch)==it->origin){
            if(it->land&&!w.dirty.contains(ch)){
                RelocateLand(w,ch);
                freeGpuMesh(land_[ch]);freeGpuMesh(glass_[ch]);
                land_[ch]=sceneryMesh(data->packedLand,data->solid.indices);glass_[ch]=sceneryMesh(data->glass);
                raySurfaces_[ch]=std::move(data->raySurface);
                oreGlow_[ch].Upload(data->oreGlow);
                branches_[ch]=std::move(data->trees);canopies_[ch]=std::move(data->canopy);
                vegetation_[ch]=std::move(data->plants);landRanges_[ch]=std::move(data->ranges);
                meshLightVersions_[ch]=it->lightVersion;
                auto o=it->origin;
                landBounds_[ch]={{float(o.x-1),data->low-1,float(o.z-1)},
                                 {float(o.x+Chunk+1),data->high+2,float(o.z+Chunk+1)}};
            }
            if(it->water&&(!w.waterDirty.contains(ch)||!interactive(ch))){
                freeGpuMesh(water_[ch]);water_[ch]=sceneryMesh(data->packedWater,data->water.indices);
                waterOrigins_[ch]=it->origin;surfaceAreas_[ch]=std::move(data->surfaceAreas);
                if(water_[ch].vertexCount)waterBounds_[ch]=data->waterBounds;
            }
        }
        it=residentJobs_.erase(it);
    }
    // An edit can also dirty a neighbouring chunk while a snapshot is compiling.
    // Its dirty flag survives publication; a job for an old ring slot is discarded.
    for(int i=0;i<budget&&GetTime()<deadline;++i){
        int chosen=-1;float best=std::numeric_limits<float>::max();
        auto consider=[&](int ch){
            if(std::any_of(residentJobs_.begin(),residentJobs_.end(),[&](const auto& job){return job.slot==ch;}))return;
            auto o=w.ChunkOrigin(ch);
            const float dx=w.player.x-o.x-Chunk*.5f,dz=w.player.z-o.z-Chunk*.5f,dist=dx*dx+dz*dz;
            if(dist<best){best=dist;chosen=ch;}
        };
        for(int ch:w.dirty)consider(ch);
        for(int ch:w.waterDirty)consider(ch);
        if(chosen<0)break;
        auto o=w.ChunkOrigin(chosen);
        if(interactive(chosen)){
            BuildChunk(w,chosen,!w.dirty.contains(chosen));
            continue;
        }
        if(residentJobs_.size()>=6)break;
        const bool land=w.dirty.contains(chosen),water=w.waterDirty.contains(chosen);
        const VoxelWorld::ChunkPos pos{o.x/Chunk,o.z/Chunk};
        if(!terrainBaker_)terrainBaker_=std::make_shared<TerrainBaker>();
        auto task=terrainBaker_->Submit([this,input=w.CaptureScenery(pos),land,water]{
            auto snapshot=input.Materialize();
            auto data=std::make_shared<SceneryGeometry>();
            if(land){
                data->solid=landGeometry(snapshot,0,data->glass,data->oreGlow,data->canopy,data->plants,
                                         treeParts_,cacti_,desert_,{},nullptr,nullptr,{},&data->trees);
                data->ranges=data->solid.SurfaceRanges();
            }
            if(water)data->water=waterGeometry(snapshot,0,&data->surfaceAreas);
            data->Measure();
            if(land){
                data->raySurface=data->solid.RaySurface();
                data->solid.CompactQuads();
                packTerrain(data->solid,data->packedLand);
            }
            if(!data->water.positions.empty()){
                auto& bounds=data->waterBounds;
                bounds.min=bounds.max=data->water.positions.front();
                for(auto p:data->water.positions){bounds.min=Vector3Min(bounds.min,p);bounds.max=Vector3Max(bounds.max,p);}
                data->water.CompactQuads();
                packTerrain(data->water,data->packedWater);
            }
            return data;
        },true);
        residentJobs_.push_back({chosen,o,land,water,w.LightVersion(pos),std::move(task)});
        w.dirty.erase(chosen);w.waterDirty.erase(chosen);w.lightingDirty.erase(chosen);
    }
    return int(residentJobs_.size()+w.dirty.size()+w.waterDirty.size());
}
RealmView::~RealmView(){terrainBaker_.reset();}
namespace {
void releasePatch(auto& patch){
    freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);freeGpuMesh(patch.glass);patch.oreGlow.Clear();
}
}
void RealmView::RestartViewDistance(int chunks){
    // Both streaming queues reconcile pending work against their new radius.
    // Resident meshes and in-flight snapshots in the overlap are still valid.
    farChunks_=-1;horizonRange_=-1;
    TraceLog(LOG_INFO,"TERRAIN RELOAD: %d chunks",chunks);
}
void RealmView::ClearScenery(){
    for(auto& job:horizonJobs_)*job.cancelled=true;
    terrainBaker_.reset();
    if(horizonColumns_)TraceLog(LOG_INFO,"HORIZON CACHE: %u read, %u written",horizonColumns_->diskHits.load(),horizonColumns_->written.load());
    horizonColumns_.reset();residentJobs_.clear();retiringScenery_.clear();
    for(auto& patch:fadingScenery_)releasePatch(patch);
    fadingScenery_.clear();
    horizonJobs_.clear();horizonQueue_.clear();
    for(auto& [key,patch]:horizon_){freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);}
    if(!horizon_.empty())TraceLog(LOG_INFO,"HORIZON: %u sections resident at shutdown",unsigned(horizon_.size()));
    horizon_.clear();horizonRange_=-1;
    if(terrainFence_)gfx::Release(terrainFence_);terrainFence_=nullptr;uploadedTerrain_=false;
    sceneryJobs_.clear();sceneryQueue_.clear();
    for(auto& [key,patch]:distant_){freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);freeGpuMesh(patch.glass);patch.oreGlow.Clear();}
    if(fullUploads_)TraceLog(LOG_INFO,"TERRAIN: uploaded %u block chunks; longest commit %.2f ms",fullUploads_,slowestUpload_);
    distant_.clear();fullUploads_=0;slowestUpload_=0;farChunks_=-1;farResidentRevision_=0;
}
namespace { constexpr int DetailedTerrainRange=40; }
std::shared_ptr<HorizonColumns> RealmView::ColumnCache(const VoxelWorld& w){
    if(!horizonColumns_){
        const auto& recipe=w.recipe;
        const auto id=std::to_string(recipe.seed)+"-"+std::to_string(int(recipe.terrain))+"-"+
            std::to_string(recipe.landscape)+"-"+std::to_string(recipe.relief)+"-"+std::to_string(recipe.plants)+"-"+
            std::to_string(w.beacon.x)+"-"+std::to_string(w.beacon.z);
        horizonColumns_=std::make_shared<HorizonColumns>(horizonStorage_.empty()?std::filesystem::path{}:horizonStorage_/"v1"/id);
    }
    return horizonColumns_;
}
void RealmView::UpdateHorizon(const VoxelWorld& w,int chunks){
    const int cx=int(std::floor(w.player.x/Chunk)),cz=int(std::floor(w.player.z/Chunk));
    auto stamp=[&](HorizonKey key){
        auto [x,z,span]=key;
        int level=std::min<int>(VoxelWorld::SurveyLevels-1,std::countr_zero(unsigned(span)));
        int size=1<<level;uint64_t version=0;
        for(int j=0;j<span;j+=size)for(int i=0;i<span;i+=size)
            version=std::max(version,w.SurveyStamp(level,{int(std::floor(double(x+i)/size)),int(std::floor(double(z+j)/size))}));
        return version;
    };
    const bool changed=w.mapRevision!=horizonRevision_&&GetTime()>=nextHorizonRevisionCheck_;
    if(changed){
        horizonRevision_=w.mapRevision;nextHorizonRevisionCheck_=GetTime()+.4;
        for(auto& [key,patch]:horizon_)if(patch.visible&&patch.surveyStamp!=stamp(key)&&
            std::find(horizonQueue_.begin(),horizonQueue_.end(),key)==horizonQueue_.end()&&
            std::none_of(horizonJobs_.begin(),horizonJobs_.end(),[&](auto& job){return job.key==key;}))
            horizonQueue_.push_back(key);
    }
    const bool moved=horizonRange_!=chunks||horizonCenterX_!=cx||horizonCenterZ_!=cz;
    if(moved){
        horizonRange_=chunks;horizonCenterX_=cx;horizonCenterZ_=cz;
        std::set<HorizonKey> wanted;
        auto split=[&](auto&& self,int x,int z,int span)->void{
            const float dx=std::max({float(x-cx),0.f,float(cx-x-span)});
            const float dz=std::max({float(z-cz),0.f,float(cz-z-span)});
            const float nearest=std::hypot(dx,dz);
            const float farthest=std::hypot(float(std::max(std::abs(x-cx),std::abs(x+span-cx))),
                                           float(std::max(std::abs(z-cz),std::abs(z+span-cz))));
            if(nearest>chunks+1||farthest<DetailedTerrainRange)return;
            if(span>1&&(nearest<DetailedTerrainRange+1||span>std::max(2.f,nearest*.25f))){
                const int half=span/2;
                for(int j=0;j<2;++j)for(int i=0;i<2;++i)self(self,x+i*half,z+j*half,half);
            }else wanted.emplace(x,z,span);
        };
        if(chunks>DetailedTerrainRange){
            int span=64;
            while(span<chunks*2)span*=2;
            const int x0=int(std::floor(double(cx-chunks)/span))*span,z0=int(std::floor(double(cz-chunks)/span))*span;
            for(int z=z0;z<cz+chunks;z+=span)for(int x=x0;x<cx+chunks;x+=span)split(split,x,z,span);
        }
        for(auto& [key,patch]:horizon_)patch.visible=wanted.contains(key);
        horizonQueue_.clear();
        for(auto key:wanted)if((!horizon_.contains(key)||horizon_.at(key).surveyStamp!=stamp(key))&&std::none_of(horizonJobs_.begin(),horizonJobs_.end(),[&](const auto& job){return job.key==key;}))horizonQueue_.push_back(key);
        for(auto& job:horizonJobs_)if(!wanted.contains(job.key)){*job.cancelled=true;job.key=HorizonKey{0,0,0};}
    }
    const auto forward=Vector2Normalize({drawCamera_.target.x-drawCamera_.position.x,drawCamera_.target.z-drawCamera_.position.z});
    if(moved||changed||Vector2DotProduct(forward,horizonForward_)<.96f){
        horizonForward_=forward;
        auto priority=[&](HorizonKey key){
            auto [x,z,span]=key;
            const float distance=std::hypot(std::max({float(x-cx),0.f,float(cx-x-span)}),
                                            std::max({float(z-cz),0.f,float(cz-z-span)}));
            const Vector2 bearing=Vector2Normalize({x+.5f*span-cx,z+.5f*span-cz});
            const bool offscreen=Vector2DotProduct(bearing,forward)<cameraCone_;
            return std::tuple{int(distance/4.f),offscreen,distance,key};
        };
        std::vector<decltype(priority(HorizonKey{}))> ranked;
        ranked.reserve(horizonQueue_.size());
        for(const auto& key:horizonQueue_)ranked.push_back(priority(key));
        std::sort(ranked.rbegin(),ranked.rend());
        for(size_t i=0;i<ranked.size();++i)horizonQueue_[i]=std::get<3>(ranked[i]);
    }
    const double deadline=GetTime()+(sceneryQueue_.empty()?.002:.001);
    for(auto it=horizonJobs_.begin();it!=horizonJobs_.end()&&GetTime()<deadline;){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        auto data=it->result.get();
        auto [x,z,span]=it->key;
        if(span){
            auto& patch=horizon_[it->key];
            if(!patch.entered)patch.entered=GetTime();
            patch.surveyStamp=it->stamp;
            freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);
            patch.mesh=sceneryMesh(data->solid);patch.water=sceneryMesh(data->water);
            patch.bounds={{float(x*Chunk),data->low-2,float(z*Chunk)},
                          {float((x+span)*Chunk),data->high+2,float((z+span)*Chunk)}};
            patch.waterBounds=data->waterBounds;
        }
        it=horizonJobs_.erase(it);
    }
    const size_t horizonLimit=sceneryQueue_.empty()?8u:3u;
    while(horizonJobs_.size()<horizonLimit&&!horizonQueue_.empty()&&GetTime()<deadline){
        const auto key=horizonQueue_.back();horizonQueue_.pop_back();
        auto [x,z,span]=key;
        if(!terrainBaker_)terrainBaker_=std::make_shared<TerrainBaker>();
        auto snapshot=w.Modern()?w.HorizonSnapshot(x,z,span):w.ScenerySnapshot({x,z},true);
        auto cancelled=std::make_shared<std::atomic_bool>(false);
        horizonJobs_.push_back({key,stamp(key),cancelled,terrainBaker_->Submit([snapshot=std::move(snapshot),cache=ColumnCache(w),cancelled,x,z,span]()mutable{
            if(snapshot.Modern())return bakeColumnHorizon(snapshot,*cache,x,z,span,*cancelled);
            return bakeHorizon(std::move(snapshot),x,z,span);
        })});
    }
    const double now=GetTime();
    auto replaced=[&](auto&& self,int x,int z,int span)->bool{
        const auto nearest=std::hypot(std::max({x-cx,0,cx-x-span}),std::max({z-cz,0,cz-z-span}));
        if(nearest>chunks+1)return true;
        for(int size=span;size<=chunks*4;size*=2){
            const int ax=int(std::floor(double(x)/size))*size,az=int(std::floor(double(z)/size))*size;
            const auto it=horizon_.find({ax,az,size});
            if(it!=horizon_.end()&&it->second.visible)return true;
        }
        if(span==1){
            const auto slot=((z%Grid+Grid)%Grid)*Grid+(x%Grid+Grid)%Grid;
            const auto near=distant_.find({x,z});
            return (meshOrigins_[slot]==Cell{x*Chunk,0,z*Chunk}&&land_[slot].vaoId)||
                   (near!=distant_.end()&&near->second.visible);
        }
        const int half=span/2;
        return self(self,x,z,half)&&self(self,x+half,z,half)&&
               self(self,x,z+half,half)&&self(self,x+half,z+half,half);
    };
    for(auto it=horizon_.begin();it!=horizon_.end();){
        auto& patch=it->second;
        auto [x,z,span]=it->first;
        if(patch.visible){patch.leaving=0;++it;continue;}
        if(!patch.leaving){
            if(!replaced(replaced,x,z,span)){++it;continue;}
            patch.leaving=now;
        }
        if(now-patch.leaving<.38){++it;continue;}
        freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);it=horizon_.erase(it);
    }
}
void RealmView::TraceTerrainCoverage(const VoxelWorld& w)const{
    const float eyeX=drawCamera_.position.x/Chunk,eyeZ=drawCamera_.position.z/Chunk;
    const Vector2 forward=Vector2Normalize({drawCamera_.target.x-drawCamera_.position.x,
                                            drawCamera_.target.z-drawCamera_.position.z});
    constexpr int radii[]{8,16,32};
    int ready[3]{},total[3]{};
    const int cx=int(std::floor(eyeX)),cz=int(std::floor(eyeZ)),limit=std::min(farChunks_,32);
    for(int z=cz-limit;z<=cz+limit;++z)for(int x=cx-limit;x<=cx+limit;++x){
        const float dx=x+.5f-eyeX,dz=z+.5f-eyeZ,dist=std::hypot(dx,dz);
        if(dist>limit||dx*forward.x+dz*forward.y<dist*cameraCone_)continue;
        const int slot=((z%Grid+Grid)%Grid)*Grid+(x%Grid+Grid)%Grid;
        const Cell origin{x*Chunk,0,z*Chunk};
        const bool resident=land_[slot].vaoId&&meshOrigins_[slot]==origin&&w.ChunkOrigin(slot)==origin;
        auto it=distant_.find({x,z});
        const bool loaded=resident||(it!=distant_.end()&&it->second.visible);
        for(int i=0;i<3;++i)if(dist<=radii[i]){++total[i];ready[i]+=loaded;}
    }
    TraceLog(LOG_INFO,"TERRAIN COVERAGE: %.4f yaw %.3f 8 %d/%d 16 %d/%d 32 %d/%d reveal %.2f",
             GetTime(),std::atan2(forward.x,-forward.y),ready[0],total[0],ready[1],total[1],ready[2],total[2],double(horizonRange_));
}
void RealmView::UpdateDistance(const VoxelWorld& w,int chunks,int horizon){
    using Key=VoxelWorld::ChunkPos;
    int cx=int(std::floor(w.player.x/Chunk)),cz=int(std::floor(w.player.z/Chunk));
    const int ground=w.MainlandHeight(int(std::floor(w.player.x)),int(std::floor(w.player.z)));
    // Hysteresis avoids churning cave detail when crossing a hillside or a cave mouth.
    const bool outdoors=w.recipe.terrain!=TerrainPreset::FloatingIslands&&w.player.y>=ground-(farOutdoors_?4:1);
    auto wanted=[&](Key key){
        const int dx=key.first-cx,dz=key.second-cz;
        if(float(dx*dx+dz*dz)>(chunks+.6f)*(chunks+.6f))return false;
        const int slot=((key.second%Grid+Grid)%Grid)*Grid+(key.first%Grid+Grid)%Grid;
        const Cell origin{key.first*Chunk,0,key.second*Chunk};
        return !land_[slot].vaoId||meshOrigins_[slot]!=origin||w.ChunkOrigin(slot)!=origin;
    };
    auto detailAt=[&](int dx,int dz){
        const int squared=dx*dx+dz*dz;
        if(!outdoors)return TerrainDetail::Full;
        if(squared<25){
            const int x=cx+dx,z=cz+dz;
            const int slot=((z%Grid+Grid)%Grid)*Grid+(x%Grid+Grid)%Grid;
            // The simulation worker is already compiling the complete interior.
            // Publish the outdoor surface first while that mesh is in flight.
            return w.ChunkOrigin(slot)==Cell{x*Chunk,0,z*Chunk}?TerrainDetail::Surface:TerrainDetail::Full;
        }
        if(squared>=(horizon+8)*(horizon+8))return TerrainDetail::DistantCanopy;
        return squared>=horizon*horizon?TerrainDetail::Horizon:TerrainDetail::Surface;
    };
    const bool regionChanged=farOutdoors_!=outdoors||farChunks_!=chunks||horizonChunks_!=horizon||farCenterX_!=cx||farCenterZ_!=cz||farLightRevision_!=w.LightRevision();
    if(regionChanged){
        if(farChunks_!=chunks){
            if(farChunks_>0)TraceLog(LOG_INFO,"TERRAIN RANGE: %d chunks, full %u, max commit %.2f ms",farChunks_,fullUploads_,slowestUpload_);
            fullUploads_=0;slowestUpload_=0;
        }
        farOutdoors_=outdoors;farCenterX_=cx;farCenterZ_=cz;farChunks_=chunks;horizonChunks_=horizon;
        farLightRevision_=w.LightRevision();
        sceneryQueue_.clear();
        for(int dz=-chunks;dz<=chunks;++dz)for(int dx=-chunks;dx<=chunks;++dx){
            Key pos{cx+dx,cz+dz};
            if(!wanted(pos))continue;
            auto it=distant_.find(pos);
            const auto version=w.LightVersion(pos);
            const auto detail=detailAt(dx,dz);
            if(it!=distant_.end()&&it->second.lightVersion==version&&it->second.detail<=detail)continue;
            bool scheduled=std::any_of(sceneryJobs_.begin(),sceneryJobs_.end(),[&](const auto& j){return j.pos==pos&&j.lightVersion==version&&j.detail<=detail;});
            if(!scheduled){
                sceneryQueue_.push_back({pos,0,detail});
            }
        }
    }
    const Vector3 view=Vector3Normalize(Vector3Subtract(drawCamera_.target,drawCamera_.position));
    const bool turned=Vector3DotProduct(view,queueDirection_)<.985f;
    if(regionChanged||turned){
        queueDirection_=view;
        const float eyeX=drawCamera_.position.x/Chunk,eyeZ=drawCamera_.position.z/Chunk;
        const float horizontal=std::hypot(view.x,view.z);
        for(auto& request:sceneryQueue_){
            const float dx=request.pos.first+.5f-eyeX,dz=request.pos.second+.5f-eyeZ;
            const float distance=std::hypot(dx,dz);
            const bool inView=horizontal<.2f||dx*view.x+dz*view.z >= (distance*cameraCone_-.72f)*horizontal;
            // Fill the nearby ring in all directions, then prioritize the visible sector.
            request.priority=distance;
            if(!inView)request.priority+=2.f*std::max(distance-5.f,0.f);
        }
        std::sort(sceneryQueue_.begin(),sceneryQueue_.end(),[](const auto& a,const auto& b){return a.priority>b.priority;});
    }
    if(regionChanged||farResidentRevision_!=residentRevision_){
        farResidentRevision_=residentRevision_;
        retiringScenery_.clear();
        for(auto& [pos,patch]:distant_){
            patch.visible=wanted(pos);
            if(!patch.visible)retiringScenery_.push_back(pos);
        }
    }
    const double start=GetTime();
    for(auto it=fadingScenery_.begin();it!=fadingScenery_.end();){
        if(start-it->leaving<.38){++it;continue;}
        releasePatch(*it);it=fadingScenery_.erase(it);
    }
    if(terrainFence_&&gfx::Ready(terrainFence_)){
        gfx::Release(terrainFence_);terrainFence_=nullptr;
    }
    while(!terrainFence_&&!retiringScenery_.empty()&&GetTime()-start<.001){
        auto key=retiringScenery_.back();retiringScenery_.pop_back();auto it=distant_.find(key);
        freeGpuMesh(it->second.mesh);freeGpuMesh(it->second.water);freeGpuMesh(it->second.glass);it->second.oreGlow.Clear();distant_.erase(it);
    }
    for(auto it=sceneryJobs_.begin();!terrainFence_&&it!=sceneryJobs_.end();){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        auto data=it->result.get();
        const int dx=it->pos.first-cx,dz=it->pos.second-cz;
        if(wanted(it->pos)&&it->lightVersion==w.LightVersion(it->pos)&&
           it->detail<=detailAt(dx,dz)){
            double at=GetTime();auto& patch=distant_[it->pos];
            if(w.Modern()&&patch.detail==TerrainDetail::DistantCanopy&&it->detail<patch.detail&&(patch.mesh.vaoId||patch.water.vaoId)){
                auto& prior=fadingScenery_.emplace_back();
                std::swap(prior.mesh,patch.mesh);std::swap(prior.water,patch.water);
                prior.bounds=patch.bounds;prior.waterBounds=patch.waterBounds;prior.leaving=at;patch.entered=at;
            }
            freeGpuMesh(patch.mesh);freeGpuMesh(patch.water);freeGpuMesh(patch.glass);
            patch.oreGlow.Upload(data->oreGlow);patch.glass=sceneryMesh(data->glass);
            patch.mesh=data->packedLand.empty()?sceneryMesh(data->solid):sceneryMesh(data->packedLand,data->solid.indices);
            patch.water=data->packedWater.empty()?sceneryMesh(data->water):sceneryMesh(data->packedWater,data->water.indices);patch.survey=std::move(data->survey);
            patch.surfaceAreas=std::move(data->surfaceAreas);
            patch.plants=std::move(data->plants);patch.trees=std::move(data->trees);
            patch.canopy=std::move(data->canopy);
            patch.ranges=std::move(data->ranges);
            patch.lightVersion=it->lightVersion;patch.detail=it->detail;patch.visible=true;
            int ox=it->pos.first*Chunk,oz=it->pos.second*Chunk;
            float lo=data->low,hi=data->high;
            patch.bounds={{ox-1.f,lo-1,oz-1.f},{float(ox+Chunk+1),std::max(hi+2,w.SeaSurface()),float(oz+Chunk+1)}};
            patch.waterBounds=data->waterBounds;
            w.ChartChunk(it->pos);
            if(patch.survey&&data->paintingDay==w.calendarDay)RememberSurvey(w,it->pos,data->painting);
            uploadedTerrain_=true;++fullUploads_;slowestUpload_=std::max(slowestUpload_,(GetTime()-at)*1000.);
        }
        it=sceneryJobs_.erase(it);if(GetTime()-start>.0016)break;
    }
    if(uploadedTerrain_){terrainFence_=gfx::InsertFence();uploadedTerrain_=false;}
    while(sceneryJobs_.size()<6&&!sceneryQueue_.empty()&&GetTime()-start<.0018){
        auto request=sceneryQueue_.back();sceneryQueue_.pop_back();
        if(!wanted(request.pos))continue;
        if(!terrainBaker_)terrainBaker_=std::make_shared<TerrainBaker>();
        auto snapshot=w.CaptureScenery(request.pos);
        auto work=terrainBaker_->Submit([this,snapshot=std::move(snapshot),detail=request.detail,pos=request.pos,
                                         seed=uint32_t(w.recipe.seed),phase=w.SeasonPhase(),day=w.calendarDay]() mutable {
            auto geometry=bakeScenery(snapshot.Materialize(),detail);
            geometry->painting=PaintSurvey(*geometry->survey,pos,seed,phase);
            geometry->paintingDay=day;
            return geometry;
        });
        sceneryJobs_.push_back({request.pos,w.LightVersion(request.pos),request.detail,std::move(work)});
    }
}

void RealmView::Landscape(TitleScene& renderer,VoxelWorld& w,float time,const GraphicsSettings& settings,bool highlight,Vector4 handMotion,int passage,float age,bool showSelection,Block benchPreview,bool placeFirst){
    GoblinRagdoll::Contacts contacts;
    if(w.goblinCorpses.size()+w.dragonCorpses.size()>1){
        goblinRenderer_.GatherCorpseContacts(contacts);dragonRenderer_.GatherCorpseContacts(contacts);
    }
    goblinRenderer_.UpdateCorpses(w,&contacts);
    dragonRenderer_.UpdateCorpses(w,&contacts);
    dragonRenderer_.Collect(w.dragons,w.player.x,w.player.z);
    if(settings.rayShadows&&renderer.Hardware().NeedsGeometry(rayRevision_)){
        std::vector<float> surface;
        for(const auto& triangles:raySurfaces_)
            surface.insert(surface.end(),triangles.begin(),triangles.end());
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
        const float pull=ease(age/1.15f);
        const float rise=ease((age-.55f)/(genesis::SoulRise-.55f));
        const Vector3 focus=Vector3Add(feet,{0,1.05f+.38f*rise,0});
        const float angles[4]={.68f,-.68f,2.25f,-2.25f};
        Vector3 safe=focus;float best=-1.f;
        for(float offset:angles){
            const Vector3 desired=Vector3Add(feet,{-std::sin(p.yaw+offset)*4.8f,2.05f,std::cos(p.yaw+offset)*4.8f});
            const auto candidate=sweepCamera(w,focus,desired,.22f);
            const float dist=Vector3DistanceSqr(focus,candidate);
            if(dist>best){best=dist;safe=candidate;}
        }
        const Vector3 startForward=Vector3Normalize(Vector3Subtract(deathCamera_.target,deathCamera_.position));
        const float endDist=std::max(.5f,Vector3Distance(safe,focus));
        const Vector3 endForward=Vector3Scale(Vector3Subtract(focus,safe),1.f/endDist);
        const Vector3 lookDir=Vector3Normalize(Vector3Lerp(startForward,endForward,pull));
        camera.position=Vector3Lerp(deathCamera_.position,safe,pull);
        camera.target=Vector3Add(camera.position,Vector3Scale(lookDir,endDist));
        camera.up=Vector3Normalize(Vector3Lerp(deathCamera_.up,{0,1,0},pull));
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
    const auto viewRect=settings.Viewport();
    const float tanHalfFov=std::tan(camera.fovy*DEG2RAD*.5f)*viewRect.width/std::max(viewRect.height,1.f);
    const float cone=1.f/std::sqrt(1.f+tanHalfFov*tanHalfFov);
    if(std::abs(cameraCone_-cone)>.015f){cameraCone_=cone;queueDirection_={};}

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
    const int horizon=2+(std::max({128,settings.leafRadius,settings.branchRadius})+Chunk-1)/Chunk;
    if(horizonRange_>0&&horizonRange_!=settings.viewDistance)RestartViewDistance(settings.viewDistance);
    UpdateDistance(w,std::min(DetailedTerrainRange,settings.viewDistance),horizon);
    UpdateHorizon(w,settings.viewDistance);
    const float range=float(settings.viewDistance*Chunk),range2=range*range;
    auto nearby=[&](int slot){
        auto o=w.ChunkOrigin(slot);
        const float dx=std::max(0.f,std::abs(p.x-o.x-8.f)-8.f),dz=std::max(0.f,std::abs(p.z-o.z-8.f)-8.f);
        return dx*dx+dz*dz<=range2;
    };
    std::array<int,Grid*Grid> activeSlots{};
    int activeSlotCount=0;
    for(int i=0;i<Grid*Grid;++i)if(nearby(i)){
        activeSlots[activeSlotCount++]=i;
        if(meshOrigins_[i]==w.ChunkOrigin(i)&&land_[i].vaoId&&!w.dirty.contains(i))w.Chart(i);
    }
    const std::span<const int> nearbySlots(activeSlots.data(),activeSlotCount);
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
    const Block handItems[]={p.belt[p.selected].type,(CarryBlock(p.belt[p.selected].type)||(p.belt[p.selected].amount&&CarryBlock(p.Offhand().type)))?Block::Air:p.Offhand().type};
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
            auto pose=animatedHand(renderer,item,side==1);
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
        Frustum clip(MatrixMultiply(GetCameraMatrix(camera),MatrixPerspective(camera.fovy*DEG2RAD,aspect,.01,std::max(1000.,range*1.05+128.))));
        const Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        const Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
        const Vector3 up=Vector3CrossProduct(right,forward);
        const float halfHeight=std::tan(camera.fovy*.5f*DEG2RAD),halfWidth=halfHeight*aspect;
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
                // On the reflecting plane the mirrored camera has inverted vertical
                // coordinates. Cull the mirror pass to pixels that can sample it.
                for(float x:{bounds.min.x,bounds.max.x})for(float z:{bounds.min.z,bounds.max.z}){
                    const Vector3 offset=Vector3Subtract({x,height,z},camera.position);
                    const float depth=Vector3DotProduct(forward,offset);
                    if(depth<=.01f){mirror.CoverFrame();continue;}
                    const float u=.5f+.5f*Vector3DotProduct(right,offset)/(halfWidth*depth);
                    const float v=.5f-.5f*Vector3DotProduct(up,offset)/(halfHeight*depth);
                    mirror.left=std::min(mirror.left,u);mirror.right=std::max(mirror.right,u);
                    mirror.bottom=std::min(mirror.bottom,v);mirror.top=std::max(mirror.top,v);
                }
            }
        };
        for(int i:nearbySlots)
            if(water_[i].vaoId&&waterOrigins_[i]==w.ChunkOrigin(i))weigh(surfaceAreas_[i],waterBounds_[i]);
        for(const auto& [pos,patch]:distant_){
            if(patch.visible&&patch.water.vaoId)
                weigh(patch.surfaceAreas,patch.waterBounds);
        }
        for(const auto& [key,patch]:horizon_)if(patch.water.vaoId&&visible(patch.waterBounds,clip)){visibleWater=true;break;}
        if(settings.puddleRadius&&settings.puddleReflection)weather_.AddReflectionWeights(camera,aspect,reflectionWeights);
    }
    const double lodTime=GetTime();
    auto horizonFade=[&](const DistantPatch& patch){
        if(patch.leaving)return -float(std::clamp((lodTime-patch.leaving)/.38,0.,1.));
        return float(std::clamp(1.-(lodTime-patch.entered)/.38,0.,1.));
    };
    TitleScene::WaterGeometry drawWater;
    if(visibleWater||(settings.puddleRadius&&weather_.HasPuddles())||!reflectionWeights.empty()||weather_.NeedsDepthCopy())drawWater=[&](Shader shader){
        rlDisableBackfaceCulling();
        const Matrix vp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
        Frustum clip(vp);
        SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MVP],vp);
        integer(shader,"texture0",0);
        rlActiveTextureSlot(0);rlEnableTexture(atlas_.id);rlEnableShader(shader.id);
        bool submitted=false;
        float currentFade=0;
        scalar(shader,"lodDissolve",0.f);
        auto draw=[&](const Mesh& mesh,float fade=0.f){
            if(fade!=currentFade){scalar(shader,"lodDissolve",fade);currentFade=fade;submitted=false;}
            rlEnableShader(shader.id);
            const int first=0,count=mesh.triangleCount*3;
            rlEnableVertexArray(mesh.vaoId);
            gfx::Ranges({&first,1},{&count,1},mesh.indices!=nullptr,submitted);
            submitted=true;
        };
        for(auto& [pos,patch]:distant_){
            if(patch.visible&&patch.water.vaoId&&visible(patch.waterBounds,clip))draw(patch.water,horizonFade(patch));
        }
        for(const auto& patch:fadingScenery_)if(patch.water.vaoId&&visible(patch.waterBounds,clip))draw(patch.water,horizonFade(patch));
        for(const auto& [key,patch]:horizon_)if(patch.water.vaoId&&visible(patch.waterBounds,clip))draw(patch.water,horizonFade(patch));
        for(int i:nearbySlots)if(waterOrigins_[i]==w.ChunkOrigin(i)&&water_[i].vaoId&&visible(waterBounds_[i],clip))draw(water_[i]);
        if(currentFade!=0.f)scalar(shader,"lodDissolve",0.f);
        rlDisableVertexArray();rlDisableTexture();rlDisableShader();
        rlEnableBackfaceCulling();
    };
    const float leafRange=settings.leafDensity?float(settings.leafRadius):0.f;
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
    const float formed=ease((age-.25f)/.95f);
    const Vector3 spirit=Vector3Add(feet,{.03f*std::sin(time*1.3f)*formed,.34f+1.66f*ease((age-.55f)/(genesis::SoulRise-.55f))+.05f*std::sin(time*2.1f)*formed,0});
    const float portal=passage==2?std::clamp((age-.93f)/.48f,0.f,1.f):0.f;
    if(passage<0){
        auto other=bloomOnly;
        bloomOnly=[&,other]{
            if(other)other();
            const auto toward=Vector3Normalize(Vector3Subtract(camera.position,spirit));
            const auto side=Vector3Normalize(Vector3CrossProduct(camera.up,toward));
            const auto up=Vector3CrossProduct(toward,side);
            const float pulse=1+.12f*std::sin(time*5.f);
            for(int k=0;k<8;++k){
                auto tip=[&](int j){
                    float angle=j*PI*.25f+time*.13f;
                    float radius=(j%2?.023f:(j%4?.105f:.145f))*formed*pulse;
                    return Vector3Add(spirit,Vector3Add(Vector3Scale(side,std::cos(angle)*radius),Vector3Scale(up,std::sin(angle)*radius)));
                };
                DrawTriangle3D(spirit,tip(k),tip(k+1),{221,249,255,255});
            }
            DrawBillboard(camera,starlight_,spirit,.42f*formed*pulse,Color{201,250,255,255});
            DrawBillboard(camera,starlight_,spirit,1.25f*formed,Color{24,107,149,105});
            DrawBillboard(camera,starlight_,spirit,2.4f*formed,Color{12,60,120,70});
            for(int ring=0;ring<4;++ring)for(int k=0;k<24;k+=2){
                float a=time*(1.7f+ring*.32f)+ring*1.57f-k*.05f;
                auto v=Vector3RotateByAxisAngle({.36f*std::cos(a),0,.36f*std::sin(a)},{std::cos(ring*.9f),0,std::sin(ring*.9f)},.38f+ring*.7f);
                DrawBillboard(camera,starlight_,Vector3Add(spirit,Vector3Scale(v,formed)),formed*(.09f-.003f*k),Fade({90,200,255,255},.6f*(1.f-k/24.f)));
            }
        };
    }
    const float vortex=passage==2?ease((age-.1f)/.6f)*(1-ease((age-.9f)/.22f)):0.f;
    if(passage==2&&portal<1&&(portal>0||vortex>0)){
        const Vector3 center=Vector3Add(feet,{0,.45f,0});
        auto view=settings.Viewport();
        auto uv=GetWorldToScreenEx(center,camera,int(view.width),int(view.height));
        renderer.SetSpawnWave({uv.x/view.width,1-uv.y/view.height,portal,1+vortex});
    }
    renderer.RenderView(time,settings,camera,Vector3Add(camera.position,Vector3Scale(direction,5.f)),
        Vector3Add(camera.position,Vector3Scale(direction,33.f)),shrineFire?light:Vector3{0,-5000,0},burning?Vector3Add(camp,{0,.5f,0}):Vector3{0,-5000,0},
        [&](Shader shader,TitleScene::Pass pass){
            const bool pointDepth=pass==TitleScene::Pass::PointShadow;
            const bool landscapeDepth=pass==TitleScene::Pass::LandscapeShadow;
            const bool midDepth=pass==TitleScene::Pass::MidShadow;
            const bool depth=pass==TitleScene::Pass::Shadow||midDepth||landscapeDepth||pointDepth;
            const float cardRange=midDepth||landscapeDepth?0.f:pass==TitleScene::Pass::Reflection?std::min(32.f,leafRange):leafRange;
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
            bool reuseTerrainMaterial=false;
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
                gfx::Ranges(starts,counts,mesh.indices!=nullptr,reuseTerrainMaterial);
                reuseTerrainMaterial=true;
            };
            std::vector<const DistantPatch*> visibleScenery;
            struct SurfaceDraw {const Mesh* mesh;const BoundingBox* bounds;const std::vector<TerrainRange>* ranges;const MineralGlowTexture* glow;float distance,fade;};
            std::vector<SurfaceDraw> surfaces;
            const auto forward=clip.planes.back();
            auto queueSurface=[&](const Mesh& mesh,const BoundingBox& bounds,const std::vector<TerrainRange>& ranges,const MineralGlowTexture& glow,float fade=0.f){
                auto c=Vector3Scale(Vector3Add(bounds.min,bounds.max),.5f);
                surfaces.push_back({&mesh,&bounds,&ranges,&glow,c.x*forward.x+c.y*forward.y+c.z*forward.z,fade});
            };
            for(auto& [pos,patch]:distant_){
                if(!patch.visible||!visible(patch.bounds,clip,leafExtent_+2.f))continue;
                if(patch.mesh.vaoId)queueSurface(patch.mesh,patch.bounds,patch.ranges,patch.oreGlow,horizonFade(patch));
                visibleScenery.push_back(&patch);

            }
            for(int i:nearbySlots)if(meshOrigins_[i]==w.ChunkOrigin(i)&&land_[i].vaoId&&visible(landBounds_[i],clip)){
                queueSurface(land_[i],landBounds_[i],landRanges_[i],oreGlow_[i]);
            }
            for(const auto& patch:fadingScenery_)
                if(patch.mesh.vaoId&&visible(patch.bounds,clip))queueSurface(patch.mesh,patch.bounds,patch.ranges,patch.oreGlow,horizonFade(patch));
            for(const auto& [key,patch]:horizon_)
                if(patch.mesh.vaoId&&visible(patch.bounds,clip))queueSurface(patch.mesh,patch.bounds,patch.ranges,patch.oreGlow,horizonFade(patch));
            std::sort(surfaces.begin(),surfaces.end(),[](auto a,auto b){return a.distance<b.distance;});
            const Vector4 passCanopy{camera.position.x,camera.position.y,camera.position.z,cardRange};
            SetShaderValue(shader,GetShaderLocation(shader,"canopyLod"),&passCanopy,SHADER_UNIFORM_VEC4);
            float currentFade=0;
            scalar(shader,"lodDissolve",0.f);
            for(const auto& surface:surfaces){
                if(currentFade!=surface.fade){scalar(shader,"lodDissolve",surface.fade);currentFade=surface.fade;reuseTerrainMaterial=false;}
                if(!depth&&surface.glow->texture.id!=boundGlow)reuseTerrainMaterial=false;
                bindOre(*surface.glow);drawSurface(*surface.mesh,*surface.bounds,*surface.ranges);
            }
            rlDisableVertexArray();rlActiveTextureSlot(0);rlDisableTexture();rlDisableShader();
            if(currentFade!=0.f)scalar(shader,"lodDissolve",0.f);
            if(landscapeDepth){rlEnableBackfaceCulling();return;}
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
            auto& visiblePlants=visiblePlantsScratch_;
            for(auto& list:visiblePlants)list.clear();
            std::map<std::pair<int,size_t>,std::vector<Matrix>> pressedGrass;
            leafInstances_.resize(leafCards_.size());
            for(auto& card:leafInstances_)for(auto& poses:card)poses.clear();
            auto scaledPose=[](Matrix pose,float scale,Vector3 pivot){
                if(scale>=.9995f)return pose;
                Vector3 offset=Vector3Transform(pivot,pose);
                pose.m0*=scale;pose.m1*=scale;pose.m2*=scale;
                pose.m4*=scale;pose.m5*=scale;pose.m6*=scale;
                pose.m8*=scale;pose.m9*=scale;pose.m10*=scale;
                Vector3 shift=Vector3Subtract(offset,Vector3Transform(pivot,pose));
                pose.m12+=shift.x;pose.m13+=shift.y;pose.m14+=shift.z;
                return pose;
            };
            const float invCardRange=1.f/std::max(1.f,cardRange);
            const float invLeadBand=1.f/std::max(1.f,std::min(18.f,cardRange*.25f));
            const float densityScale=settings.leafDensity*.01f;
            auto addLeafCards=[&](float distance,int turn,int mask,int species,const Matrix& pose,uint32_t seed,const BentPlant* contact=nullptr){
                float proximity=std::clamp(2.f*(1.f-distance*invCardRange),0.f,1.f);
                float fraction=proximity*densityScale;
                auto primary=sparseLeafCards_[turn][mask];
                const float leadLinear=std::clamp((cardRange-distance)*invLeadBand,0.f,1.f);
                const float leadGrowth=leadLinear*leadLinear*(3.f-2.f*leadLinear);
                for(size_t j=0;j<leafCards_.size();++j){
                    if(fraction<1.f&&mask!=63&&!(leafCards_[j].sides[turn]&mask))continue;
                    bool leading=int(j)==primary[0]||(int(j)==primary[1]&&settings.leafDensity>=50);
                    float growth=leadGrowth;
                    if(!leading){
                        float threshold=float(Hash(int(j),turn,seed)&65535)*(1.f/65536.f)*.87f;
                        float g=std::clamp((fraction-threshold)*(1.f/.13f),0.f,1.f);
                        if(g<=0.f)continue;
                        growth=g*g*(3.f-2.f*g);
                    }else if(growth<=0.f)continue;
                    auto& instance=leafInstances_[j][species].emplace_back(growth>=.9995f?pose:scaledPose(pose,growth,{0,.5f,0}));
                    if(contact)ApplyFoliageBend(instance,contact->cards[j]);
                }
            };
            const float cardRange2=cardRange*cardRange;
            const bool hasBends=!foliageBends_.empty();
            auto addCanopy=[&](const std::vector<CanopyCell>& cells,const BoundingBox& bounds,bool allInside){
                if(cardRange<=0||cells.empty())return;
                const Vector3 closest=Vector3Clamp(camera.position,bounds.min,bounds.max);
                if(Vector3DistanceSqr(closest,camera.position)>=cardRange2)return;
                for(const auto& leaf:cells){
                    auto cell=leaf.pos;Vector3 center{cell.x+.5f,cell.y+.5f,cell.z+.5f};
                    float d2=Vector3DistanceSqr(center,camera.position);if(d2>=cardRange2)continue;
                    if((!allInside&&!clip.intersects(center,leafExtent_*1.733f))||!nearSource(center,leafExtent_*1.733f))continue;
                    float distance=std::sqrt(d2);
                    auto pose=canopyRotation(leaf.turn);
                    pose.m12+=center.x;pose.m13+=float(cell.y);pose.m14+=center.z;
                    pose.m3=leaf.tint.r*(1.f/255.f);pose.m7=leaf.tint.g*(1.f/255.f);pose.m11=leaf.tint.b*(1.f/255.f);
                    auto species=canopySpeciesIndex(leaf.type);
                    const BentPlant* contact=nullptr;
                    if(hasBends){
                        auto bend=foliageBends_.find(VoxelWorld::Key(cell.x,cell.y,cell.z));
                        if(bend!=foliageBends_.end()&&bend->second.type==leaf.type)contact=&bend->second;
                    }
                    addLeafCards(distance,leaf.turn,leaf.exposed,species,pose,Hash(cell.x,cell.z,unsigned(cell.y+512)),contact);
                }
            };
            auto addInstances=[&](auto& out,const auto& poses,Block type,bool allInside=false){
                if(poses.empty())return;
                if(allInside&&!pointDepth&&(!IsPlant(type)||!hasBends)){
                    out.insert(out.end(),poses.begin(),poses.end());
                    return;
                }
                const auto& b=itemBounds_[int(type)];
                Vector3 extent{std::max(std::abs(b.min.x),std::abs(b.max.x)),std::max(std::abs(b.min.y),std::abs(b.max.y)),std::max(std::abs(b.min.z),std::abs(b.max.z))};
                float radius=Vector3Length(extent)+.9f;
                for(const auto& pose:poses){
                    Vector3 at{pose.m12,pose.m13,pose.m14};
                    if((!allInside&&!clip.intersects(at,radius))||!nearSource(at,radius))continue;
                    if(IsPlant(type)&&hasBends){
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
            auto& visibleTrees=visibleTreesScratch_;
            for(auto& [type,list]:visibleTrees)list.clear();
            for(int i:nearbySlots){
                auto bounds=landBounds_[i];bounds.max.y+=2.f;
                if(meshOrigins_[i]!=w.ChunkOrigin(i)||!land_[i].vaoId||!visible(bounds,clip,leafExtent_+1.f))continue;
                const bool allInside=clip.contains(bounds);
                addCanopy(canopies_[i],bounds,allInside);
                for(const auto& [type,parts]:branches_[i])addInstances(visibleTrees[type],parts,type,allInside);
                for(int kind=0;kind<PlantCount;++kind){
                    addInstances(visiblePlants[kind],vegetation_[i][kind],PlantBlock(kind),allInside);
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
                    bool detailed=canopy&&mask&&distance<cardRange;
                    if(detailed)local=MatrixMultiply(MatrixMultiply(canopyRotation(cell),MatrixTranslate(0,-.5f,0)),MatrixScale(size,size,size));
                    Matrix pose=MatrixMultiply(MatrixMultiply(local,rotation),MatrixTranslate(center.x,center.y,center.z));
                    if(!canopy){visibleTrees[type].push_back(pose);continue;}
                    if(type==ForestPiece(TreeSpecies::Cherry,1))pose.m3=pose.m7=pose.m11=1;
                    else instanceTint(pose,BlendedVegetation(cell.x+.5f,cell.z+.5f,true,[&](int x,int z){return w.At(x,z).habitat;}));
                    const auto species=canopySpeciesIndex(type);
                    if(detailed){
                        addLeafCards(distance,variation&15,mask,species,pose,Hash(int(std::floor(pose.m12)),int(std::floor(pose.m14)),unsigned(pose.m13+512)));
                    }else if(mask||distance<cardRange)fallingCubes[species].push_back(pose);
                }
            }
            for(const auto* patch:visibleScenery){
                const bool allInside=clip.contains(patch->bounds);
                addCanopy(patch->canopy,patch->bounds,allInside);
                Vector3 center=Vector3Scale(Vector3Add(patch->bounds.min,patch->bounds.max),.5f);
                const float gx=center.x-camera.position.x,gz=center.z-camera.position.z;
                if(gx*gx+gz*gz<128.f*128.f)for(int kind=0;kind<PlantCount;++kind){
                    addInstances(visiblePlants[kind],patch->plants[kind],PlantBlock(kind),allInside);
                }
                for(const auto& [type,items]:patch->trees)addInstances(visibleTrees[type],items,type,allInside);
            }
            integer(shader,"instancedPlants",1);
            Vector3 traveler{p.x,p.y,p.z};
            SetShaderValue(shader,GetShaderLocation(shader,"traveler"),&traveler,SHADER_UNIFORM_VEC3);
            SetShaderValue(shader,GetShaderLocation(shader,"flowOrigin"),&flowOrigin_,SHADER_UNIFORM_VEC2);
            integer(shader,"flowMap",11);rlActiveTextureSlot(11);rlEnableTexture(flowMap_.id);
            integer(shader,"texture0",0);rlActiveTextureSlot(0);rlEnableTexture(atlas_.id);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MVP],vp);
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_PROJECTION],rlGetMatrixProjection());
            SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_NORMAL],identity);
            SetShaderValue(shader,shader.locs[SHADER_LOC_COLOR_DIFFUSE],&white,SHADER_UNIFORM_VEC4);
            rlEnableShader(shader.id);
            bool reuseInstancedMaterial=false;
            auto drawFoliage=[&](const Mesh& mesh,const Matrix* data,int count){
                if(count<=0||!mesh.vaoId)return;
                instanceColumnsScratch_.resize(size_t(count)*16);
                for(int i=0;i<count;++i){
                    const Matrix& m=data[i];
                    float* d=instanceColumnsScratch_.data()+size_t(i)*16;
                    d[0]=m.m0;d[1]=m.m4;d[2]=m.m8;d[3]=m.m12;
                    d[4]=m.m1;d[5]=m.m5;d[6]=m.m9;d[7]=m.m13;
                    d[8]=m.m2;d[9]=m.m6;d[10]=m.m10;d[11]=m.m14;
                    d[12]=m.m3;d[13]=m.m7;d[14]=m.m11;d[15]=m.m15;
                }
                const bool indexed=mesh.indices!=nullptr;
                const int elemCount=indexed?mesh.triangleCount*3:mesh.vertexCount;
                gfx::DrawInstancedFoliage(mesh.vaoId,elemCount,indexed,instanceColumnsScratch_.data(),count,reuseInstancedMaterial);
                reuseInstancedMaterial=true;
            };
            for(int kind=0;kind<PlantCount;++kind)if(!visiblePlants[kind].empty()){
                auto& variants=grassVariants_[kind];
                size_t level=(variants.size()*settings.grassDensity+50)/100;
                auto mesh=level<variants.size()?variants[level]:held_[int(PlantBlock(kind))];
                drawFoliage(mesh,visiblePlants[kind].data(),int(visiblePlants[kind].size()));
            }
            for(auto& [card,instances]:pressedGrass)
                drawFoliage(contactPlanes_[card.first][card.second],instances.data(),int(instances.size()));
            for(size_t j=0;j<leafInstances_.size();++j)for(size_t species=0;species<canopySpecies.size();++species){
                auto& poses=leafInstances_[j][species];
                if(!poses.empty())drawFoliage(leafCards_[j].species[species],poses.data(),int(poses.size()));
            }
            auto& coarseBranches=coarseBranchesScratch_;
            for(auto& [tile,list]:coarseBranches)list.clear();
            for(auto& [type,items]:visibleTrees){
                if(items.empty())continue;
                if(TreePart(type)){
                    auto& cubes=coarseBranches[barkTile(type)];
                    size_t count=0;
                    float band=std::clamp(settings.branchRadius*.25f,1.f,18.f);
                    float invBand=1.f/band;
                    for(const Matrix& pose:items){
                        constexpr Vector3 pivot{.5f,.5f,.5f};
                        float distance=Vector3Distance(Vector3Transform(pivot,pose),camera.position);
                        float t=std::clamp((settings.branchRadius-distance)*invBand,0.f,1.f);
                        if(t<=0.f){cubes.push_back(pose);continue;}
                        if(t>=1.f){items[count++]=pose;continue;}
                        t=t*t*(3.f-2.f*t);
                        cubes.push_back(scaledPose(pose,1.f-t,pivot));
                        items[count++]=scaledPose(pose,t,pivot);
                    }
                    items.resize(count);
                }
                if(!items.empty())drawFoliage(held_[int(type)],items.data(),int(items.size()));
            }
            for(auto& [tile,items]:coarseBranches)if(!items.empty())
                drawFoliage(branchCubes_.at(tile),items.data(),int(items.size()));
            for(size_t i=0;i<fallingCubes.size();++i)if(!fallingCubes[i].empty())
                drawFoliage(leafCubes_[i],fallingCubes[i].data(),int(fallingCubes[i].size()));
            rlDisableVertexArray();rlActiveTextureSlot(0);rlDisableTexture();rlDisableShader();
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
                if(passage==2){
                    float growth=ease((age-1.25f)/.85f);
                    if(growth>.001f){
                        auto placement=MatrixMultiply(MatrixScale(growth,growth,growth),MatrixTranslate(feet.x,feet.y,feet.z));
                        renderer.DrawTraveler(shader,{},bodyYaw_,false,&placement);
                    }
                }else if(!viewTorch)renderer.DrawTraveler(shader,ride_?Vector3{}:feet,ride_?0:bodyYaw_,clipBody,ride_?&riderFrame_:nullptr);
                if(!depth)integer(shader,"travelerSkin",0);
                if(ride_)DrawReins(renderer,shader);
                for(int side=0;side<2;++side){
                    if(passage!=0||(casterLight>=0&&casterLight==lit[side].lightSlot))continue;
                    Block item=handItems[side];
                    if(side==0&&item==Block::Air&&releaseTime_>0&&placedSlot_==w.player.selected)item=placedItem_;
                    Matrix grip{};
                    if(item==Block::Air||!renderer.TravelerGrip(ride_?Vector3{}:feet,ride_?0:bodyYaw_,grip,side==1))continue;
                    integer(shader,"tileAtlas",1);
                    Matrix shape=CarryBlock(item)?carriedBlock(renderer,ride_?Vector3{}:feet,ride_?0:bodyYaw_):item==IronShortSword?renderer.SwordTransform(ride_?Vector3{}:feet,ride_?0:bodyYaw_,side==1):side==0&&p.ForgeInReach()?forgeHammerPose(p,bodyYaw_):HeldItemPose(item,grip,ride_?PI:PI-bodyYaw_);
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
            for(int i:nearbySlots)
                if(glass_[i].vaoId&&meshOrigins_[i]==w.ChunkOrigin(i)&&visible(landBounds_[i],clip))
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
            if(passage<0){
                rlDisableDepthMask();BeginBlendMode(BLEND_ADDITIVE);
                for(int i=0;i<140;++i){
                    float t=std::clamp((age-.006f*i)/1.15f,0.f,1.f);
                    if(t<=0||t>=1)continue;
                    float a=i*2.39996f+4.2f*t,spread=std::sin(PI*t)*(.45f+.09f*(i%9));
                    auto origin=Vector3Add(feet,{.22f*std::cos(i*1.7f),.1f+.016f*(i%110),.22f*std::sin(i*2.3f)});
                    auto spark=Vector3Lerp(origin,spirit,ease(t));
                    spark=Vector3Add(spark,{spread*std::cos(a),.25f*std::sin(a*1.7f)*spread,spread*std::sin(a)});
                    float twinkle=.55f+.45f*std::sin(time*23.f+i*1.3f);
                    Color tint=i%5==0?Color{255,236,170,235}:Color{140,232,255,235};
                    DrawBillboard(camera,starlight_,spark,(.035f+.07f*std::sin(PI*t))*twinkle,tint);
                }
                for(int i=0;i<36;++i){
                    float life=std::fmod(time*.35f+i*.137f,1.f),a=i*2.39996f+time*.6f;
                    float rad=.32f+.35f*life;
                    auto mote=Vector3Add(spirit,{rad*std::cos(a),(life-.5f)*.6f,rad*std::sin(a)});
                    DrawBillboard(camera,starlight_,mote,formed*.05f*std::sin(PI*life),Fade({170,230,255,255},std::sin(PI*life)));
                }
                for(int ring=0;ring<4;++ring)for(int k=0;k<48;++k){
                    float a=time*(1.7f+ring*.32f)+ring*1.57f-k*.05f;
                    auto v=Vector3RotateByAxisAngle({.36f*std::cos(a),0,.36f*std::sin(a)},{std::cos(ring*.9f),0,std::sin(ring*.9f)},.38f+ring*.7f);
                    DrawBillboard(camera,starlight_,Vector3Add(spirit,Vector3Scale(v,formed)),formed*(.05f-.0009f*k),Fade(ring%2?Color{120,230,255,255}:Color{60,170,255,255},1.f-k/48.f));
                }
                EndBlendMode();
                if(formed>.001f){
                    DrawSphereEx(spirit,.26f*formed,16,32,{10,40,84,70});
                    DrawSphereEx(spirit,.20f*formed,16,32,{6,26,62,90});
                    BeginBlendMode(BLEND_ADDITIVE);
                    DrawSphereEx(spirit,.05f*formed,10,16,{200,245,255,255});
                    DrawBillboard(camera,starlight_,spirit,.30f*formed*(1+.15f*std::sin(time*5.f)),{220,250,255,255});
                    EndBlendMode();
                    const auto normal=Vector3Normalize(Vector3Subtract(camera.position,spirit));
                    const auto side=Vector3Normalize(Vector3CrossProduct(camera.up,normal));
                    const auto up=Vector3CrossProduct(normal,side);
                    for(int i=0;i<64;++i){
                        auto point=[&](int j){float a=j*2*PI/64;
                            return Vector3Add(spirit,Vector3Add(Vector3Scale(side,.24f*formed*std::cos(a)),Vector3Scale(up,.24f*formed*std::sin(a))));};
                        DrawLine3D(point(i),point(i+1),Fade({117,222,255,255},.36f+.22f*std::sin(i*2*PI/64+time*1.5f)));
                    }
                }
                rlDrawRenderBatchActive();rlEnableDepthMask();
            }
            if(passage>0 && age<2.58f){
                float opacity=ease(age/.45f)*(1-ease((age-1.62f)/.96f));
                BeginBlendMode(BLEND_ADDITIVE);rlDisableDepthMask();
                if(passage==2&&age<1.6f){
                    const Vector3 core=Vector3Add(feet,{0,.45f,0});
                    const float shrink=1-ease((age-.85f)/.15f);
                    for(int arm=0;arm<3;++arm)for(int k=0;k<60;++k){
                        float f=k/60.f,rad=(.15f+1.6f*f)*shrink*ease(age/.4f);
                        float a=arm*2*PI/3+age*(5.f+2.f*vortex)-f*7.5f;
                        Vector3 q{core.x+rad*std::cos(a),core.y+.06f*std::sin(a*2.f+age*3.f)*f,core.z+rad*std::sin(a)};
                        Color tint=k%6==0?Color{255,210,120,255}:Color{110,200,255,255};
                        DrawBillboard(camera,starlight_,q,(.12f-.07f*f)*shrink,Fade(tint,(1-f)*.9f));
                    }
                    for(int i=0;i<48;++i){
                        float life=std::fmod(age*1.6f+i*.173f,1.f),a=i*2.39996f+life*5.f;
                        float rad=(1.9f*(1-life)+.12f)*shrink;
                        DrawBillboard(camera,starlight_,{core.x+rad*std::cos(a),core.y+(1-life)*.5f*std::sin(i*1.1f),core.z+rad*std::sin(a)},.06f*shrink,Fade({180,230,255,255},life));
                    }
                    DrawBillboard(camera,starlight_,core,(.6f+.25f*std::sin(age*9.f))*shrink+3.2f*std::sin(PI*portal),{123,224,255,255});
                    if(portal>0)DrawBillboard(camera,starlight_,core,6.f*portal,Fade({255,226,160,255},1-portal));
                    EndBlendMode();
                    DrawSphereEx(core,.22f*shrink,16,24,{2,6,16,250});
                    BeginBlendMode(BLEND_ADDITIVE);
                }
                for(int j=0;j<3;++j)for(int i=0;i<64;++i){
                    float t=i*2*PI/64+age*(j==1?-.85f:.7f),r=(.48f+.24f*j)*(.65f+.35f*ease(age/.9f));
                    Vector3 q{feet.x+r*std::cos(t),feet.y+.06f+.07f*j,feet.z+r*std::sin(t)};
                    if(passage==2)r*=.40f+.65f*i/64.f+.14f*std::sin(age*4.f+j);
                    q.x=feet.x+r*std::cos(t);q.z=feet.z+r*std::sin(t);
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

                    integer(shader,"insideBody",0);integer(shader,"worldSurface",0);integer(shader,"tileAtlas",0);
                    integer(shader,"travelerSkin",1);DrawViewArm(renderer.PlayerModel(),shader,hand.pose.arm,side);integer(shader,"travelerSkin",0);
                    integer(shader,"tileAtlas",1);integer(shader,"worldSurface",1);
                    drawItemMesh(handItems[side],mat,hand.pose.item,pass);
                }
                if(hand.flame&&(hand.foreground||external||bodyView))
                    renderer.DrawFire(camera,hand.wick,time,flameSize(hand.pose.item));
            }
            if(highlight&&showSelection&&!AimedCreature(w,4))if(auto aim=Target(w);aim&&aim->tumbleweed<0)DrawSelection(w,camera,aim->solid);
        },w.OrbitalDay(),immersion,drawWater,reflectionWeights,lights,rayRevision_,weather_.look,[&](Texture2D depth){weather_.Draw(camera,weatherShader_,depth,renderer.FogColor(),renderer.FogRange());},&weather_,inLava,bloomOnly,drawSmoke,range,{camera.position.x-p.x,camera.position.z-p.z});
    if(closeHandView&&(!worldLitHand(handItems[0])||(handItems[1]!=Block::Air&&!worldLitHand(handItems[1]))))FirstPerson(renderer,w,settings,time,handMotion,plasmaLights);
}
void RealmView::DrawViewArm(const Model& player,Shader shader,Matrix transform,int side) const{
    // The new rig has a separate skinned mesh for each limb segment.
    for(int i=0;i<player.meshCount;++i){
        const Mesh& mesh=player.meshes[i];
        if(!mesh.vertexCount||!mesh.boneIds||!mesh.boneWeights)continue;
        int id=mesh.boneIds[std::max_element(mesh.boneWeights,mesh.boneWeights+4)-mesh.boneWeights];
        while(id>=0&&id<player.boneCount){
            if(std::string_view(player.bones[id].name)==(side?"upperarm.L":"upperarm.R")){
                Material material=player.materials[player.meshMaterial[i]];
                material.shader=shader;DrawMesh(mesh,material,transform);break;
            }
            id=player.bones[id].parent;
        }
    }
}
void RealmView::FirstPerson(const TitleScene& renderer,const VoxelWorld& w,const GraphicsSettings& settings,float time,Vector4 motion,const std::array<Vector4,2>& plasma){
    auto view=settings.Viewport();const auto& player=renderer.PlayerModel();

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
    const Block main=p.belt[p.selected].type,off=p.Offhand().type;
    const Block block=CarryBlock(main)?main:main==Block::Air&&CarryBlock(off)?off:Block::Air;
    const Block items[]={main,main!=Block::Air&&CarryBlock(off)?Block::Air:off};
    for(int side=0;side<2;++side){
        const auto type=block!=Block::Air?block:items[side];
        if(worldLitHand(type)||type==Block::Air)continue;
        auto pose=animatedHand(renderer,type,side==1);
        integer(handShader_,"tileAtlas",0);
        if(block==Block::Air)DrawViewArm(player,handShader_,pose.arm,side);
        if(type!=Block::Air&&(block==Block::Air||side==0)){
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
    Vector2 resolution{float(width_),float(height_)};
    SetShaderValue(cosmic_,GetShaderLocation(cosmic_,"resolution"),&resolution,SHADER_UNIFORM_VEC2);
    scalar(cosmic_,"time",age);scalar(cosmic_,"soul",std::clamp(age/genesis::SoulJourney,0.f,1.f));
    BeginShaderMode(cosmic_);
    DrawTexturePro(descentArt_,{0,0,float(descentArt_.width),float(descentArt_.height)},{0,0,resolution.x,resolution.y},{},0,WHITE);
    EndShaderMode();EndTextureMode();
}
void RealmView::DrawAfterlife(Rectangle view,float age){
    DrawTexturePro(frame_.texture,{0,0,float(width_),-float(height_)},view,{},0,WHITE);
    float black=std::max(1-ease(age/.28f),ease((age-genesis::SoulJourney+.65f)/.65f));
    if(black>0)DrawRectangleRec(view,Fade(BLACK,black));
}
void RealmView::Cosmos(float time,uint32_t seed,bool returning){
    system_.Draw(time,seed,returning,width_,height_,starlight_);
}
}
