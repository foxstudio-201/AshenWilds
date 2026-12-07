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
void chartPixels(const VoxelWorld::ChartTile& tile,unsigned mask,Color* target,int stride){
    // The same discovery border is shared by every tile with the same neighbors.
    using Edge=std::array<unsigned char,Chunk*Chunk>;
    static std::array<std::optional<Edge>,512> edges;
    auto& edge=edges[mask];
    if(!edge){
        edge.emplace();edge->fill(255);
        if(mask!=511)for(int z=0;z<Chunk;++z)for(int x=0;x<Chunk;++x){
            float squared=36.f;
            for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                if(mask&(1u<<((j+1)*3+i+1)))continue;
                float dx=i<0?x+.5f:i>0?Chunk-x-.5f:0.f,dz=j<0?z+.5f:j>0?Chunk-z-.5f:0.f;
                squared=std::min(squared,dx*dx+dz*dz);
            }
            float t=std::min(1.f,std::sqrt(squared)/5.5f);
            (*edge)[z*Chunk+x]=static_cast<unsigned char>(255*t*t*(3-2*t));
        }
    }
    for(int z=0;z<Chunk;++z)for(int x=0;x<Chunk;++x){
        const int i=z*Chunk+x;const auto* rgb=&tile.rgb[i*3];
        target[z*stride+x]={rgb[0],rgb[1],rgb[2],(*edge)[i]};
    }
}
void storePainting(const VoxelWorld& w,Key q,const std::array<Color,Chunk*Chunk>& pixels){
    auto& tile=w.chartTiles[q];tile.revision=w.SurveyStamp(0,q);tile.day=w.calendarDay;
    for(size_t i=0;i<pixels.size();++i){
        tile.rgb[3*i]=pixels[i].r;tile.rgb[3*i+1]=pixels[i].g;tile.rgb[3*i+2]=pixels[i].b;
    }
    w.unpainted.erase(q);
}
std::array<Color,Chunk*Chunk> paint(const SurfaceSheet& sheet,Key q,uint32_t seed,float phase,const std::array<float,3>& pigment,const std::array<Color,int(LastItem)+1>& colors){
    std::array<Color,Chunk*Chunk> pixels{};
    auto at=[&](int x,int z){return sheet[(z+SurveyHalo)*SurveyWidth+x+SurveyHalo];};
    auto elevation=[](SurveyColumn c){return c.surface-(IsSlab(c.block)&&FormOf(c.block)==SlabForm::Bottom?.5f:0.f);};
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
            if(c.block==Block::Flower)base=ColorLerp(base,{226,174,62,255},.4f);
        }else if(c.block==Block::Snow)base={213,226,217,255};
        else if(c.block==Block::Sand)base={202,183,112,255};
        else if(c.block==Block::Stone||c.block==Block::Deep)base={126,131,129,255};
        // Fine hypsometric lines follow the land, including the rims of cave mouths.
        bool contour=!canopy&&c.block!=Block::Water&&(c.surface%6==0)&&at(x,z+1).surface<c.surface;
        if(canopy||c.block==Block::Grass||IsPlant(c.block)){
            auto tint=BlendedVegetation(x+.5f,z+.5f,canopy,[&](int gx,int gz){return at(gx,gz).habitat;});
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
        pixels[z*Chunk+x]={channel(base.r),channel(base.g),channel(base.b),255};
    }
    return pixels;
}
}
RealmView::MapPixels RealmView::PaintSurvey(const SurfaceSheet& sheet,Key q,uint32_t seed,float phase) const{
    return paint(sheet,q,seed,phase,SeasonPigment(phase),mapColors_);
}
void RealmView::RememberSurvey(const VoxelWorld& w,Key q,const MapPixels& pixels){
    if(!w.unpainted.contains(q))return;
    ++w.mapRevision;
    storePainting(w,q,pixels);
    if(auto it=mapPages_.find(pageAt(q));it!=mapPages_.end())it->second.needsUpload=true;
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
    mapPages_.clear();mapJobs_.clear();mapRequests_.clear();mapRequestHead_=0;queuedMapTiles_.clear();mapBounds_={};
    mipPending_.clear();mapTick_=mapBuilds_=mapPans_=0;
    mapFullActive_=mapAllRequestsQueued_=false;
}
void RealmView::CaptureMapBackdrop(Rectangle v){
    rlDrawRenderBatchActive();
    const float sx=float(GetRenderWidth())/GetScreenWidth(),sy=float(GetRenderHeight())/GetScreenHeight();
    int width=std::max(1,int(v.width*sx)),height=std::max(1,int(v.height*sy));
    int x=int(v.x*sx),y=GetRenderHeight()-int(v.y*sy)-height;
    if(!backdropBlur_.id){
        backdropBlur_=LoadShader(nullptr,"shaders/ui_blur.fs");
        blurStep_=GetShaderLocation(backdropBlur_,"sampleStep");
    }
    if(mapResolve_.texture.width!=width||mapResolve_.texture.height!=height){
        if(mapResolve_.id)UnloadRenderTexture(mapResolve_);
        if(mapBackdrop_.id)UnloadRenderTexture(mapBackdrop_);
        mapResolve_=LoadRenderTexture(width,height);
        mapBackdrop_=LoadRenderTexture(std::max(1,width/2),std::max(1,height/2));
        if(mapBlurPass_.id)UnloadRenderTexture(mapBlurPass_);
        mapBlurPass_=LoadRenderTexture(mapBackdrop_.texture.width,mapBackdrop_.texture.height);
        for(auto texture:{mapResolve_.texture,mapBackdrop_.texture,mapBlurPass_.texture}){
            SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_CLAMP);
        }
    }
    rlBindFramebuffer(RL_READ_FRAMEBUFFER,0);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,mapResolve_.id);
    rlBlitFramebuffer(x,y,x+width,y+height,0,0,width,height,0x4000);
    rlBindFramebuffer(RL_READ_FRAMEBUFFER,mapResolve_.id);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER,mapBackdrop_.id);
    rlBlitFramebuffer(0,0,width,height,0,0,mapBackdrop_.texture.width,mapBackdrop_.texture.height,0x4000);
    rlDisableFramebuffer();
    const float bw=float(mapBackdrop_.texture.width),bh=float(mapBackdrop_.texture.height);
    auto filter=[&](Texture2D source,RenderTexture2D target,Vector2 step){
        BeginTextureMode(target);
        SetShaderValue(backdropBlur_,blurStep_,&step,SHADER_UNIFORM_VEC2);
        BeginShaderMode(backdropBlur_);
        DrawTexturePro(source,{0,0,bw,-bh},{0,0,bw,bh},{},0,WHITE);
        EndShaderMode();
        EndTextureMode();
    };
    for(int pass=0;pass<3;++pass){
        filter(mapBackdrop_.texture,mapBlurPass_,{1.f/bw,0});
        filter(mapBlurPass_.texture,mapBackdrop_,{0,1.f/bh});
    }
}
void RealmView::DrawMapBackdrop(Rectangle box)const{
    if(mapBackdrop_.id){
        const auto texture=mapBackdrop_.texture;
        DrawTexturePro(texture,{0,0,float(texture.width),-float(texture.height)},box,{},0,WHITE);
    }
    DrawRectangleRec(box,{9,19,27,76});
}
void RealmView::PrepareMap(const VoxelWorld& w,Rectangle box,Vector2 focus,float span){
    const bool fullMap=box.width>300;
    if(!fullMap){
        mapFullActive_=false;
        if(mapAllRequestsQueued_){
            for(auto it=mapRequests_.begin()+mapRequestHead_;it!=mapRequests_.end();++it)queuedMapTiles_.erase(*it);
            mapRequests_.clear();
            mapRequestHead_=0;
            mapAllRequestsQueued_=false;
        }
    }
    else if(!mapFullActive_){mapFullActive_=true;mapAllRequestsQueued_=false;}
    if(!mapTick_&&!w.chartTiles.empty())
        TraceLog(LOG_INFO,"CARTOGRAPHY: loaded %zu saved chunk paintings",w.chartTiles.size());
    ++mapTick_;
    const float half=span*.5f,vertical=half*box.height/box.width;
    std::array<int,4> bounds={grid(focus.x-half,Chunk)-1,grid(focus.y-vertical,Chunk)-1,
                              grid(focus.x+half,Chunk)+1,grid(focus.y+vertical,Chunk)+1};
    mapBounds_=bounds;

    std::vector<Key> wantedPages;
    const Key first=pageAt({bounds[0],bounds[1]}),last=pageAt({bounds[2],bounds[3]});
    const int prefetch=fullMap&&span<Chunk*PageChunks*20.f?1:0;
    const int pageZMin=first.second-prefetch,pageZMax=last.second+prefetch;
    for(int pageX=first.first-prefetch;pageX<=last.first+prefetch;++pageX){
        auto page=w.chartPages.lower_bound({pageX,pageZMin});
        for(;page!=w.chartPages.end()&&page->first==pageX&&page->second<=pageZMax;++page)
            wantedPages.push_back(*page);
    }
    auto pageDistance=[&](Key page){
        const float x=(page.first*PageChunks+PageChunks*.5f)*Chunk-focus.x;
        const float z=(page.second*PageChunks+PageChunks*.5f)*Chunk-focus.y;
        return x*x+z*z;
    };
    std::sort(wantedPages.begin(),wantedPages.end(),[&](Key a,Key b){return pageDistance(a)<pageDistance(b);});
    const std::set<Key> wanted(wantedPages.begin(),wantedPages.end());

    auto ensurePage=[&](Key key)->MapPage&{
        auto [where,fresh]=mapPages_.try_emplace(key);
        auto& page=where->second;
        if(fresh){
            Image image=GenImageColor(PagePixels,PagePixels,BLANK);
            page.texture=LoadTextureFromImage(image);
            UnloadImage(image);
            SetTextureWrap(page.texture,TEXTURE_WRAP_CLAMP);
            page.used=mapTick_;
        }
        page.used=mapTick_;
        // Coverage at a page edge also depends on its neighbours. Survey stamps
        // are globally increasing; the newest one identifies this neighborhood.
        uint64_t revision=0;
        for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)
            revision=std::max(revision,w.SurveyStamp(3,{key.first+x,key.second+z}));
        if(!page.needsUpload&&page.surveyRevision==revision&&page.day==w.calendarDay)return page;
        page.needsUpload=false;
        page.surveyRevision=revision;page.day=w.calendarDay;page.painted=true;
        for(int z=0;z<PageChunks;++z)for(int x=0;x<PageChunks;++x){
            Key q{key.first*PageChunks+x,key.second*PageChunks+z};
            if(!w.charted.contains(q))continue;
            auto saved=w.chartTiles.find(q);
            if(saved==w.chartTiles.end()){page.painted=false;continue;}
            if(saved->second.revision!=w.SurveyStamp(0,q)||saved->second.day!=w.calendarDay)page.painted=false;
            const auto stamp=signature(w,q);
            const int index=slot(key,q);
            if(page.stamps[index]==stamp)continue;
            MapPixels pixels;
            chartPixels(saved->second,unsigned(stamp&511),pixels.data(),Chunk);
            UpdateTextureRec(page.texture,
                {float(index%PageChunks*Chunk),float(index/PageChunks*Chunk),Chunk,Chunk},pixels.data());
            page.stamps[index]=stamp;
            mipPending_.insert(key);
        }
        return page;
    };

    for(Key page:wantedPages)ensurePage(page);

    bool newRequests=false;
    auto request=[&](Key q){
        if(!w.charted.contains(q)||queuedMapTiles_.contains(q))return;
        const Key page=pageAt(q);
        const int index=slot(page,q);
        auto saved=w.chartTiles.find(q);
        if(saved!=w.chartTiles.end()&&saved->second.revision==w.SurveyStamp(0,q)&&
           saved->second.day==w.calendarDay){
            if(!wanted.contains(page))return;
            const auto stamp=signature(w,q);
            auto gpu=mapPages_.find(page);
            if(gpu!=mapPages_.end()&&gpu->second.stamps[index]==stamp)return;
        }
        queuedMapTiles_.insert(q);
        mapRequests_.push_back(q);
        newRequests=true;
    };
    if(fullMap&&!mapAllRequestsQueued_){
        // Queue every discovered tile when opening the full map. Cached paintings
        // above are restored immediately; unpainted/stale surveys can finish in
        // the background even when their page is currently off screen.
        for(Key q:w.charted)request(q);
        mapAllRequestsQueued_=true;
    }else{
        for(Key page:wantedPages)if(!mapPages_.at(page).painted)
            for(int z=0;z<PageChunks;++z)for(int x=0;x<PageChunks;++x)
                request({page.first*PageChunks+x,page.second*PageChunks+z});
    }

    if(newRequests&&mapRequests_.size()-mapRequestHead_>1){
        std::sort(mapRequests_.begin()+mapRequestHead_,mapRequests_.end(),[&](Key a,Key b){
            auto distance=[&](Key q){
                const float x=(q.first+.5f)*Chunk-focus.x,z=(q.second+.5f)*Chunk-focus.y;
                return x*x+z*z;
            };
            return distance(a)<distance(b);
        });
    }

    for(auto it=mapJobs_.begin();it!=mapJobs_.end();){
        if(it->result.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        auto pixels=it->result.get();
        const Key q=it->pos;
        if((signature(w,q)>>9)==(it->stamp>>9)){
            storePainting(w,q,pixels);
            ++mapBuilds_;
            const Key page=pageAt(q);
            if(auto found=mapPages_.find(page);found!=mapPages_.end())found->second.needsUpload=true;
            if(wanted.contains(page))ensurePage(page);
        }
        queuedMapTiles_.erase(q);
        it=mapJobs_.erase(it);
    }

    const double deadline=GetTime()+.001;
    while(mapJobs_.size()<2&&mapRequestHead_<mapRequests_.size()&&GetTime()<deadline){
        const Key q=mapRequests_[mapRequestHead_++];
        queuedMapTiles_.erase(q);
        const auto saved=w.chartTiles.find(q);
        if(saved!=w.chartTiles.end()&&saved->second.revision==w.SurveyStamp(0,q)&&
           saved->second.day==w.calendarDay&&wanted.contains(pageAt(q))){
            ensurePage(pageAt(q));
            continue;
        }
        const auto stamp=signature(w,q);
        const float phase=w.SeasonPhase();
        auto colorize=[q,phase,seed=uint32_t(w.recipe.seed),colors=mapColors_](const SurfaceSheet& sheet){
            return paint(sheet,q,seed,phase,SeasonPigment(phase),colors);
        };
        const auto patch=distant_.find(q);
        if(patch!=distant_.end()&&patch->second.survey&&!w.Explored(q.first*Chunk,q.second*Chunk)){
            queuedMapTiles_.insert(q);
            mapJobs_.push_back({q,stamp,std::async(std::launch::async,
                [sheet=patch->second.survey,colorize]{return colorize(*sheet);})});
        }else{
            auto snapshot=w.CaptureScenery(q,true);
            queuedMapTiles_.insert(q);
            mapJobs_.push_back({q,stamp,std::async(std::launch::async,
                [input=std::move(snapshot),q,colorize]{
                    auto s=input.Materialize();
                    s.GenerateScenery();
                    return colorize(s.SurveySurface(q));
                })});
        }
    }
    if(mapRequestHead_==mapRequests_.size()){mapRequests_.clear();mapRequestHead_=0;}
    else if(mapRequestHead_>1024&&mapRequestHead_*2>mapRequests_.size()){
        mapRequests_.erase(mapRequests_.begin(),mapRequests_.begin()+mapRequestHead_);
        mapRequestHead_=0;
    }

    if(!mipPending_.empty()){
        const Key key=*mipPending_.begin();
        mipPending_.erase(key);
        auto it=mapPages_.find(key);
        if(it!=mapPages_.end()){
            auto& texture=it->second.texture;
            GenTextureMipmaps(&texture);
            SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);
            rlTextureParameters(texture.id,RL_TEXTURE_MAG_FILTER,RL_TEXTURE_FILTER_NEAREST);
        }
    }
    if(focus.x!=lastMapFocus_.x||focus.y!=lastMapFocus_.y)++mapPans_;
    lastMapFocus_=focus;
    if(mapPages_.size()>256)for(auto it=mapPages_.begin();it!=mapPages_.end();){
        if(it->second.used+120>=mapTick_){++it;continue;}
        UnloadTexture(it->second.texture);
        it=mapPages_.erase(it);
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
