#include "ui/TitleScreen.h"
#include "core/DiscordPresence.h"
#include <algorithm>
#include <fstream>
#include <cmath>
#include <cctype>

namespace {
constexpr Color paper{240,231,211,255},gold{217,177,115,255},muted{181,191,183,255};
constexpr const char* languages[]={"English","Tiếng Việt"};
constexpr const char* tabs[]{"General","World settings","Graphics","Controls"};
constexpr int primaryPages[]{0,5,1,3};
int parentTab(int page){return page==0?0:page==5?1:page<=2?2:3;}
int keyTile(int key){
    constexpr int letters[]{120,159,157,122,87,123,124,125,92,126,127,128,161,160,93,94,85,88,121,89,91,158,86,156,90,155};
    if(key>=KEY_A&&key<=KEY_Z)return letters[key-KEY_A];
    if(key>=KEY_F1&&key<=KEY_F12)return 18+key-KEY_F1;
    if(key>=KEY_ONE&&key<=KEY_NINE)return 51+key-KEY_ONE;
    switch(key){
    case KEY_ZERO:return 60;case KEY_ESCAPE:return 17;case KEY_UP:return 166;case KEY_DOWN:return 168;
    case KEY_RIGHT:return 167;case KEY_LEFT:return 169;
    case KEY_ENTER:return 134;case KEY_BACKSPACE:return 66;case KEY_DELETE:return 191;
    case KEY_TAB:return 189;case KEY_LEFT_CONTROL:case KEY_RIGHT_CONTROL:return 221;
    case KEY_LEFT_ALT:case KEY_RIGHT_ALT:return 187;case KEY_LEFT_SHIFT:case KEY_RIGHT_SHIFT:return 255;
    case KEY_HOME:return 225;case KEY_END:return 193;case KEY_PAGE_UP:return 227;case KEY_PAGE_DOWN:return 229;
    case KEY_INSERT:return 257;case KEY_GRAVE:return 30;case KEY_MINUS:return 64;case KEY_EQUAL:return 63;
    case KEY_SLASH:return 165;case KEY_BACKSLASH:return 99;case KEY_APOSTROPHE:return 129;case KEY_SEMICOLON:return 132;case KEY_COMMA:return 162;case KEY_PERIOD:return 163;case KEY_LEFT_BRACKET:return 95;case KEY_RIGHT_BRACKET:return 96;case KEY_SPACE:return 235;
    default:return -1;
    }
}
int padTile(int code,std::string name){
    constexpr int pad[]{-1,35,36,37,38,7,5,4,6,553,551,554,552,614,616,617,220,288};
    if(code<1||code>=int(std::size(pad)))return -1;
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
    if(name.find("dualsense")!=std::string::npos||name.find("dualshock")!=std::string::npos||
       name.find("playstation")!=std::string::npos||name.find("wireless controller")!=std::string::npos){
        constexpr int sony[]{-1,35,36,37,38,561,563,567,565,619,629,620,630,614,616,617,220,288};
        return sony[code];
    }
    return pad[code];
}
int tileWidth(int tile){
    switch(tile){case 235:return 3;case 66:case 134:case 187:case 189:case 191:case 193:case 221:case 225:case 227:case 229:case 255:case 257:return 2;default:return 1;}
}
Rectangle sliderRail(Rectangle r){return {r.x+r.width*.06f,r.y+r.height*.42f,r.width*.60f,r.height*.16f};}
int sliderAt(Rectangle rail,float x,int low,int high,bool logarithmic=false){
    const float t=std::clamp((x-rail.x)/rail.width,0.f,1.f);
    if(logarithmic)return std::clamp(int(std::lround(low*std::pow(float(high)/low,t))),low,high);
    return low+int(std::lround(t*(high-low)));
}
Rectangle valueBox(Rectangle r){return {r.x+r.width*.61f,r.y,r.width*.39f,r.height};}
Rectangle calibrationRail(float w,float h){return {w*.27f,h*.64f,w*.46f,h*.024f};}
struct SettingsLayout {
    Rectangle list,back,reset,save;
    float tabY;
    float step,heading;
    SettingsLayout(float width,float height,bool sub){
        tabY=height*.094f;
        float w=std::min(width*.88f,height*1.03f);
        list={(width-w)*.5f,height*.172f,w,height*.69f};
        if(sub){list.y+=height*.053f;list.height-=height*.053f;}
        step=height*.058f;heading=height*.067f;
        back={list.x,height*.90f,w*.16f,height*.057f};
        reset={list.x+w*.47f,back.y,w*.28f,back.height};
        save={list.x+w*.77f,back.y,w*.23f,back.height};
    }
    Rectangle tab(int i)const{return {list.x+list.width*i/4,tabY,list.width/4,step};}
    Rectangle subTab(int i)const{return {list.x+list.width*(.26f+i*.24f),list.y-step*.98f,list.width*.24f,step*.78f};}
    Rectangle row(float y)const{return {list.x,list.y+y,list.width,step*.88f};}
    Rectangle rail()const{return {list.x+list.width+step*.15f,list.y,step*.27f,list.height};}
    Rectangle thumb(float total,float scroll)const{
        auto r=rail();float h=r.height*r.height/total;
        return {r.x,r.y+scroll*r.height/total,r.width,h};
    }
};
}
const char* TitleScreen::Tr(const char* text) const {
    if(controls_.language==1) {
        auto found=vietnamese_.find(text);
        if(found!=vietnamese_.end()) return found->second.c_str();
    }
    return text;
}
bool TitleScreen::Pressed(int key) const {
    bool typing=(page_==Page::Setup && (worldFocus_==0 || worldFocus_==2)) || page_==Page::Name || (page_==Page::Profile && editingDetails_ && detailField_<2) ||
        (page_==Page::Dressing && editor_!=Editor::None && textFocus_);
    return controls_.Pressed(key,typing);
}
void TitleScreen::LoadPreferences(bool readSaved) {
    if(!inputPrompts_.id)inputPrompts_=LoadTexture("assets/ui/input/kenney_pixel.png");
    preferencesPath_=profilePath_.parent_path()/"preferences.cfg";
    if(readSaved) controls_.Load(preferencesPath_);
    std::ifstream in("assets/ui/vi.tsv");std::string line;
    while(std::getline(in,line)) {
        size_t sep=line.find('\t');
        if(sep!=std::string::npos) vietnamese_.emplace(line.substr(0,sep),line.substr(sep+1));
    }
}
void TitleScreen::SavePreferences() {
    prefError_=controls_.Save(preferencesPath_)?"":"Could not save preferences.";
}

std::vector<TitleScreen::Option> TitleScreen::SettingsRows() const {
    std::vector<Option> rows;
    using G=GraphicsSettings;
    auto slider=[&](const char* name,int G::*field,int low,int high,const char* unit,const char* section=nullptr){
        const bool distance=std::string_view(unit)==" blocks"||std::string_view(unit)==" chunks";
        rows.push_back({name,std::to_string(graphics_.*field)+(distance?std::string(" ")+Tr(unit+1):unit),Action::Slider,field,high,section,-1,low});
    };
    auto toggle=[&](const char* name,int G::*field,const char* section=nullptr){
        rows.push_back({name,graphics_.*field?"On":"Off",Action::Value,field,2,section});
    };
    if(tab_==5){
        slider("View distance",&G::viewDistance,2,std::max(graphics_.viewDistance,scene_.Hardware().MaxViewChunks())," chunks","Terrain");
        slider("Leaf planes per block",&G::leafDensity,0,100,"%","Vegetation");
        constexpr const char* felling[]{"Single block","Falling tree","Gradual drops"};
        rows.push_back({"Tree felling",felling[graphics_.treeFelling],Action::Value,&G::treeFelling,3});
        slider("Leaf detail radius",&G::leafRadius,0,256," blocks");
        slider("Grass plane density",&G::grassDensity,0,100,"%");
        slider("Branch detail radius",&G::branchRadius,0,256," blocks");
        toggle("Shadows from light sources",&G::localShadows,"Lighting");
        slider("Rain puddle radius",&G::puddleRadius,0,100," blocks","Rain puddles");
        if(!graphics_.puddleRadius)rows.back().value=Tr("Off");
        toggle("Puddle reflections",&G::puddleReflection);
        slider("Reflection sharpness",&G::puddleSharpness,0,100,"%");
        toggle("Storm effects",&G::stormEffects,"Weather effects");
        slider("Storm intensity",&G::stormIntensity,0,100,"%");
        toggle("Tornadoes",&G::tornadoEffects);
        slider("Tornado intensity",&G::tornadoIntensity,0,100,"%");
        toggle("Windborne blocks",&G::debrisEffects);
        slider("Airborne block density",&G::debrisDensity,0,100,"%");
        slider("Block ejection",&G::debrisThrow,0,100,"%");
        toggle("Drifting volumetric mist",&G::floatingMist);
        slider("Mist density",&G::mistDensity,0,100,"%");
        return rows;
    }
    if(tab_==3||tab_==4){
        const bool pad=tab_==4;
        slider(pad?"Stick look sensitivity":"Mouse sensitivity",pad?&G::padSpeed:&G::mouseSpeed,10,250,"%","Look");
        toggle("Invert vertical look",pad?&G::invertPad:&G::invertMouse);
        if(pad)rows.push_back({"Stick dead zone",std::to_string(controls_.deadzone)+"%",Action::Deadzone,nullptr,0,"Controller"});
        for(int index=Controls::Forward;index<Controls::Count;++index){
            int i=index;
            if(index==Controls::Material)i=Controls::PreviousSlot;
            else if(index>Controls::Material)i=index-1;
            const char* section=i==Controls::Forward?"Movement":i==Controls::Break?"Actions":i==Controls::Pause?"Interface":nullptr;
            rows.push_back({Controls::Defaults[i].title,controls_.Binding(i,pad),Action::Binding,nullptr,0,section,i});
        }
        if(!pad){
            rows.push_back({"Select hotbar slot","1 – 9",Action::Info,nullptr,0,"Hotbar"});
        }
        return rows;
    }
    constexpr const char* sections[][3]={{"Window","Camera",nullptr},{"Quality","Lighting","Effects"},{"Image","Sampling","Hardware"}};
    if(tab_==0)rows.push_back({"Language",languages[controls_.language],Action::Language,nullptr,0,"General"});
    if(tab_==0){
        rows.push_back({"Brightness",std::to_string(graphics_.brightness)+"%",Action::Brightness,&G::brightness,100,"Display"});
        slider("Music volume",&G::musicVolume,0,100,"%","Audio");
        slider("Game sound volume",&G::soundVolume,0,100,"%");
        slider("Environment volume",&G::environmentVolume,0,100,"%");
        toggle("Virtual / speaker surround",&G::surround);
        slider("Surround width",&G::surroundWidth,0,100,"%");
        toggle("Headphone directionality",&G::headphoneAudio);
        slider("Ear separation",&G::earStrength,0,100,"%");
        if(DiscordPresence::Available())toggle("Share activity on Discord",&G::discordPresence,"Discord");
    }
    for(int section=0;section<3&&sections[tab_][section];++section){
        auto group=GraphicsOptions(tab_,section);
        group.front().section=sections[tab_][section];
        rows.insert(rows.end(),group.begin(),group.end());
        if(tab_==1&&section==2){
            toggle("Water surface reflections",&G::waterReflection,"Water");
            slider("Water reflection sharpness",&G::waterSharpness,0,100,"%");
        }
    }
    return rows;
}
void TitleScreen::UpdatePreferences(bool click,Vector2 mouse){
    SettingsLayout layout(Width(),Height(),parentTab(tab_)>=2);
    auto hit=[&](Rectangle rect){return click&&CheckCollisionPointRec(mouse,rect);};
    auto changeTab=[&](int tab){
        sliderGrab_=-1;tab_=tab;selected_=0;settingsScroll_=0;settingsGrab_=-1;prefError_.clear();
    };
    if(brightnessOpen_){
        const auto rail=calibrationRail(Width(),Height());
        if(Pressed(KEY_ESCAPE)||Pressed(KEY_ENTER)||hit(layout.back)){brightnessOpen_=false;sliderGrab_=-1;return;}
        if(hit({rail.x,rail.y-rail.height,rail.width,rail.height*3}))sliderGrab_=0;
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))sliderGrab_=-1;
        if(sliderGrab_>=0)graphics_.brightness=sliderAt(rail,mouse.x,0,100);
        else graphics_.brightness=std::clamp(graphics_.brightness+int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT)),0,100);
        return;
    }
    if(bindingCapture_>=0){
        if(IsKeyPressed(KEY_ESCAPE)||hit(layout.back)){bindingCapture_=-1;prefError_.clear();return;}
        int code=tab_==4?controls_.ButtonPressed():Controls::CaptureGesture(captureModifier_);
        if(code){
            if(controls_.Bind(bindingCapture_,code,tab_==4)){
                bindingCapture_=-1;SavePreferences();
            }else prefError_="This key is reserved.";
        }
        return;
    }
    if(Pressed(KEY_ESCAPE)||IsKeyPressed(KEY_BACKSPACE)||hit(layout.back)){Back();return;}
    if(Pressed(KEY_TAB)){
        constexpr int order[]{0,5,1,2,3,4};
        int i=int(std::find(std::begin(order),std::end(order),tab_)-std::begin(order));
        changeTab(order[(i+(IsKeyDown(KEY_LEFT_SHIFT)?5:1))%6]);return;
    }
    for(int i=0;i<4;++i)if(hit(layout.tab(i))){changeTab(primaryPages[i]);return;}
    if(parentTab(tab_)>=2)for(int i=0;i<2;++i)if(hit(layout.subTab(i))){changeTab(primaryPages[parentTab(tab_)]+i);return;}
    auto rows=SettingsRows();
    int count=int(rows.size());
    std::vector<float> tops;
    float total=0;
    for(const auto& row:rows){
        if(row.section)total+=layout.heading;
        tops.push_back(total);total+=layout.step;
    }
    float limit=std::max(0.f,total-layout.list.height);
    settingsScroll_=std::clamp(settingsScroll_,0.f,limit);
    if(limit>0){
        const auto rail=layout.rail(),thumb=layout.thumb(total,settingsScroll_);
        if(hit(rail))settingsGrab_=CheckCollisionPointRec(mouse,thumb)?mouse.y-thumb.y:thumb.height*.5f;
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))settingsGrab_=-1;
        if(settingsGrab_>=0){
            settingsScroll_=std::clamp((mouse.y-rail.y-settingsGrab_)*total/rail.height,0.f,limit);return;
        }
        auto wheel=GetMouseWheelMove();
        if(wheel)settingsScroll_=std::clamp(settingsScroll_-wheel*layout.step*1.7f,0.f,limit);
    }
    if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))sliderGrab_=-1;
    if(sliderGrab_>=0&&sliderGrab_<count){
        const auto& row=rows[sliderGrab_];
        graphics_.*row.member=sliderAt(sliderRail(valueBox(layout.row(tops[sliderGrab_]-settingsScroll_))),mouse.x,row.minimum,row.count,row.member==&GraphicsSettings::viewDistance);return;
    }
    int step=int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP));
    if(step){
        selected_=(selected_+step+count+2)%(count+2);
        if(selected_<count){
            float y=tops[selected_];
            settingsScroll_=std::clamp(settingsScroll_,std::max(0.f,y+layout.step-layout.list.height),std::min(limit,y));
        }
    }
    int dir=int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT));
    bool activate=Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
    if(CheckCollisionPointRec(mouse,layout.list)){
        for(int i=0;i<count;++i)if(hit(layout.row(tops[i]-settingsScroll_))){selected_=i;activate=true;
            if(rows[i].action==Action::Slider&&CheckCollisionPointRec(mouse,valueBox(layout.row(tops[i]-settingsScroll_)))){
                sliderGrab_=i;graphics_.*rows[i].member=sliderAt(sliderRail(valueBox(layout.row(tops[i]-settingsScroll_))),mouse.x,rows[i].minimum,rows[i].count,rows[i].member==&GraphicsSettings::viewDistance);return;
            }
            break;}
    }
    if(hit(layout.reset)){selected_=count;activate=true;}
    if(hit(layout.save)){selected_=count+1;activate=true;}
    if(!activate&&!dir)return;
    if(selected_==count+1&&activate){
        SavePreferences();
        std::ofstream out(graphicsPath_);
        graphics_.Save(out);out.close();
        if(!out)prefError_="Could not save preferences.";
        if(prefError_.empty())Back();
        return;
    }
    if(selected_==count&&activate){
        GraphicsSettings defaults;
        for(const auto& row:rows)if(row.member)graphics_.*row.member=defaults.*row.member;
        if(tab_==3||tab_==4){
            controls_.ResetGameplay(tab_==4);
            if(tab_==4)controls_.deadzone=30;
        }else{
            if(tab_==0){
                controls_.language=0;graphics_.windowWidth=defaults.windowWidth;graphics_.windowHeight=defaults.windowHeight;
                graphics_.vsync=defaults.vsync;graphics_.frameCap=defaults.frameCap;graphics_.borderless=defaults.borderless;graphics_.ApplyDisplay();
            }
        }
        SavePreferences();return;
    }
    if(selected_>=count)return;
    auto& row=rows[selected_];
    if(!dir)dir=(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))?-1:1;
    switch(row.action){
        case Action::Brightness:brightnessOpen_=true;sliderGrab_=-1;break;
        case Action::Slider:graphics_.*row.member=std::clamp(graphics_.*row.member+dir,row.minimum,row.count);break;
        case Action::Binding: if(activate){bindingCapture_=row.binding;captureModifier_=0;prefError_.clear();}break;
        case Action::Language: controls_.language=1-controls_.language;SavePreferences();break;
        case Action::Deadzone: controls_.deadzone=10+(controls_.deadzone-10+45+dir*5)%45;SavePreferences();break;
        default: Change(row,dir);break;
    }
}
void TitleScreen::DrawPreferences(){
    const float w=Width(),h=Height();
    SettingsLayout layout(w,h,parentTab(tab_)>=2);
    auto view=graphics_.Viewport();
    const Vector2 mouse{GetMouseX()-view.x,GetMouseY()-view.y};
    auto text=[&](const char* name,Rectangle r,float size,Color color,bool center=false){
        const auto str=Tr(name);auto dim=MeasureTextEx(font_,str,size,.5f);
        if(dim.x>r.width-8){size*=(r.width-8)/dim.x;dim=MeasureTextEx(font_,str,size,.5f);}
        DrawTextEx(font_,str,{center?r.x+(r.width-dim.x)*.5f:r.x+h*.014f,r.y+(r.height-size)*.5f},size,.5f,color);
    };
    DrawRectangleRec({0,0,w,h},{12,20,24,235});
    DrawRectangleRec({0,0,w,h*.077f},{29,42,51,255});
    const Rectangle logo{h*.024f,h*.016f,h*.225f,h*.083f};
    DrawGameTitle(logo);
    const float headerLeft=std::max(layout.list.x,logo.x+logo.width+h*.016f);
    Rectangle header{headerLeft,0,layout.list.x+layout.list.width-headerLeft,h*.077f};
    text("Settings",header,h*.035f,paper);
    for(int i=0;i<4;++i){
        auto r=layout.tab(i);
        text(tabs[i],r,h*.024f,i==parentTab(tab_)?gold:muted,true);
        if(i==parentTab(tab_))DrawRectangleRec({r.x+r.width*.12f,r.y+r.height-2,r.width*.76f,2},gold);
    }
    if(parentTab(tab_)>=2){
        int base=primaryPages[parentTab(tab_)];
        const char* names[]{"Graphics","Advanced","Keyboard & mouse","Controller"};
        for(int i=0;i<2;++i){
            auto r=layout.subTab(i);
            DrawRectangleRec(r,base+i==tab_?Color{58,70,75,255}:Color{30,42,47,255});
            text(names[base+i-1],r,h*.021f,base+i==tab_?gold:muted,true);
        }
    }
    DrawRectangleRec({layout.list.x,layout.list.y-h*.012f,layout.list.width,1},{68,80,84,255});
    const auto rows=SettingsRows();
    BeginScissorMode(int(view.x+layout.list.x),int(view.y+layout.list.y),int(std::ceil(layout.list.width)),int(std::ceil(layout.list.height)));
    float y=0;
    for(int i=0;i<int(rows.size());++i){
        auto& row=rows[i];
        if(row.section){
            auto heading=layout.row(y-settingsScroll_);heading.height=layout.heading;
            text(row.section,heading,h*.023f,gold);
            y+=layout.heading;
        }
        auto r=layout.row(y-settingsScroll_);y+=layout.step;
        if(r.y+r.height<=layout.list.y||r.y>=layout.list.y+layout.list.height)continue;
        bool active=!row.disabled&&(selected_==i||CheckCollisionPointRec(mouse,r));
        Rectangle value{r.x+r.width*.61f,r.y,r.width*.39f,r.height},name=r;name.width=r.width*.61f-2;
        DrawRectangleRec(name,active?Color{43,57,65,255}:Color{31,44,52,255});
        DrawRectangleRec(value,row.action==Action::Info?Color{33,44,50,255}:active?Color{68,84,94,255}:Color{48,63,75,255});
        text(row.label,name,h*.024f,row.disabled?Color{111,122,127,255}:paper);
        if(row.action==Action::Slider){
            auto rail=sliderRail(value);
            float fill=float(graphics_.*row.member-row.minimum)/(row.count-row.minimum);
            if(row.member==&GraphicsSettings::viewDistance)fill=std::log(float(graphics_.*row.member)/row.minimum)/std::log(float(row.count)/row.minimum);
            DrawRectangleRec(rail,{20,29,33,255});
            DrawRectangleRec({rail.x,rail.y,rail.width*fill,rail.height},gold);
            DrawRectangleRec({rail.x+rail.width*fill-2,rail.y-3,4,rail.height+6},paper);
            text(row.value.c_str(),{value.x+value.width*.68f,value.y,value.width*.32f,value.height},h*.019f,paper,true);
        }else{
            bool drawn=false;
            auto prompt=[&](int tile,int width,float center){
                float unit=std::max(16.f,std::floor(value.height/16.f)*16.f);
                DrawTexturePro(inputPrompts_,{float(tile%34*16),float(tile/34*16),float(width*16),16},
                    {center-unit*width*.5f,value.y+(value.height-unit)*.5f,unit*width,unit},{},0,WHITE);
            };
            if(inputPrompts_.id&&row.action==Action::Binding){
                bool pad=tab_==4;int code=controls_.BindingCode(row.binding,pad);
                float center=value.x+value.width*.5f;
                int key=code&Controls::PrimaryMask;
                int tile=pad?padTile(code,controls_.Device()):keyTile(key);
                if(!pad){
                    if(key==Controls::MouseBase+MOUSE_BUTTON_LEFT)tile=77;
                    if(key==Controls::MouseBase+MOUSE_BUTTON_RIGHT)tile=78;
                    if(key==Controls::MouseBase+MOUSE_BUTTON_MIDDLE)tile=79;
                    if(key==Controls::WheelUp)tile=80;
                    if(key==Controls::WheelDown)tile=81;
                }
                if(tile>=0){
                    std::vector<int> tiles;
                    if(!pad){
                        if(code&Controls::Ctrl)tiles.push_back(keyTile(KEY_LEFT_CONTROL));
                        if(code&Controls::Shift)tiles.push_back(keyTile(KEY_LEFT_SHIFT));
                        if(code&Controls::Alt)tiles.push_back(keyTile(KEY_LEFT_ALT));
                        // Super has no keycap in the atlas. Display the complete binding as text.
                    }
                    tiles.push_back(tile);
                    float unit=std::max(16.f,std::floor(value.height/16.f)*16.f);
                    float span=(tiles.size()-1)*unit*.55f;
                    for(auto t:tiles)span+=tileWidth(t)*unit;
                    if(!(code&Controls::Super)&&span<=value.width-4){
                        float x=center-span*.5f;
                        for(size_t part=0;part<tiles.size();++part){
                            float width=tileWidth(tiles[part])*unit;
                            prompt(tiles[part],tileWidth(tiles[part]),x+width*.5f);
                            x+=width;
                            if(part+1<tiles.size()){
                                text("+",{x,value.y,unit*.55f,value.height},unit*.55f,paper,true);
                                x+=unit*.55f;
                            }
                        }
                        drawn=true;
                    }
                }
            }else if(inputPrompts_.id&&tab_==3&&row.action==Action::Info){
                float center=value.x+value.width*.5f;
                prompt(51,1,center-value.width*.18f);
                text("–",value,h*.024f,paper,true);
                prompt(59,1,center+value.width*.18f);
                drawn=true;
            }
            if(!drawn)text(row.value.c_str(),value,h*.022f,row.disabled?Color{111,122,127,255}:row.action==Action::Info?muted:paper,true);
        }
    }
    EndScissorMode();BeginScissorMode(int(view.x),int(view.y),int(view.width),int(view.height));
    if(y>layout.list.height){
        auto rail=layout.rail();DrawRectangleRec(rail,{24,33,38,255});
        auto thumb=layout.thumb(y,settingsScroll_);thumb.x+=thumb.width*.22f;thumb.width*=.56f;DrawRectangleRec(thumb,gold);
    }
    EditorButton(layout.back,"Back",CheckCollisionPointRec(mouse,layout.back));
    EditorButton(layout.reset,"Restore defaults",selected_==int(rows.size())||CheckCollisionPointRec(mouse,layout.reset));
    EditorButton(layout.save,"Save changes",selected_==int(rows.size())+1||CheckCollisionPointRec(mouse,layout.save));
    if(brightnessOpen_){
        DrawRectangleRec({0,0,w,h},{10,14,17,255});
        text("Brightness",{0,h*.14f,w,h*.07f},h*.044f,paper,true);
        text("Adjust until the darkest emblem is barely visible.",{0,h*.23f,w,h*.06f},h*.023f,muted,true);
        const auto rail=calibrationRail(w,h);float size=h*.18f;
        constexpr float levels[]{15,95,218};
        for(int i=0;i<3;++i){
            const float level=levels[i]/255.f,gain=graphics_.BrightnessGain();
            unsigned char c=static_cast<unsigned char>(255.f*level*gain/(1.f+level*(gain-1.f)));
            Rectangle target{rail.x+rail.width*(i+.5f)/3-size*.5f,h*.37f,size,size};
            DrawTexturePro(seal_,{0,0,float(seal_.width),float(seal_.height)},target,{},0,{c,c,c,255});
        }
        DrawRectangleGradientH(int(rail.x),int(rail.y),int(rail.width),int(rail.height),{18,18,18,255},WHITE);
        DrawRectangleRec({rail.x+rail.width*graphics_.brightness*.01f-2,rail.y-rail.height*.5f,4,rail.height*2},gold);
        text(TextFormat("%d%%",graphics_.brightness),{rail.x,rail.y+rail.height*2,rail.width,h*.05f},h*.026f,paper,true);
        EditorButton(layout.back,"Back",true);
    }else if(bindingCapture_>=0){
        DrawRectangleRec({0,0,w,h},Fade(BLACK,.68f));
        auto dialog=layout.list;dialog.y=h*.40f;dialog.height=h*.20f;PanelSurface(dialog);
        text(tab_==4?"Press a controller button":"Press a key, click or scroll. Hold modifiers for a chord.",{dialog.x,dialog.y,dialog.width,h*.11f},h*.032f,paper,true);
        text(prefError_.empty()?"Esc to cancel":prefError_.c_str(),{dialog.x,dialog.y+h*.10f,dialog.width,h*.075f},h*.023f,gold,true);
    }else if(!prefError_.empty())text(prefError_.c_str(),{layout.list.x,h*.855f,layout.list.width,h*.046f},h*.021f,gold);
}
