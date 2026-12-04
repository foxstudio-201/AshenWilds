#include "ui/TitleScreen.h"
#include <algorithm>
#include <chrono>

namespace {
constexpr int visibleRows=4;
constexpr Color gold{214,173,115,255}, ivory{239,228,203,255}, muted{181,183,176,255};
std::vector<const ModInfo*> entries(const ModRegistry& mods,bool skins){
    std::vector<const ModInfo*> result;
    if(skins)result.push_back(nullptr); // Built-in character.
    for(const auto& mod:mods.GetMods())
        if(skins?!mod.playerModel.empty():!mod.id.starts_with("local/"))result.push_back(&mod);
    return result;
}
}

Rectangle TitleScreen::ModControl(int column,int row,int columns)const {
    const float width=std::min(Width()*.47f,Height()*.88f)/columns;
    return {Left()+column*width,Height()*(.238f+row*.075f),width-4,Height()*.059f};
}

void TitleScreen::EquipSkin(ModRegistry& mods,const std::string& id){
    if(!mods.SelectPlayer(id)){modStatus_="Could not save the skin selection.";return;}
    scene_.SetPlayerSkin(mods.GetPlayerModelOverride());
    modStatus_="Player skin equipped.";
}

void TitleScreen::BeginSkinImport(ModRegistry& mods,const std::filesystem::path& source){
    if(source.empty()||skinJob_.valid())return;
    skinTab_=1;
    modStatus_="Importing skin…";
    skinJob_=std::async(std::launch::async,ImportPlayerSkin,source,mods.SkinLibrary(),std::filesystem::current_path());
}

void TitleScreen::FinishSkinImport(ModRegistry& mods){
    if(page_!=Page::Mods || !skinJob_.valid() ||
       skinJob_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
    auto result=skinJob_.get();
    if(!result.error.empty()){modStatus_=std::move(result.error);return;}
    mods.Refresh();
    EquipSkin(mods,"local/"+result.id);
    modTab_=skinTab_=0;
    auto items=entries(mods,true);
    auto it=std::find_if(items.begin(),items.end(),[&](auto m){return m && m->id=="local/"+result.id;});
    selected_=int(it-items.begin());modOffset_=std::max(0,selected_-visibleRows+1);
}

void TitleScreen::UpdateMods(ModRegistry& mods,bool click,Vector2 mouse){
    auto hit=[&](Rectangle r){return click && CheckCollisionPointRec(mouse,r);};
    if(Pressed(KEY_ESCAPE)||IsKeyPressed(KEY_BACKSPACE)||hit(BackButton())){Back();return;}
    if(Pressed(KEY_TAB)||hit(ModControl(0,0,2))||hit(ModControl(1,0,2))){
        modTab_=Pressed(KEY_TAB)?1-modTab_:int(hit(ModControl(1,0,2)));
        selected_=modOffset_=0;return;
    }
    if(!modTab_ && (Pressed(KEY_RIGHT)||Pressed(KEY_LEFT)||hit(ModControl(0,1,2))||hit(ModControl(1,1,2)))){
        skinTab_=(Pressed(KEY_RIGHT)||Pressed(KEY_LEFT))?1-skinTab_:int(hit(ModControl(1,1,2)));
        selected_=modOffset_=0;return;
    }
    if(!modTab_&&IsFileDropped()){
        auto files=LoadDroppedFiles();
        if(files.count==1)BeginSkinImport(mods,std::filesystem::path(reinterpret_cast<const char8_t*>(files.paths[0])));
        else modStatus_="Drop one model or folder at a time.";
        UnloadDroppedFiles(files);return;
    }
    if(!modTab_ && skinTab_){
        if(!skinJob_.valid() && (hit(ModControl(0,3))||Pressed(KEY_ENTER)))
            BeginSkinImport(mods,ChoosePlayerSkin(GetWindowHandle()));
        return;
    }
    auto list=entries(mods,!modTab_);
    int count=int(list.size());
    if(!count)return;
    int step=int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP));
    float wheel=GetMouseWheelMove();
    if(wheel)step=wheel>0?-1:1;
    selected_=std::clamp(selected_+step,0,count-1);
    modOffset_=std::clamp(modOffset_,std::max(0,selected_-visibleRows+1),selected_);
    for(int i=modOffset_;i<std::min(count,modOffset_+visibleRows);++i)
        if(hit(ModControl(0,2+i-modOffset_))){
            selected_=i;
            if(!modTab_ && (!list[i]||list[i]->enabled))EquipSkin(mods,list[i]?list[i]->id:"");
            return;
        }
    if(!modTab_ && Pressed(KEY_ENTER) && (!list[selected_]||list[selected_]->enabled))
        EquipSkin(mods,list[selected_]?list[selected_]->id:"");
}

void TitleScreen::DrawMods(const ModRegistry& mods){
    const float h=Height();
    auto tab=[&](int col,int row,const char* label,bool on){
        auto r=ModControl(col,row,2);
        DrawRectangleRec(r,on?Color{55,51,43,214}:Color{24,32,34,207});
        DrawRectangleRec({r.x,r.y+r.height-2,r.width,on?2.f:1.f},on?gold:Fade(muted,.35f));
        Label(label,r.x+10,r.y+r.height*.18f,h*.026f,on?ivory:muted);
    };
    tab(0,0,"Character skins",!modTab_);tab(1,0,"Mod packs",modTab_!=0);
    if(!modTab_){
        tab(0,1,"Installed skins",!skinTab_);tab(1,1,"Import skin",skinTab_!=0);
    }else Label("Installed packs",Left()+8,ModControl(0,1).y,h*.029f,muted);
    if(!modTab_ && skinTab_){
        Label("Drop a model file or its folder here.",Left()+8,ModControl(0,2).y,h*.025f,ivory);
        Row(ModControl(0,3),skinJob_.valid()?"Importing skin…":"Choose model file","FBX / GLB",!skinJob_.valid());
        Label("FBX uses Blender. Game-ready GLB loads directly.",Left()+8,ModControl(0,4).y,h*.022f,muted);
    }else{
        auto list=entries(mods,!modTab_);
        auto active=mods.GetPlayerModelOverride();
        for(int i=modOffset_;i<std::min(int(list.size()),modOffset_+visibleRows);++i){
            auto m=list[i];
            auto value=m && !m->enabled?"Disabled":modTab_?(m?m->version.c_str():""):
                (m?m->playerModel==active:active.empty())?"Equipped":"";
            Row(ModControl(0,2+i-modOffset_),m?m->name.c_str():"Original player",value,i==selected_);
        }
        if(list.empty())Label("No mod packs installed.",Left()+8,ModControl(0,2).y,h*.026f,muted);
        if(int(list.size())>visibleRows)Label(TextFormat("%d – %d / %d",modOffset_+1,std::min(int(list.size()),modOffset_+visibleRows),int(list.size())),Left()+8,ModControl(0,6).y,h*.02f,muted);
    }
    if(!modStatus_.empty()){
        const auto message=Tr(modStatus_.c_str());
        float fontSize=h*.024f;
        auto bounds=MeasureTextEx(font_,message,fontSize,1);
        if(bounds.x>Width()*.63f)fontSize*=Width()*.63f/bounds.x;
        Label(message,Left()+8,h*.77f,fontSize,gold);
    }
    DrawBackButton(false);
}
