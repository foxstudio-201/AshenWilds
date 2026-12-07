#include "ui/TitleScreen.h"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace wilds;
namespace fs=std::filesystem;
namespace {
fs::path previewPath(fs::path world){return world.replace_extension(".preview.png");}
auto readWorld(fs::path path){
    return std::async(std::launch::async,[path=std::move(path)]() -> std::unique_ptr<VoxelWorld> {
        try {
            Recipe empty{};empty.terrain=TerrainPreset::Legacy;
            auto world=std::make_unique<VoxelWorld>(empty);
            if(world->Restore(path))return world;
        }catch(const std::exception&){}
        return {};
    });
}
bool ready(const auto& task){return task.wait_for(std::chrono::seconds(0))==std::future_status::ready;}
constexpr Color bronze{214,177,114,255},paper{244,231,207,255},slate{27,42,49,255};
constexpr const char* names[]={"Survival","Creative","Adventure"};
}
Rectangle TitleScreen::WorldCard(int i)const{
    auto box=RealmBox(.066f+(i%3)*.293f,.222f+(i/3)*.302f,.276f,.272f);
    box.y-=worldLift_[i]*Height()*.013f;return box;
}
Rectangle TitleScreen::TrashButton(Rectangle box)const{
    float s=Height()*.046f;return {box.x+box.width-s-7,box.y+7,s,s};
}
void TitleScreen::ClearGallery(){
    if(survey_){survey_.reset();realmView_.Reset();}
    previewReadFile_.clear();surveyFile_.clear();for(auto& [key,image]:worldPreviews_)if(image.id)UnloadTexture(image);
    worldPreviews_.clear();confirmDelete_=false;worldLift_={};hoveredWorld_=-1;
}
void TitleScreen::SavePreview(const fs::path& world){
    rlDrawRenderBatchActive();Image image=LoadImageFromScreen();
    if(!IsImageValid(image))return;
    auto v=graphics_.Viewport();
    float sx=float(image.width)/GetScreenWidth(),sy=float(image.height)/GetScreenHeight();
    Rectangle crop{v.x*sx,v.y*sy,v.width*sx,v.height*sy};
    float target=16.f/9;if(crop.width>crop.height*target){float size=crop.height*target;crop.x+=(crop.width-size)/2;crop.width=size;}
    else{float size=crop.width/target;crop.y+=(crop.height-size)/2;crop.height=size;}
    ImageCrop(&image,crop);ImageResize(&image,480,270);
    auto path=previewPath(world),temp=world;temp.replace_extension(".pending.png");
    if(ExportImage(image,temp.string().c_str())){
        std::error_code ec;fs::rename(temp,path,ec);
        if(ec)TraceLog(LOG_WARNING,"GALLERY: preview update failed: %s",ec.message().c_str());
    }
    UnloadImage(image);
}
bool TitleScreen::PrepareGallery(float time){
    for(int i=worldOffset_;i<std::min(int(worlds_.size()),worldOffset_+6);++i){
        auto& entry=worlds_[i];if(worldPreviews_.contains(entry.path))continue;
        auto path=previewPath(entry.path);
        if(fs::exists(path)){
            auto texture=LoadTexture(path.string().c_str());
            if(texture.id){SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);worldPreviews_.emplace(entry.path,texture);continue;}
        }
        if(survey_&&surveyFile_!=entry.path){survey_.reset();realmView_.Reset();}
        if(!survey_){
            if(previewRead_.valid()&&previewReadFile_!=entry.path){
                if(!ready(previewRead_))break;
                previewRead_.get();
            }
            if(!previewRead_.valid()){previewRead_=readWorld(entry.path);previewReadFile_=entry.path;}
            if(!ready(previewRead_))break;
            survey_=previewRead_.get();surveyFile_=entry.path;
            if(!survey_){worldPreviews_[entry.path]={};continue;}
            realmView_.Initialize(scene_.LeafBlock(),scene_.Plants(),scene_.TreeParts(),scene_.Torches(),scene_.Cacti(),scene_.Desert());realmView_.Reset();
            realmView_.SetHorizonStorage(entry.path);
            realmView_.EnterView(survey_->player.yaw);
        }
        if(realmView_.Build(*survey_,2)>0)break;
        realmView_.Landscape(scene_,*survey_,time,graphics_,false,{});
        SavePreview(entry.path);survey_.reset();realmView_.Reset();
        auto texture=LoadTexture(path.string().c_str());if(texture.id)SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR);
        worldPreviews_[entry.path]=texture;
        return true; // Landscape has already begun this window frame.
    }
    return false;
}
void TitleScreen::UpdateGallery(float dt,Vector2 mouse,bool click,bool enter,bool back,int horizontal,int vertical){
    int n=int(worlds_.size());
    auto hit=[&](Rectangle r){return click&&CheckCollisionPointRec(mouse,r);};
    if(confirmDelete_){
        if(back||hit(RealmBox(.32f,.56f,.16f,.07f))){confirmDelete_=false;return;}
        if(enter||hit(RealmBox(.52f,.56f,.16f,.07f))){
            auto path=worlds_[worldFocus_].path;
            auto trash=path.parent_path()/".trash"/std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
            std::error_code ec;fs::create_directories(trash,ec);if(!ec)fs::rename(path,trash/path.filename(),ec);
            if(ec){worldError_="Could not remove this world.";confirmDelete_=false;return;}
            auto thumb=previewPath(path);if(fs::exists(thumb,ec))fs::rename(thumb,trash/thumb.filename(),ec);
            ClearGallery();worlds_=VoxelWorld::List(path.parent_path());worldFocus_=std::clamp(worldFocus_,0,std::max(0,n-2));worldOffset_=worldFocus_/6*6;worldError_.clear();
        }
        return;
    }
    if(back||hit(RealmBox(.768f,.867f,.163f,.065f))){Back();return;}
    if(!n)return;
    int delta=horizontal+vertical*3;
    if(GetMouseWheelMove())delta=GetMouseWheelMove()>0?-6:6;
    if(hit(RealmBox(.066f,.867f,.055f,.065f)))delta=-6;
    if(hit(RealmBox(.134f,.867f,.055f,.065f)))delta=6;
    worldFocus_=std::clamp(worldFocus_+delta,0,n-1);worldOffset_=worldFocus_/6*6;
    hoveredWorld_=-1;
    for(int i=0;i<std::min(6,n-worldOffset_);++i){
        auto box=WorldCard(i);bool over=CheckCollisionPointRec(mouse,box);
        worldLift_[i]+=((over?1.f:0.f)-worldLift_[i])*(1-std::exp(-dt*16));
        if(over)hoveredWorld_=i+worldOffset_;
        if(hit(TrashButton(box))){worldFocus_=i+worldOffset_;confirmDelete_=true;return;}
        if(hit(box)){worldFocus_=i+worldOffset_;enter=true;}
    }
    if(IsKeyPressed(KEY_DELETE)){confirmDelete_=true;return;}
    if(!enter)return;
    auto entry=worlds_[worldFocus_];
    readFrames_=0;
    if(survey_&&surveyFile_==entry.path){
        std::promise<std::unique_ptr<VoxelWorld>> loaded;
        realmRead_=loaded.get_future();loaded.set_value(std::move(survey_));
    }else if(previewRead_.valid()&&previewReadFile_==entry.path)realmRead_=std::move(previewRead_);
    else realmRead_=readWorld(entry.path);
    realmFile_=entry.path;realmView_.SetHorizonStorage(entry.path);recipe_=entry.recipe;loadingSaved_=true;
    orbit_=0;progress_=0;worldError_.clear();Enter(Page::WorldLoading);
}
bool TitleScreen::FinishRealmRead(){
    ++readFrames_;
    if(!ready(realmRead_))return false;
    realm_=realmRead_.get();orbit_=0;
    TraceLog(LOG_INFO,"REALM: save read finished after %u loading frames",readFrames_);
    if(!realm_){
        Enter(Page::Load);worldError_="Could not open this world.";
        return false;
    }
    realmView_.Initialize(scene_.LeafBlock(),scene_.Plants(),scene_.TreeParts(),scene_.Torches(),scene_.Cacti(),scene_.Desert());
    realmView_.Reset();
    return true;
}
void TitleScreen::DrawGallery(){
    float h=Height();int n=int(worlds_.size());
    if(!n)Label("No worlds have been created yet.",Width()*.09f,h*.31f,h*.035f,paper);
    for(int i=0;i<std::min(6,n-worldOffset_);++i){
        auto& item=worlds_[worldOffset_+i];auto box=WorldCard(i);
        bool active=worldOffset_+i==(hoveredWorld_>=0?hoveredWorld_:worldFocus_);
        DrawRectangleRec({box.x+3,box.y+5+worldLift_[i]*3,box.width,box.height},{5,12,16,185});DrawRectangleRec(box,slate);
        Rectangle vista{box.x+2,box.y+2,box.width-4,box.height-h*.070f};
        auto it=worldPreviews_.find(item.path);
        if(it!=worldPreviews_.end()&&it->second.id){
            auto tex=it->second;float clip=tex.width*vista.height/vista.width;
            Rectangle source{0,(tex.height-clip)*.45f,float(tex.width),clip};
            if(clip>tex.height){source={0,0,tex.height*vista.width/vista.height,float(tex.height)};source.x=(tex.width-source.width)*.5f;}
            DrawTexturePro(tex,source,vista,{},0,WHITE);
        }else Label("Surveying terrain",vista.x+12,vista.y+vista.height*.43f,h*.023f,paper);
        auto del=TrashButton(box);DrawRectangleRec(del,{19,28,34,218});float s=del.width;Vector2 c{del.x+s*.5f,del.y+s*.5f};
        DrawRectangleLinesEx({c.x-s*.17f,c.y-s*.10f,s*.34f,s*.36f},1.6f,paper);DrawLineEx({c.x-s*.24f,c.y-s*.17f},{c.x+s*.24f,c.y-s*.17f},1.7f,paper);
        DrawLineEx({c.x-s*.08f,c.y-s*.24f},{c.x+s*.08f,c.y-s*.24f},1.7f,paper);
        float y=vista.y+vista.height+h*.015f;
        auto mode=Tr(names[int(item.recipe.mode)]);float mw=MeasureTextEx(nameFont_,mode,h*.021f,.3f).x;
        float size=h*.031f,available=box.width-mw-32;
        size*=std::min(1.f,available/std::max(1.f,MeasureTextEx(nameFont_,item.recipe.name.c_str(),size,.3f).x));
        DrawTextEx(nameFont_,item.recipe.name.c_str(),{box.x+10,y},size,.3f,paper);
        DrawTextEx(nameFont_,mode,{box.x+box.width-mw-10,y+3},h*.021f,.3f,bronze);
        DrawRectangleLinesEx(box,active?2.f:1.f,active?bronze:Color{76,89,94,255});
    }
    if(n>6){EditorButton(RealmBox(.066f,.867f,.055f,.065f),"<");EditorButton(RealmBox(.134f,.867f,.055f,.065f),">");
        Label(TextFormat("%d / %d",worldOffset_/6+1,(n+5)/6),Width()*.205f,h*.888f,h*.026f,bronze);}
    if(confirmDelete_&&n){
        DrawRectangleRec(RealmBox(0,0,1,1),{4,9,14,215});PanelSurface(RealmBox(.27f,.32f,.46f,.36f));
        Label("Remove saved world?",Width()*.32f,h*.365f,h*.046f,paper);
        Label(worlds_[worldFocus_].recipe.name.c_str(),Width()*.32f,h*.455f,h*.031f,bronze);
        EditorButton(RealmBox(.32f,.56f,.16f,.07f),"Cancel");EditorButton(RealmBox(.52f,.56f,.16f,.07f),"Delete world",true);
    }
}
