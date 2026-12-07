#include "ui/TitleScreen.h"
#include "world/LunarOrbits.h"
#include "render/Genesis.h"
#include "core/UiText.h"
#include <algorithm>
#include "rlgl.h"
#include <chrono>
#include <cmath>
#include <sstream>
#include <limits>

using namespace wilds;
namespace {
constexpr Color ink{14,21,25,255},panel{22,32,36,255},gold{220,181,120,255},ivory{245,233,210,255},dim{166,182,177,255};
Rectangle rebirthButton(float w,float h){return {w*.405f,h*.78f,w*.19f,h*.064f};}
constexpr const char* deathMessages[]={"You have died.","You fell to your death.","You drowned.","Lava consumed you.","You froze to death.","You died of heatstroke.","A goblin struck you down.","A dragon struck you down.","Dragon plasma consumed you.","You died in a dragon crash.","A falling tree crushed you.","You died striking a tree bare-handed."};
constexpr const char* modes[]={"Survival","Creative","Adventure"};
constexpr const char* taglines[]={"Endure the wilds","Shape the land","Follow the ember"};
constexpr const char* details[]={
    "Gather blocks, build shelter and watch your footing. Long falls cost health. Seek the ember shrine beyond the river.",
    "Fly above the canopy. Place unlimited stone, timber and water, or carve through the mountain to shape your own realm.",
    "The land is protected. Follow the shrine marker through the valley and rekindle the ember left by the first pilgrims."};
constexpr const char* verses[]={
    "I remember two seas, each beneath a different sky. When their worlds touched, every bell in the dark rang once.",
    "From their ashes rose a shore without a name. Beneath its roots the last fire is fading, and the hollow stars are listening.",
    "You are the spark that crossed the silence. Find the ember shrine in the valley. Give its flame a reason to burn again."};
constexpr const char* terrainNames[]={"Default terrain","Superflat","Large Biomes","Amplified","Floating islands"};
constexpr const char* densityNames[]={"Sparse","Natural","Lush"};
Color accent(int i){return i==0?Color{231,160,94,255}:i==1?Color{129,199,171,255}:Color{184,165,215,255};}
int64_t newSeed(){return std::chrono::high_resolution_clock::now().time_since_epoch().count();}
void modeIcon(int i,Vector2 c,float r,Color col){
    auto v=[&](float x,float y){return Vector2{c.x+x*r,c.y+y*r};};
    auto line=[&](float x,float y,float a,float b){DrawLineEx(v(x,y),v(a,b),std::max(1.5f,r*.12f),col);};
    if(i==0){line(-.78f,.70f,.62f,.42f);line(-.63f,.42f,.79f,.70f);line(-.52f,.30f,-.63f,-.08f);line(-.63f,-.08f,-.04f,-.9f);
        line(-.04f,-.9f,.02f,-.28f);line(.02f,-.28f,.36f,-.48f);line(.36f,-.48f,.59f,.05f);line(.59f,.05f,.41f,.32f);}
    else if(i==1){line(0,-.87f,.8f,-.4f);line(.8f,-.4f,.8f,.43f);line(.8f,.43f,0,.9f);line(0,.9f,-.8f,.43f);line(-.8f,.43f,-.8f,-.4f);line(-.8f,-.4f,0,-.87f);line(-.8f,-.4f,0,.05f);line(.8f,-.4f,0,.05f);line(0,.05f,0,.9f);}
    else{DrawCircleLinesV(c,.72f*r,col);line(-.43f,.58f,.41f,-.7f);line(.41f,-.7f,.22f,.11f);line(.22f,.11f,-.43f,.58f);line(-.25f,-.11f,.41f,-.7f);}
}
enum class MapTool { Pack, Atlas, Roster, Plus, Minus, Center, Close };
Rectangle chartButton(MapTool t,float w,float h){
    float row=h*.074f,unit=std::min(w*.159f,h*.258f);
    if(int(t)<=2)return {w*.055f+int(t)*unit,0,unit,row};
    if(t==MapTool::Close)return {w-row,0,row,row};
    if(t==MapTool::Center)return {w*.815f,h*.116f,w*.168f,h*.048f};
    float size=h*.043f;
    return {w*.974f-(t==MapTool::Plus?2:1)*size,h*.852f,size-2,size};
}

void chartIcon(MapTool tool,Vector2 c,float size,Color color){
    auto point=[&](float x,float y){return Vector2{c.x+size*x,c.y+size*y};};
    auto line=[&](float x,float y,float u,float v){DrawLineEx(point(x,y),point(u,v),std::max(1.5f,size*.13f),color);};
    switch(tool){
    case MapTool::Pack:
        DrawRectangleLinesEx({c.x-size*.62f,c.y-size*.50f,size*1.24f,size*1.22f},1.8f,color);
        DrawRing(point(0,-.48f),size*.29f,size*.40f,180,360,16,color);line(-.55f,.10f,.55f,.10f);break;
    case MapTool::Atlas:
        line(-.82f,-.48f,-.27f,-.68f);line(-.27f,-.68f,.27f,-.44f);line(.27f,-.44f,.82f,-.65f);
        line(-.82f,.63f,-.27f,.44f);line(-.27f,.44f,.27f,.68f);line(.27f,.68f,.82f,.47f);
        line(-.82f,-.48f,-.82f,.63f);line(-.27f,-.68f,-.27f,.44f);line(.27f,-.44f,.27f,.68f);line(.82f,-.65f,.82f,.47f);break;
    case MapTool::Roster:DrawCircleLinesV(point(0,-.30f),size*.32f,color);DrawRing(point(0,.65f),size*.52f,size*.64f,180,360,18,color);break;
    case MapTool::Center:DrawCircleLinesV(c,size*.51f,color);line(-.8f,0,-.32f,0);line(.32f,0,.8f,0);line(0,-.8f,0,-.32f);line(0,.32f,0,.8f);break;
    case MapTool::Plus:line(0,-.58f,0,.58f);[[fallthrough]];
    case MapTool::Minus:line(-.58f,0,.58f,0);break;
    case MapTool::Close:line(-.5f,-.5f,.5f,.5f);line(-.5f,.5f,.5f,-.5f);break;
    }
}
void lockIcon(Vector2 c,float r,bool open){
    DrawRectangleLinesEx({c.x-r*.6f,c.y,r*1.2f,r*.94f},2,gold);
    DrawLineEx({c.x-r*.41f,c.y},{c.x-r*.41f,c.y-r*.45f},2,gold);
    DrawRing({c.x,c.y-r*.42f},r*.36f,r*.49f,180,360,14,gold);
    if(!open)DrawLineEx({c.x+r*.41f,c.y-r*.45f},{c.x+r*.41f,c.y},2,gold);
}
}
bool TitleScreen::OnRealmPage() const {return page_>=Page::Modes;}
bool TitleScreen::PlaysOrigin() const {return !loadingSaved_&&recipe_.mode!=Mode::Creative;}
Rectangle TitleScreen::RealmBox(float x,float y,float w,float h) const{return {Width()*x,Height()*y,Width()*w,Height()*h};}
Rectangle TitleScreen::ChartBounds() const{return RealmBox(0,.075f,1,.925f);}
Rectangle TitleScreen::ModeCard(int i) const{float t=std::clamp((modeAge_-(i==1?0:.15f))/.47f,0.f,1.f);
    float slide=(1-t)*(1-t)*(1-t);
    return RealmBox(.066f+i*.293f,.228f-slide*.17f-(hoveredMode_==i?.009f:0),.276f,.575f);}
void TitleScreen::WorldParagraph(const char* text,Rectangle r,float size,Color color) const{
    std::istringstream words(Tr(text));std::string line,word;float y=r.y;
    while(words>>word){std::string next=line.empty()?word:line+" "+word;
        if(!line.empty()&&MeasureTextEx(font_,next.c_str(),size,.3f).x>r.width){DrawTextEx(font_,line.c_str(),{r.x,y},size,.3f,color);line=word;y+=size*1.22f;}
        else line=std::move(next);}
    if(!line.empty())DrawTextEx(font_,line.c_str(),{r.x,y},size,.3f,color);
}
void TitleScreen::OpenRealms(bool load){
    worldError_.clear();worldFocus_=0;worldOffset_=0;info_=-1;
    if(load){worlds_=VoxelWorld::List(profilePath_.parent_path()/"worlds");Enter(Page::Load);}
    else{Enter(Page::Modes);recipe_={};seedText_.clear();advanced_=false;}
}
void TitleScreen::WorldCharacter(int c){
    if(worldFocus_!=0&&!(advanced_&&worldFocus_==2))return;
    bool seed=worldFocus_==2;if(c<32||c==127||(seed&&(c<'0'||c>'9')&&!(c=='-'&&(seedText_.empty()||replaceWorldText_))))return;
    auto& value=seed?seedText_:recipe_.name;
    if(replaceWorldText_){value.clear();replaceWorldText_=false;}
    if(AppendUiCharacter(value,c,seed?20:32))worldError_.clear();
}
void TitleScreen::StartRealm(){
    worldError_.clear();auto first=recipe_.name.find_first_not_of(' '),last=recipe_.name.find_last_not_of(' ');
    if(first==std::string::npos){worldError_="Enter a world name.";worldFocus_=0;return;}recipe_.name=recipe_.name.substr(first,last-first+1);
    if(!seedText_.empty()){try{size_t used=0;recipe_.seed=std::stoll(seedText_,&used);if(used!=seedText_.size())throw std::invalid_argument("seed");}
        catch(const std::exception&){worldError_="Enter a signed 64-bit seed.";worldFocus_=2;return;}}else recipe_.seed=newSeed();
    auto dir=profilePath_.parent_path()/"worlds";std::error_code ec;std::filesystem::create_directories(dir,ec);
    if(ec){worldError_="Could not save this world.";return;}
    auto stamp=std::chrono::system_clock::now().time_since_epoch().count();
    do {realmFile_=dir/(std::to_string(stamp++)+".realm");}while(std::filesystem::exists(realmFile_,ec)&&!ec);
    realmView_.SetHorizonStorage(realmFile_);
    orbit_=0;progress_=0;loadingSaved_=false;Enter(Page::WorldLoading);
}
void TitleScreen::UpdateRealm(float delta,bool click,Vector2 mouse){
    bool enter=Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER),back=Pressed(KEY_ESCAPE);
    int down=int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP)),right=int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT));
    auto hit=[&](Rectangle r){return click&&CheckCollisionPointRec(mouse,r);};
    if(page_==Page::Dying || page_==Page::Arrival){
        float dt=std::clamp(delta,0.f,.15f);passage_+=dt;
        if(page_==Page::Dying){
            if(soulJourney_){
                if(passage_>=genesis::SoulJourney){motion_.Respawn(*realm_);returningSoul_=true;BeginArrival();}
            }else{
                realmView_.StepDeath(scene_,*realm_,dt,passage_);
                if(passage_>=genesis::SoulRise){
                    if(IsCursorHidden())EnableCursor();
                    if(enter||hit(rebirthButton(Width(),Height()))){soulJourney_=true;passage_=0;DisableCursor();}
                }
            }
        }else{
            realmView_.RestTraveler(scene_,*realm_,dt);
            if(passage_>=genesis::Arrival){returningSoul_=false;ReturnToGame();TraceLog(LOG_INFO,"PASSAGE: player control restored");}
        }
        return;
    }
    if(page_==Page::Map){
        const auto chart=ChartBounds();
        auto pressed=[&](MapTool tool){return hit(chartButton(tool,Width(),Height()));};
        if(back||controls_.GameInput(Controls::WorldMap)||pressed(MapTool::Close)){ReturnToGame();return;}
        if(pressed(MapTool::Pack)||controls_.GameInput(Controls::Inventory)){
            OpenPack();return;
        }
        if(pressed(MapTool::Roster)||IsKeyPressed(KEY_P)){mapRoster_=!mapRoster_;return;}
        if(pressed(MapTool::Center)||IsKeyPressed(KEY_HOME)){mapFocus_=MapPlayerFocus();mapDragging_=false;if(InOrbitalChart())mapZoom_=5;return;}
        const bool inside=CheckCollisionPointRec(mouse,chart);
        int wheel=inside?int(GetMouseWheelMove()):0;
        int zoom=int(IsKeyPressed(KEY_MINUS)||pressed(MapTool::Minus))-int(IsKeyPressed(KEY_EQUAL)||pressed(MapTool::Plus))-wheel;
        float before=realmView_.MapSpan(*realm_,mapZoom_);
        if(zoom<0||realmView_.MapSpan(*realm_,mapZoom_+1)>before+.05f)mapZoom_=std::clamp(mapZoom_+zoom,0,18);
        float span=realmView_.MapSpan(*realm_,mapZoom_),pixel=span/chart.width;
        if(wheel){
            float spanDelta=(before-span)/chart.width;
            mapFocus_.x+=(mouse.x-chart.x-chart.width*.5f)*spanDelta;
            mapFocus_.y+=(mouse.y-chart.y-chart.height*.5f)*spanDelta;
        }
        if(click&&inside&&!zoom){mapDragging_=true;mapGrab_=mouse;mapOrigin_=mapFocus_;}
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT)||zoom)mapDragging_=false;
        if(mapDragging_){
            mapFocus_.x=mapOrigin_.x+(mapGrab_.x-mouse.x)*pixel;
            mapFocus_.y=mapOrigin_.y+(mapGrab_.y-mouse.y)*pixel;
        }
        const float limit=InOrbitalChart()?3.f*eaturm::planets.back().radius*eaturm::orbitUnit:8388500.f;
        mapFocus_.x=std::clamp(mapFocus_.x+right*48*pixel,-limit,limit);
        mapFocus_.y=std::clamp(mapFocus_.y+down*48*pixel,-limit,limit);
        return;
    }
    if(page_==Page::Inventory){
        UpdatePack(mouse);return;
    }
    if(page_==Page::Playing){
        if(dragonWheel_){dragonWheelAge_+=delta;WalkRealm(delta);if(page_==Page::Playing)UpdateDragonWheel(mouse);return;}
        if(dragonTargeting_&&Pressed(KEY_ESCAPE)){dragonTargeting_=0;return;}
        chatVisible_=std::max(0.f,chatVisible_-delta);
        if(UpdateChat()){if(chatOpen_)WalkRealm(delta);return;}
        if(controls_.GameInput(Controls::Pause)){EnableCursor();worldFocus_=0;Enter(Page::Pause);}
        else if(realm_->player.forging){WalkRealm(delta);}
        else if(controls_.GameInput(Controls::WorldMap)){EnableCursor();mapFocus_=InOrbitalChart()?Vector2{}:MapPlayerFocus();mapZoom_=1;
            auto chart=ChartBounds();
            const float overview=InOrbitalChart()?2.15f*eaturm::planets.back().radius*eaturm::orbitUnit*std::max(1.f,chart.width/chart.height*.78f):
                std::min(realmView_.MapSpan(*realm_,18)*.70f,3.f*Chunk*graphics_.viewDistance);
            while(mapZoom_<18&&realmView_.MapSpan(*realm_,mapZoom_)<overview)++mapZoom_;
            Enter(Page::Map);}
        else if(controls_.GameInput(Controls::Inventory)){OpenPack();}
        else WalkRealm(delta);
        return;
    }
    if(page_==Page::Pause){
        if(down)worldFocus_=(worldFocus_+down+3)%3;
        if(back||hit(RealmBox(.35f,.375f,.30f,.075f))||(enter&&!worldFocus_)){ReturnToGame();return;}
        if(hit(RealmBox(.35f,.48f,.30f,.075f))||(enter&&worldFocus_==1)){Enter(Page::Settings);return;}
        if(hit(RealmBox(.35f,.585f,.30f,.075f))||(enter&&worldFocus_==2)){
            if(!realm_->Save(realmFile_)){worldError_="Could not save this world.";return;}
            realmView_.Reset();realm_.reset();scene_.SetAppearance(savedLook_);Back();
        }return;
    }
    if(page_==Page::WorldLoading){
        float dt=std::clamp(delta,0.f,.15f);
        if(realmRead_.valid()&&!FinishRealmRead()){orbit_+=dt;return;}
        if(!realm_){
            realmView_.Initialize(scene_.LeafBlock(),scene_.Plants(),scene_.TreeParts(),scene_.Torches(),scene_.Cacti(),scene_.Desert());
            realmView_.Reset();
            realm_=std::make_unique<VoxelWorld>(recipe_);
        }
        if(!realm_->Ready())realm_->GenerateRows(5);
        int remaining=2*Grid*Grid;if(realm_->Ready())remaining=realmView_.Build(*realm_,4);
        float terrain=realm_->Ready()?.25f+.75f*(1-remaining/float(2*Grid*Grid)):.25f*realm_->Rows()/Side;
        progress_=int(terrain*100+.001f);
        if(!PlaysOrigin()||progress_==100){
            float previous=orbit_;orbit_+=dt;
            if(PlaysOrigin()){
                for(int i=0;i<3;++i){
                    float cue=genesis::LineStart(i);
                    if(previous<=cue&&orbit_>cue)audio_.Narrate(i);
                }
            }
        }
        if(progress_==100&&worldError_.empty()){
            if(PlaysOrigin()&&orbit_<genesis::Finish())return;
            if(loadingSaved_&&orbit_<.85f)return;
            if(!loadingSaved_&&!realm_->Save(realmFile_)){worldError_="Could not save this world.";return;}
            EnterRealm();
        }else if(!worldError_.empty()&&enter)worldError_.clear();
        if(!worldError_.empty()&&back){realmView_.Reset();realm_.reset();OpenRealms(false);}
        return;
    }
    if(page_==Page::Modes){
        modeAge_+=delta;hoveredMode_=-1;
        for(int i=0;i<3;++i)if((i==1||modeAge_>=.15f)&&mouse.y>=Height()*.196f&&CheckCollisionPointRec(mouse,ModeCard(i)))hoveredMode_=i;
        auto movement=GetMouseDelta();if(hoveredMode_>=0&&(movement.x||movement.y))worldFocus_=hoveredMode_;
        if(back||hit(RealmBox(.768f,.867f,.163f,.065f))){Back();return;}
        if(right||down){hoveredMode_=-1;worldFocus_=(worldFocus_+right+down+3)%3;info_=-1;}
        if(Pressed(KEY_TAB))info_=info_==worldFocus_?-1:worldFocus_;
        for(int i=0;i<3;++i){if(i!=1&&modeAge_<.15f)continue;auto r=ModeCard(i);Rectangle inf{r.x+r.width-Height()*.061f,r.y+Height()*.014f,Height()*.048f,Height()*.048f};
            if(CheckCollisionPointRec(mouse,inf)){info_=i;if(click){worldFocus_=i;return;}}
            else if(info_==i&&(GetMouseDelta().x||GetMouseDelta().y))info_=-1;
            if(hit(r)&&mouse.y>=Height()*.196f){worldFocus_=i;enter=true;}}
        if(enter){recipe_.mode=Mode(worldFocus_);worldFocus_=0;replaceWorldText_=true;info_=-1;worldError_.clear();Enter(Page::Setup);}return;
    }
    if(page_==Page::Load){UpdateGallery(delta,mouse,click,enter,back,right,down);return;}
    if(createFade_>=0){createFade_+=delta;if(createFade_>=.40f){createFade_=-1;StartRealm();}return;}
    if(back||hit(RealmBox(.768f,.867f,.163f,.065f))){worldFocus_=int(recipe_.mode);Enter(Page::Modes);return;}
    auto focus=[&](int index){worldFocus_=index;replaceWorldText_=true;};
    std::vector<int> fields=advanced_?std::vector<int>{0,1,2,3,4,5}:std::vector<int>{0,1,5};
    if(Pressed(KEY_TAB)||down){auto it=std::find(fields.begin(),fields.end(),worldFocus_);int i=int(it-fields.begin());focus(fields[(i+(down<0?-1:1)+int(fields.size()))%fields.size()]);}
    if(hit(RealmBox(.415f,.24f,.49f,.075f)))focus(0);
    if((enter&&worldFocus_==1)||hit(RealmBox(.415f,.34f,.49f,.067f))){advanced_=!advanced_;focus(1);return;}
    if(advanced_){
        if(hit(RealmBox(.415f,.442f,.49f,.070f)))focus(2);
        for(int i=0;i<2;++i){
            auto box=RealmBox(.415f,.53f+i*.081f,.49f,.067f);
            bool clicked=hit(box);
            if(!clicked&&!((right||enter)&&worldFocus_==3+i))continue;
            float part=(mouse.x-box.x)/box.width;
            int step=(clicked?(part>=.49f&&part<.60f):right<0)?-1:1;
            if(i)recipe_.plants=(recipe_.plants+step+3)%3;
            else{
                constexpr int count=int(std::size(terrainNames));
                recipe_.terrain=TerrainPreset((int(recipe_.terrain)+step+count)%count);
            }
            focus(3+i);return;
        }
    }
    if(worldFocus_==0||worldFocus_==2){
        auto& value=worldFocus_==0?recipe_.name:seedText_;
        for(int c=GetCharPressed();c;c=GetCharPressed())WorldCharacter(c);
        if(IsKeyDown(KEY_LEFT_CONTROL)&&IsKeyPressed(KEY_V))for(auto p=GetClipboardText();p&&*p;){int n=0;int c=GetCodepointNext(p,&n);if(c<32)break;WorldCharacter(c);p+=n;}
        if(IsKeyDown(KEY_LEFT_CONTROL)&&IsKeyPressed(KEY_A))replaceWorldText_=true;
        if((IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE))&&!value.empty()){
            if(replaceWorldText_)value.clear();else{auto i=value.size()-1;while(i&&(static_cast<unsigned char>(value[i])&192)==128)--i;value.resize(i);}replaceWorldText_=false;}
    }
    if((enter&&(worldFocus_==0||worldFocus_==2||worldFocus_==5))||hit(RealmBox(.415f,.73f,.49f,.078f)))createFade_=0;
}

void TitleScreen::DrawRealmUI(){
    float w=Width(),h=Height();
    auto label=[&](const char* s,float x,float y,float size,Color c){Label(s,x*w,y*h,h*size,c,.4f);};
    auto button=[&](Rectangle rect,const char* s,bool active){
        DrawRectangleRec(rect,active?Color{73,62,45,255}:panel);DrawRectangleLinesEx(rect,active?2.f:1.f,active?gold:Color{87,99,95,255});
        float size=h*.029f;const char* txt=Tr(s);auto m=MeasureTextEx(font_,txt,size,.4f);
        DrawTextEx(font_,txt,{rect.x+(rect.width-m.x)*.5f,rect.y+(rect.height-size)*.5f},size,.4f,ivory);
    };
    auto illustration=[&](int i,Rectangle dest){
        float sw=modeArt_.width/3.f,sh=float(modeArt_.height);Rectangle src{i*sw,0,sw,sh};
        float ar=dest.width/dest.height;if(sw/sh>ar){src.width=sh*ar;src.x+=(sw-src.width)*.5f;}else{src.height=sw/ar;src.y=(sh-src.height)*.52f;}
        DrawTexturePro(modeArt_,src,dest,{},0,WHITE);
    };
    if(page_==Page::Dying){
        if(!soulJourney_&&passage_>=genesis::SoulRise){
            float alpha=std::clamp((passage_-genesis::SoulRise)*3.f,0.f,1.f);
            DrawRectangleGradientV(0,int(h*.54f),int(w),int(h*.46f)+1,BLANK,Fade(BLACK,.82f*alpha));
            const char* message=Tr(deathMessages[int(realm_->player.deathCause)]);
            const float size=h*.043f;
            DrawTextEx(font_,message,{(w-MeasureTextEx(font_,message,size,.4f).x)*.5f,h*.69f},size,.4f,Fade(ivory,alpha));
            auto rect=rebirthButton(w,h);button(rect,"Respawn",CheckCollisionPointRec(GetMousePosition(),rect));
        }
        return;
    }
    if(page_==Page::Arrival){
        float t=std::clamp(passage_/1.52f,0.f,1.f);float r=.5f*std::hypot(w,h);
        float feather=std::max(35.f,r*.17f),inner=(r+2*feather)*t*t*(3-2*t)-feather;
        if(t<1){
            // Per-vertex alpha interpolates across the entire annulus without visible band edges.
            Vector2 center{w*.5f,h*.5f};float outer=inner+feather;
            if(outer<r+3)DrawRing(center,std::max(0.f,outer),r+12,0,360,160,BLACK);
            rlBegin(RL_TRIANGLES);
            for(int band=0;band<8;++band){
                auto vertex=[&](float a,float f){float radius=std::max(0.f,inner+feather*f);
                    rlColor4ub(0,0,0,(unsigned char)(255*f*f*(3-2*f)));rlVertex2f(center.x+radius*std::cos(a),center.y+radius*std::sin(a));};
                float f=band/8.f,g=(band+1)/8.f;
                for(int i=0;i<128;++i){float a=i*2*PI/128,b=(i+1)*2*PI/128;
                    vertex(a,f);vertex(b,g);vertex(a,g);vertex(a,f);vertex(b,f);vertex(b,g);}
            }
            rlEnd();
        }
        return;
    }
    if(page_==Page::Map){
        auto chart=ChartBounds();
        const float span=realmView_.MapSpan(*realm_,mapZoom_);
        const bool space=InOrbitalChart();
        if(space)DrawOrbitalMap(chart,mapFocus_,span,false);
        else{
            realmView_.DrawMapBackdrop({0,0,w,h});
            realmView_.DrawMap(*realm_,chart,mapFocus_,span);
        }
        const Color navy{24,39,54,243},card{24,37,53,235},edge{102,124,135,155},paper{227,232,225,255};
        auto viewport=graphics_.Viewport();auto p=GetMousePosition();Vector2 mouse{p.x-viewport.x,p.y-viewport.y};
        auto text=[&](const char* s,float x,float y,float size,Color col){DrawTextEx(nameFont_,s,{x,y},size,0.35f,col);};
        auto keycap=[&](const char* key,float x,float y,float fs){
            float width=MeasureTextEx(nameFont_,key,fs,.35f).x+fs*.9f;
            DrawRectangleRec({x,y,width,fs*1.52f},{51,70,88,242});text(key,x+fs*.45f,y+fs*.22f,fs,paper);return width;
        };
        DrawRectangleRec({0,0,w,h*.074f},navy);DrawLineEx({0,h*.074f},{w,h*.074f},1.4f,edge);
        for(auto id:{MapTool::Pack,MapTool::Atlas,MapTool::Roster,MapTool::Center,MapTool::Plus,MapTool::Minus,MapTool::Close}){
            auto r=chartButton(id,w,h);bool over=CheckCollisionPointRec(mouse,r);bool tab=int(id)<3;
            if(over||(!tab&&id!=MapTool::Close))DrawRectangleRec(r,over?Color{54,73,87,250}:card);
            if(id==MapTool::Center)DrawRectangleLinesEx(r,1,edge);
            float my=r.y+r.height*.52f;
            chartIcon(id,{tab||id==MapTool::Center?r.x+r.height*.48f:r.x+r.width*.5f,my},r.height*(tab?.16f:.21f),id==MapTool::Atlas?gold:paper);
            if(tab||id==MapTool::Center){
                const char* labels[]={"Inventory",space?"Space map":"World map","Travelers"};
                const char* title=Tr(tab?labels[int(id)]:"My location");float fs=h*.018f;
                if(tab)fs=std::min(fs,(r.width-r.height*.79f-h*.052f)/std::max(1.f,MeasureTextEx(nameFont_,title,1,.0f).x));
                text(title,r.x+r.height*.83f,my-fs*.51f,fs,id==MapTool::Atlas?gold:paper);
                if(tab)keycap(int(id)==0?"E":int(id)==1?"M":"P",r.x+r.width-h*.038f,my-h*.010f,h*.013f);
            }
            if(id==MapTool::Atlas){DrawRectangleRec({r.x,r.y+r.height-2,r.width,2},gold);
                DrawTriangle({r.x+r.width*.5f-4,r.height-3},{r.x+r.width*.5f+4,r.height-3},{r.x+r.width*.5f,r.height-7},gold);}
        }
        auto close=chartButton(MapTool::Close,w,h);float fs=h*.022f;
        float nw=MeasureTextEx(nameFont_,recipe_.name.c_str(),fs,.35f).x;fs*=std::min(1.f,w*.27f/std::max(1.f,nw));
        text(recipe_.name.c_str(),close.x-h*.022f-MeasureTextEx(nameFont_,recipe_.name.c_str(),fs,.35f).x,h*.023f,fs,paper);
        Rectangle climate{w*.795f,h*.18f,w*.18f,h*.089f};
        DrawRectangleRec(climate,card);DrawRectangleLinesEx(climate,1,edge);
        DrawClimate(climate);
        if(mapRoster_){
            Rectangle r{w*.025f,h*.116f,w*.203f,h*.09f};DrawRectangleRec(r,card);DrawRectangleLinesEx(r,1,edge);
            text(Tr("Travelers"),r.x+h*.017f,r.y+h*.010f,h*.016f,dim);
            text("1",r.x+r.width-h*.029f,r.y+h*.010f,h*.016f,dim);
            DrawLineEx({r.x+8,r.y+r.height*.45f},{r.x+r.width-8,r.y+r.height*.45f},1,Fade(edge,.48f));
            DrawCircleV({r.x+h*.021f,r.y+r.height*.71f},h*.004f,{148,201,137,255});
            text(name_.c_str(),r.x+h*.038f,r.y+r.height*.58f,h*.019f,paper);
        }
        DrawRectangleGradientV(0,int(h*.90f),int(w),int(h*.10f)+1,BLANK,{13,24,32,190});
        float x=w*.025f,y=h*.947f,base=h*.017f;
        x+=keycap("ESC",x,y,base)+h*.011f;text(Tr("Back"),x,y+base*.25f,base,paper);
        text(Tr("Drag to pan  •  Scroll to zoom  •  Home to center"),w*.22f,y+base*.25f,base,paper);
        float units=std::pow(2.f,std::floor(std::log2(span*.071f))),bar=units*chart.width/span;
        float end=w*.971f,by=h*.971f;DrawLineEx({end-bar,by},{end,by},1.5f,paper);
        for(float tick:{end-bar,end})DrawLineEx({tick,by-4},{tick,by+1},1.5f,paper);
        text(space?TextFormat("%.0f km",units*.001f):TextFormat("%d m",int(units)),end-bar,by-h*.028f,base,paper);
        text(space?TextFormat("Y %.1f km",realm_->player.y*.001f):TextFormat("X %d    Z %d",int(std::floor(mapFocus_.x)),int(std::floor(mapFocus_.y))),w*.70f,y+base*.25f,base,paper);

        return;
    }
    if(page_==Page::Inventory){DrawPack();return;}
    if(page_==Page::Playing||page_==Page::Pause){
        
        if(page_==Page::Pause){DrawRectangleRec({0,0,w,h},{9,16,21,184});auto card=RealmBox(.295f,.18f,.41f,.55f);PanelSurface(card);
            label("Game menu",.35f,.211f,.057f,ivory);label(recipe_.name.c_str(),.35f,.295f,.030f,gold);
            button(RealmBox(.35f,.375f,.30f,.075f),"Resume",worldFocus_==0);
            button(RealmBox(.35f,.48f,.30f,.075f),"Settings",worldFocus_==1);button(RealmBox(.35f,.585f,.30f,.075f),"Save and return to title",worldFocus_==2);
        }else{
            if(chatOpen_){DrawChat();return;}
            float low=std::clamp((40-realm_->player.health)/40.f,0.f,1.f);
            float beat=.5f+.5f*std::cos(heartbeat_*(4.f+low*4.f));
            float strength=std::min(.9f,damage_*.64f+low*(.15f+.49f*beat*beat));
            if(strength>.001f)realmView_.DrawWounds(w,h,strength);
            if(dragonWheel_)DrawDragonWheel();
            else{
                DrawHotbar();DrawForgeMeter();DrawMountPanel();DrawTravelNotices();DrawChat();
                if(dragonTargeting_)PackText("Aim at a creature and click to attack",PackRect(360,401,560,38),22,ivory,true);
            }
        }
        if(!worldError_.empty())label(worldError_.c_str(),.35f,.685f,.024f,gold);return;
    }
    if(page_==Page::WorldLoading){
        Rectangle bounds{0,0,w,h};
        if(creativeLandscape_.id){
            float sw=float(creativeLandscape_.width),sh=float(creativeLandscape_.height);
            float scale=std::max(w/sw,h/sh);
            Rectangle crop{(sw-w/scale)*.5f,(sh-h/scale)*.5f,w/scale,h/scale};
            DrawTexturePro(creativeLandscape_,crop,bounds,{},0,WHITE);
        }else illustration(1,bounds);
        DrawRectangleGradientV(0,int(h*.68f),int(w),int(h*.32f)+1,BLANK,{10,17,20,215});
        if(PlaysOrigin()&&orbit_>0&&orbit_<genesis::Finish()){
            DrawRectangleRec(bounds,Fade(BLACK,.45f));
            int verse=orbit_>=genesis::LineStart(2)?2:orbit_>=genesis::LineStart(1)?1:0;
            float local=orbit_-genesis::LineStart(verse);float duration=genesis::Readings[verse];
            float alpha=std::min({1.f,local*5.f,(duration-local)*4.f});
            const char* caption=Tr(verses[verse]);float size=h*.029f;
            float maxWidth=std::min(w*.83f,h*1.49f);
            std::vector<std::string> lines;std::istringstream words(caption);std::string line,word;
            while(words>>word){std::string next=line.empty()?word:line+" "+word;
                if(!line.empty()&&MeasureTextEx(nameFont_,next.c_str(),size,.12f).x>maxWidth){lines.push_back(line);line=word;}
                else line=std::move(next);}
            if(!line.empty())lines.push_back(line);
            int remaining=int(local*62);
            float y=h*.54f-float(lines.size())*size*1.32f;
            auto subtitle=[&](Font font,const std::string& value,float px,float x,float top,Color tint){
                DrawTextEx(font,value.c_str(),{x+1,top+2},px,.12f,Fade(BLACK,alpha));
                DrawTextEx(font,value.c_str(),{x,top},px,.12f,Fade(tint,alpha));
            };
            const char* speaker=Tr("Keeper of the Last Bell");float titleSize=h*.025f;
            subtitle(font_,speaker,titleSize,(w-MeasureTextEx(font_,speaker,titleSize,.12f).x)*.5f,y-titleSize*1.6f,gold);
            for(const auto& row:lines){
                float left=(w-MeasureTextEx(nameFont_,row.c_str(),size,.12f).x)*.5f;
                const char* end=row.c_str();while(*end&&remaining>0){int n=0;GetCodepointNext(end,&n);end+=n;--remaining;}
                subtitle(nameFont_,row.substr(0,size_t(end-row.c_str())),size,left,y,ivory);y+=size*1.32f;
            }
            return;
        }
        if(realmRead_.valid()){
            auto track=RealmBox(.065f,.949f,.87f,.003f);
            DrawRectangleRec(track,{77,84,88,155});
            float phase=.5f-.5f*std::cos(orbit_*2.4f);
            DrawRectangleRec({track.x+phase*track.width*.76f,track.y,track.width*.24f,track.height},gold);
            label(recipe_.name.c_str(),.065f,.85f,.038f,ivory);
            label("Returning to the valley",.065f,.903f,.025f,ivory);
            return;
        }
        auto bar=RealmBox(.065f,.949f,.87f,.003f);DrawRectangleRec(bar,{77,84,88,155});DrawRectangleRec({bar.x,bar.y,bar.width*progress_/100,bar.height},gold);
        if(worldError_.empty())label(recipe_.name.c_str(),.065f,.85f,.038f,ivory);
        const char* stage=loadingSaved_?"Returning to the valley":"Generating terrain";
        label(stage,.065f,.903f,.025f,ivory);label(TextFormat("%d%%",progress_),.89f,.905f,.023f,gold);
        if(!worldError_.empty())label(worldError_.c_str(),.13f,.84f,.025f,gold);return;
    }
    DrawRectangleGradientV(0,0,int(w),int(h),{25,37,43,255},{13,21,25,255});
    DrawLineEx({w*.066f,h*.19f},{w*.932f,h*.19f},1,{87,91,81,255});
    label(page_==Page::Load?"Saved worlds":page_==Page::Modes?"Choose a game mode":"Create world",.066f,.071f,.074f,ivory);
    button(RealmBox(.768f,.867f,.163f,.065f),page_==Page::Setup?"Back":"Back to title",false);
    if(page_==Page::Modes){
        auto view=graphics_.Viewport();BeginScissorMode(int(view.x),int(view.y+h*.196f),int(w),int(h*.635f));
        for(int i=0;i<3;++i){
            if(i!=1&&modeAge_<.15f)continue;
            auto c=ModeCard(i);bool active=i==worldFocus_;if(active)DrawRectangleRec({c.x-3,c.y-3,c.width+6,c.height+6},Fade(accent(i),.5f));DrawRectangleRec(c,panel);auto image=c;image.height*=.73f;illustration(i,image);
            DrawRectangleGradientV(int(image.x),int(image.y+image.height*.68f),int(image.width),int(image.height*.32f),BLANK,{13,23,26,180});
            DrawRectangleLinesEx(c,active?2.f:1.f,active?accent(i):Color{83,96,93,255});
            float radius=h*.026f;Vector2 badge{c.x+h*.047f,image.y+image.height+h*.047f};
            modeIcon(i,badge,radius,accent(i));Label(modes[i],badge.x+h*.046f,badge.y-h*.025f,h*.040f,ivory,.4f);
            Label(taglines[i],c.x+h*.029f,c.y+c.height-h*.057f,h*.026f,dim,.4f);
            Vector2 inf{c.x+c.width-h*.036f,c.y+h*.038f};DrawCircleV(inf,h*.021f,{16,27,32,230});DrawCircleLinesV(inf,h*.021f,accent(i));
            DrawTextEx(nameFont_,"i",{inf.x-h*.004f,inf.y-h*.015f},h*.026f,0,ivory);
        }
        EndScissorMode();BeginScissorMode(int(view.x),int(view.y),int(w),int(h));
        if(info_>=0){
            auto card=ModeCard(info_);Rectangle bubble{card.x+h*.014f,card.y+h*.071f,card.width-h*.028f,h*.205f};
            DrawRectangleRec(bubble,{13,22,27,249});DrawRectangleLinesEx(bubble,1,accent(info_));
            WorldParagraph(details[info_],{bubble.x+h*.016f,bubble.y+h*.016f,bubble.width-h*.032f,bubble.height},h*.023f,ivory);
        }
        label("Tab  /  Mode info",.067f,.887f,.025f,dim);return;
    }
    if(page_==Page::Load){
        DrawGallery();
    }else{
        int i=int(recipe_.mode);auto poster=RealmBox(.066f,.227f,.288f,.58f);illustration(i,poster);DrawRectangleLinesEx(poster,1,accent(i));
        DrawRectangleGradientV(int(poster.x),int(poster.y+poster.height*.64f),int(poster.width),int(poster.height*.36f),BLANK,{11,18,22,245});
        Label(modes[i],poster.x+h*.032f,poster.y+poster.height-h*.082f,h*.052f,ivory,.4f);
        auto field=[&](Rectangle box,const char* title,const std::string& value,int id){
            bool active=worldFocus_==id;DrawRectangleRec(box,panel);DrawRectangleLinesEx(box,active?2.f:1.f,active?gold:Color{82,98,96,255});
            Label(title,box.x+h*.018f,box.y+h*.006f,h*.021f,dim,.3f);
            const char* txt=value.empty()?Tr(id==0?"Type a world name":"Random"):value.c_str();float size=h*.030f;
            float len=MeasureTextEx(nameFont_,txt,size,.3f).x;if(len>box.width-h*.05f)size*=(box.width-h*.05f)/len;
            DrawTextEx(nameFont_,txt,{box.x+h*.018f,box.y+box.height*.46f},size,.3f,value.empty()?dim:ivory);
        };
        field(RealmBox(.415f,.24f,.49f,.075f),"World name",recipe_.name,0);
        auto lock=RealmBox(.415f,.34f,.49f,.067f);button(lock,"Advanced settings",worldFocus_==1);lockIcon({lock.x+h*.034f,lock.y+lock.height*.47f},h*.015f,advanced_);
        if(advanced_){field(RealmBox(.415f,.442f,.49f,.07f),"World seed",seedText_,2);
            for(int j=0;j<2;++j){auto box=RealmBox(.415f,.53f+j*.081f,.49f,.067f);DrawRectangleRec(box,panel);DrawRectangleLinesEx(box,1,worldFocus_==3+j?gold:dim);
                Label(j?"Vegetation":"Terrain",box.x+h*.017f,box.y+h*.015f,h*.029f,ivory,.3f);
                const char* value=Tr(j?densityNames[recipe_.plants]:terrainNames[int(recipe_.terrain)]);
                float size=h*.027f,span=MeasureTextEx(font_,value,size,.3f).x;
                DrawTextEx(font_,value,{box.x+box.width*.748f-span*.5f,box.y+(box.height-size)*.5f},size,.3f,gold);
                for(int sign:{-1,1}){
                    float tip=box.x+box.width*(sign<0?.535f:.962f),cy=box.y+box.height*.5f,arm=box.height*.115f;
                    DrawLineEx({tip-sign*arm,cy-arm},{tip,cy},2,gold);
                    DrawLineEx({tip,cy},{tip-sign*arm,cy+arm},2,gold);
                }
            }
        }else WorldParagraph(details[i],RealmBox(.415f,.48f,.48f,.20f),h*.032f,dim);
        button(RealmBox(.415f,.73f,.49f,.078f),"Create world",true);
    }
    if(!worldError_.empty())label(worldError_.c_str(),.415f,.817f,.028f,gold);
    if(page_==Page::Setup&&createFade_>=0)DrawRectangleRec({0,0,w,h},Fade(BLACK,std::clamp(createFade_/.40f,0.f,1.f)));
}
