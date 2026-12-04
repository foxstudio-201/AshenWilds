#include "render/RealmView.h"
#include "world/Weather.h"
#include "world/LunarOrbits.h"
#include "world/Ecology.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace wilds {
namespace {
using Key=VoxelWorld::ChunkPos;
constexpr int PageChunks=8,PagePixels=PageChunks*Chunk;
int grid(float v,int side){return int(std::floor(double(v)/side));}
Key pageAt(Key q){return {grid(float(q.first),PageChunks),grid(float(q.second),PageChunks)};}
int slot(Key p,Key q){return (q.second-p.second*PageChunks)*PageChunks+q.first-p.first*PageChunks;}
unsigned coverage(const VoxelWorld& w,Key q){
    unsigned mask=0;for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)
        if(w.charted.contains({q.first+x,q.second+z}))mask|=1u<<((z+1)*3+x+1);
    return mask;
}
uint64_t signature(const VoxelWorld& w,Key q){return (w.SurveyStamp(0,q)<<14)|(uint64_t(w.calendarDay)<<9)|coverage(w,q);}
std::array<Color,Chunk*Chunk> paint(const SurfaceSheet& sheet,Key q,unsigned mask,uint32_t seed,float phase,const std::array<float,3>& pigment,const std::array<Color,int(LastBlock)+1>& colors){
    std::array<Color,Chunk*Chunk> pixels{};
    auto at=[&](int x,int z){return sheet[(z+SurveyHalo)*SurveyWidth+x+SurveyHalo];};
    auto elevation=[](SurveyColumn c){return c.surface-(IsSlab(c.block)?.5f:0.f);};
    for(int z=0;z<Chunk;++z)for(int x=0;x<Chunk;++x){
        auto c=at(x,z);int xx=q.first*Chunk+x,zz=q.second*Chunk+z;
        if(c.block==Block::Air&&c.habitat==Habitat::Barren){pixels[z*Chunk+x]={77,105,127,255};continue;}
        auto hash=Hash(xx,zz,seed);float fleck=float(hash%17)/16-.5f;
        float dx=elevation(at(x+1,z))-elevation(at(x-1,z)),dz=elevation(at(x,z+1))-elevation(at(x,z-1));
        float rise=.17f*dx+.12f*dz;
        float sun=.96f+.31f*rise/std::sqrt(1+rise*rise);
        float horizon=0;
        for(int d=1;d<=SurveyHalo;++d){
            float riseAboveRay=elevation(at(x-d,z-(d+1)/2))-elevation(c)-d*.82f;
            horizon=std::max(horizon,riseAboveRay/(1.f+.20f*d));
        }
        float cast=std::clamp(horizon*.095f,0.f,.36f);
        c.block=BuildingMaterial(c.block);
        bool canopy=IsCanopy(c.block);
        Color base=colors[int(c.block)];
        if(c.block==Block::Water){
            float depth=std::clamp((c.surface-c.ground)/6.f,0.f,1.f);
            base=ColorLerp({53,175,170,255},{35,100,163,255},depth);
            sun=1+.035f*fleck;
        }else if(canopy){
            if(!ForestBlock(c.block))base=c.block==Block::Pine?Color{35,100,69,255}:Color{61,133,57,255};
            float height=std::clamp((c.surface-c.ground-3)/9.f,0.f,1.f);
            base=ColorLerp(base,ColorBrightness(base,.21f),height*.4f);
            bool rim=at(x-1,z).surface<c.surface-2||at(x,z-1).surface<c.surface-2;
            sun+=rim?.11f:.015f;sun+=.14f*fleck;
        }else if(c.block==Block::Grass||IsPlant(c.block)){
            base=ColorLerp({105,156,62,255},{148,174,76,255},std::clamp(c.ground/39.f,0.f,1.f));
            if(c.biome==Region::Woodland)base=ColorLerp(base,{60,121,56,255},.38f);
            if(c.block==Block::Flower)base=ColorLerp(base,{226,174,62,255},.4f);
        }else if(c.block==Block::Snow)base={213,226,217,255};
        else if(c.block==Block::Sand)base={202,183,112,255};
        else if(c.block==Block::Stone||c.block==Block::Deep)base={126,131,129,255};
        // Fine hypsometric lines follow the land, including the rims of cave mouths.
        bool contour=!canopy&&c.block!=Block::Water&&(c.surface%6==0)&&at(x,z+1).surface<c.surface;
        if(canopy||c.block==Block::Grass||IsPlant(c.block)){
            auto tint=VegetationTint(c.habitat,canopy);
            if(c.block!=PlantBlock(13)&&c.block!=PlantBlock(15)){
                float value=.25f*base.r+.60f*base.g+.15f*base.b;
                auto ch=[&](int i){return (unsigned char)std::clamp(value*pigment[i],0.f,255.f);};
                bool evergreen=c.block==Block::Pine||(canopy&&SpeciesOf(c.block)==TreeSpecies::Fir);
                float blend=evergreen?.35f:.66f;
                if(canopy&&ForestBlock(c.block)&&SpeciesOf(c.block)==TreeSpecies::Cherry)blend=.94f*(1-SpringBloom(phase));
                base=ColorLerp(base,{ch(0),ch(1),ch(2),255},blend);
            }
            base=ColorTint(base,{tint[0],tint[1],tint[2],255});
        }
        float lit=std::clamp(sun-cast+.038f*fleck-(contour?.13f:0),.42f,1.33f);
        auto channel=[&](int a){return (unsigned char)std::clamp(a*lit,0.f,255.f);};
        float dist=6;
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
            if(mask&(1u<<((j+1)*3+i+1)))continue;
            float ex=i<0?x+.5f:i>0?Chunk-x-.5f:0.f,ez=j<0?z+.5f:j>0?Chunk-z-.5f:0.f;
            dist=std::min(dist,std::hypot(ex,ez));
        }
        float fade=std::min(1.f,dist/5.5f);fade=fade*fade*(3-2*fade);
        pixels[z*Chunk+x]={channel(base.r),channel(base.g),channel(base.b),(unsigned char)(255*fade)};
    }
    return pixels;
}
}
float RealmView::MapSpan(const VoxelWorld& w,int zoom){
    if(w.player.y>=eaturm::chartAltitude)return 16000.f*std::pow(1.55f,float(std::clamp(zoom,0,18)));
    const auto& bounds=w.chartBounds;
    float limit=std::max(200.f,1.8f*Chunk*std::max(bounds[2]-bounds[0]+1,bounds[3]-bounds[1]+1));
    return std::min(40.f*std::pow(1.48f,float(std::clamp(zoom,0,18))),limit);
}
void RealmView::ClearMapCache(){
    if(mapTick_)TraceLog(LOG_INFO,"CARTOGRAPHY: %llu chunk paintings, %llu camera pans reusing every tile",(unsigned long long)mapBuilds_,(unsigned long long)mapPans_);
    for(auto& [k,page]:mapPages_)UnloadTexture(page.texture);
    mapPages_.clear();mapJobs_.clear();mapRequests_.clear();mapQueued_.clear();mapBounds_={};mapRevision_=0;
    mapScan_.reset();mipPending_.clear();mapTick_=mapBuilds_=mapPans_=0;
}
void RealmView::CaptureMapBackdrop(Rectangle v){
    rlDrawRenderBatchActive();
    const float sx=float(GetRenderWidth())/GetScreenWidth(),sy=float(GetRenderHeight())/GetScreenHeight();
    int width=std::max(1,int(v.width*sx)),height=std::max(1,int(v.height*sy));
    int x=int(v.x*sx),y=GetRenderHeight()-int(v.y*sy)-height;
    if(mapResolve_.texture.width!=width||mapResolve_.texture.height!=height){
        if(mapResolve_.id)UnloadRenderTexture(mapResolve_);
        if(mapBackdrop_.id)UnloadRenderTexture(mapBackdrop_);
        mapResolve_=LoadRenderTexture(width,height);
        mapBackdrop_=LoadRenderTexture(std::max(1,width/3),std::max(1,height/3));
        SetTextureFilter(mapBackdrop_.texture,TEXTURE_FILTER_BILINEAR);
    }
    rlBindFramebuffer(RL_READ_FRAMEBUFFER,0);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,mapResolve_.id);
    rlBlitFramebuffer(x,y,x+width,y+height,0,0,width,height,0x4000);
    rlBindFramebuffer(RL_READ_FRAMEBUFFER,mapResolve_.id);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,mapBackdrop_.id);
    rlBlitFramebuffer(0,0,width,height,0,0,mapBackdrop_.texture.width,mapBackdrop_.texture.height,0x4000);
    rlDisableFramebuffer();
}
void RealmView::DrawMapBackdrop(Rectangle box)const{
    if(mapBackdrop_.id)DrawTexturePro(mapBackdrop_.texture,{0,0,float(mapBackdrop_.texture.width),-float(mapBackdrop_.texture.height)},box,{},0,WHITE);
    DrawRectangleRec(box,{9,19,27,100});
}
void RealmView::PrepareMap(const VoxelWorld& w,Rectangle box,Vector2 focus,float span){
    ++mapTick_;
    float half=span*.5f,vertical=half*box.height/box.width;
    std::array<int,4> bounds={grid(focus.x-half,Chunk)-1,grid(focus.y-vertical,Chunk)-1,
                              grid(focus.x+half,Chunk)+1,grid(focus.y+vertical,Chunk)+1};
    bool moved=bounds!=mapBounds_;
    const bool dayChanged=mapCalendarDay_!=int(w.calendarDay);
    if(!moved&&!dayChanged&&mapRevision_==w.mapRevision&&!mapScan_&&mapJobs_.empty()&&
       mapRequests_.empty()&&mipPending_.empty()){
        if(focus.x!=lastMapFocus_.x||focus.y!=lastMapFocus_.y)++mapPans_;
        lastMapFocus_=focus;return;
    }
    auto consider=[&](Key q){
        if(mapQueued_.contains(q)||std::any_of(mapJobs_.begin(),mapJobs_.end(),[&](auto& j){return j.pos==q;}))return;
        auto page=pageAt(q);auto found=mapPages_.find(page);
        if(found!=mapPages_.end()&&found->second.stamps[slot(page,q)]==signature(w,q))return;
        mapQueued_.insert(q);mapRequests_.push_back(q);
    };
    if(moved||dayChanged||(!mapScan_&&mapRevision_!=w.mapRevision)){
        if(moved||dayChanged){mapRequests_.clear();mapQueued_.clear();}
        mapBounds_=bounds;mapRevision_=w.mapRevision;mapCalendarDay_=int(w.calendarDay);
        mapScan_=Key{bounds[0],bounds[1]};
        const int cx=grid(focus.x,Chunk),cz=grid(focus.y,Chunk);
        for(int x=cx-2;x<=cx+2;++x)for(int z=cz-2;z<=cz+2;++z)
            if(w.charted.contains({x,z}))consider({x,z});
    }
    const size_t pending=mapRequests_.size();
    if(mapScan_&&pending<64){
        auto it=w.charted.lower_bound(*mapScan_);
        for(int examined=0;examined<128&&it!=w.charted.end()&&it->first<=bounds[2]&&mapRequests_.size()<128;++examined){
            if(it->second<bounds[1]){it=w.charted.lower_bound({it->first,bounds[1]});continue;}
            if(it->second>bounds[3]){it=w.charted.lower_bound({it->first+1,bounds[1]});continue;}
            consider(*it++);
        }
        if(it==w.charted.end()||it->first>bounds[2])mapScan_.reset();
        else mapScan_=*it;
    }
    if(mapRequests_.size()!=pending||moved||dayChanged){
        auto distance=[&](Key q){float x=(q.first+.5f)*Chunk-focus.x,z=(q.second+.5f)*Chunk-focus.y;return x*x+z*z;};
        std::sort(mapRequests_.begin(),mapRequests_.end(),[&](Key a,Key b){return distance(a)>distance(b);});
    }
    size_t before=mapBuilds_;
    for(auto it=mapJobs_.begin();it!=mapJobs_.end();){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        auto pixels=it->result.get();
        const Key q=it->pos;
        if(q.first>=bounds[0]&&q.first<=bounds[2]&&q.second>=bounds[1]&&q.second<=bounds[3]){
            if(signature(w,q)==it->stamp){
                auto p=pageAt(q);auto& page=mapPages_[p];
                if(!page.texture.id){
                    Image im=GenImageColor(PagePixels,PagePixels,BLANK);
                    page.texture=LoadTextureFromImage(im);UnloadImage(im);SetTextureWrap(page.texture,TEXTURE_WRAP_CLAMP);
                }
                int index=slot(p,q);
                UpdateTextureRec(page.texture,{float(index%PageChunks*Chunk),float(index/PageChunks*Chunk),Chunk,Chunk},pixels.data());
                page.stamps[index]=it->stamp;page.used=mapTick_;mipPending_.insert(p);++mapBuilds_;
            }else mapRevision_=0;
        }
        it=mapJobs_.erase(it);
    }
    const double deadline=GetTime()+.001;
    while(mapJobs_.size()<2&&!mapRequests_.empty()&&GetTime()<deadline){
        Key q=mapRequests_.back();mapRequests_.pop_back();mapQueued_.erase(q);
        auto stamp=signature(w,q);
        float phase=w.SeasonPhase();
        auto colorize=[q,stamp,phase,seed=uint32_t(w.recipe.seed),colors=mapColors_](const SurfaceSheet& sheet){
            return paint(sheet,q,unsigned(stamp&511),seed,phase,SeasonPigment(phase),colors);
        };
        auto patch=distant_.find(q);
        if(patch!=distant_.end()&&patch->second.survey&&!w.Explored(q.first*Chunk,q.second*Chunk)){
            mapJobs_.push_back({q,stamp,std::async(std::launch::async,[sheet=patch->second.survey,colorize]{return colorize(*sheet);})});
        }else{
            auto snapshot=w.ScenerySnapshot(q,true);
            mapJobs_.push_back({q,stamp,std::async(std::launch::async,[s=std::move(snapshot),q,colorize]()mutable{
                s.GenerateScenery();return colorize(s.SurveySurface(q));})});
        }
    }
    if(!mipPending_.empty()){
        Key key=*mipPending_.begin();mipPending_.erase(key);
        auto it=mapPages_.find(key);
        if(it!=mapPages_.end()){
            auto& t=it->second.texture;GenTextureMipmaps(&t);SetTextureFilter(t,TEXTURE_FILTER_TRILINEAR);
            rlTextureParameters(t.id,RL_TEXTURE_MAG_FILTER,RL_TEXTURE_FILTER_NEAREST);
        }
    }
    if(mapBuilds_==before&&(focus.x!=lastMapFocus_.x||focus.y!=lastMapFocus_.y))++mapPans_;
    lastMapFocus_=focus;
    if(mapPages_.size()>256)for(auto it=mapPages_.begin();it!=mapPages_.end();){
        if(it->second.used+120>=mapTick_){++it;continue;}
        UnloadTexture(it->second.texture);it=mapPages_.erase(it);mapRevision_=0;
    }
}
void RealmView::DrawMap(const VoxelWorld& w,Rectangle box,Vector2 focus,float span){
    const bool large=box.width>300;float px=box.width/span;
    if(!large)DrawRectangleRec(box,{18,35,34,201});
    // Paint in world coordinates. Sub-block camera motion only changes quad positions.
    float left=focus.x-span*.5f,north=focus.y-box.height*.5f/px;
    for(auto& [key,page]:mapPages_){
        float x=float(key.first*PagePixels),z=float(key.second*PagePixels);
        float x0=std::max(x,left),x1=std::min(x+PagePixels,left+span);
        float z0=std::max(z,north),z1=std::min(z+PagePixels,north+box.height/px);
        if(x1<=x0||z1<=z0)continue;
        page.used=mapTick_;
        DrawTexturePro(page.texture,{x0-x,z0-z,x1-x0,z1-z0},
            {box.x+(x0-left)*px,box.y+(z0-north)*px,(x1-x0)*px,(z1-z0)*px},{},0,WHITE);
    }
    if(!large)DrawRectangleLinesEx(box,1.4f,{179,159,110,215});
    auto project=[&](float x,float z){return Vector2{box.x+(x-left)*px,box.y+(z-north)*px};};
    auto shrine=project(w.beacon.x+.5f,w.beacon.z+.5f);
    Rectangle inset{box.x+10,box.y+10,box.width-20,box.height-20};
    if(large&&w.Charted(w.beacon.x,w.beacon.z)&&CheckCollisionPointRec(shrine,inset)){
        DrawPoly(shrine,4,8,0,{27,48,41,255});DrawPoly(shrine,4,5.8f,0,{244,205,123,255});DrawPoly(shrine,4,3,0,{75,96,66,255});
    }
    auto pos=project(w.player.x,w.player.z);if(!CheckCollisionPointRec(pos,inset))return;
    float a=w.player.yaw;auto point=[&](float s,float angle){return Vector2{pos.x+s*std::sin(angle),pos.y-s*std::cos(angle)};};
    DrawCircleV(pos,large?10.f:6.f,{22,46,56,220});
    DrawTriangle(point(large?12.f:7.f,a),point(large?8.f:5.f,a-2.48f),point(large?8.f:5.f,a+2.48f),{174,229,245,255});
}
}
