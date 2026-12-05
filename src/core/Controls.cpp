#include "core/Controls.h"
#include <algorithm>
#include <cmath>
#include <bit>
#include <fstream>

const std::array<InputAction,Controls::Count> Controls::Defaults{{
    {KEY_UP,1,"Navigate up"},{KEY_DOWN,3,"Navigate down"},{KEY_LEFT,4,"Navigate left"},{KEY_RIGHT,2,"Navigate right"},
    {KEY_ENTER,7,"Confirm"},{KEY_ESCAPE,6,"Go back"},{KEY_TAB,10,"Next tab"},{KEY_SPACE,8,"Preview motion"},
    {KEY_Q,9,"Turn left"},{KEY_R,12,"Turn right"},{KEY_E,5,"Edit appearance"},{KEY_P,15,"Open profile"},
    {KEY_N,0,"Create skin"},{KEY_I,0,"Update info"},{KEY_C,0,"Custom color"},{KEY_L,0,"Cape artwork"},
    {KEY_Z,0,"Previous color"},{KEY_X,0,"Next color"},{KEY_F2,0,"Rename character"},
    {KEY_W,1,"Move forward"},{KEY_S,3,"Move backward"},{KEY_A,4,"Strafe left"},{KEY_D,2,"Strafe right"},
    {KEY_SPACE,7,"Jump / ascend"},{KEY_LEFT_SHIFT,8,"Sneak / descend"},{KEY_LEFT_CONTROL,16,"Sprint"},
    {MouseBase+MOUSE_BUTTON_LEFT,11,"Attack / break / strike hammer"},{MouseBase+MOUSE_BUTTON_RIGHT,12,"Use / place / leave forging"},{KEY_R,5,"Interact / mount or dismount"},
    {WheelDown,9,"Next hotbar slot"},{KEY_ESCAPE,15,"Pause world"},{KEY_E,13,"Inventory"},{KEY_F5,17,"Change perspective"},{KEY_V,0,"Orbit camera"},{KEY_M,0,"World map"},{KEY_Q,0,"Drop item"},{KEY_T,0,"Open chat"},{WheelUp,0,"Previous hotbar slot"}
}};
namespace {
bool allowedKey(int key) {
    return (key>=KEY_LEFT_SHIFT && key<=KEY_RIGHT_SUPER) || (key>=KEY_SPACE && key<=KEY_GRAVE) || (key>=KEY_ESCAPE && key<=KEY_END && key!=KEY_BACKSPACE) ||
        (key>=KEY_F1 && key<=KEY_F12 && key!=KEY_F9) || (key>=KEY_KP_0 && key<=KEY_KP_EQUAL && key!=KEY_KP_ENTER);
}
int modifier(int key){
    using C=Controls;
    switch(key){
    case KEY_LEFT_SHIFT:case KEY_RIGHT_SHIFT:return C::Shift;
    case KEY_LEFT_CONTROL:case KEY_RIGHT_CONTROL:return C::Ctrl;
    case KEY_LEFT_ALT:case KEY_RIGHT_ALT:return C::Alt;
    case KEY_LEFT_SUPER:case KEY_RIGHT_SUPER:return C::Super;
    default:return 0;
    }
}
int modifiersDown(){
    int down=0;
    for(int key=KEY_LEFT_SHIFT;key<=KEY_RIGHT_SUPER;++key)
        if(IsKeyDown(key))down|=modifier(key);
    return down;
}
bool validGesture(int code){
    int key=code&Controls::PrimaryMask,mods=code&~Controls::PrimaryMask;
    if(mods&~(Controls::Shift|Controls::Ctrl|Controls::Alt|Controls::Super))return false;
    if(mods&modifier(key))return false;
    return allowedKey(key)||(key>=Controls::MouseBase&&key<=Controls::MouseBase+MOUSE_BUTTON_BACK)||
           key==Controls::WheelUp||key==Controls::WheelDown;
}
bool activePrimary(int key,bool held){
    if(key==Controls::WheelUp)return GetMouseWheelMove()>0;
    if(key==Controls::WheelDown)return GetMouseWheelMove()<0;
    if(key>=Controls::MouseBase){
        int button=key-Controls::MouseBase;
        return held?IsMouseButtonDown(button):IsMouseButtonPressed(button);
    }
    return held?IsKeyDown(key):IsKeyPressed(key);
}
std::string primaryName(int v){
    if(v==Controls::WheelUp)return "Wheel up";
    if(v==Controls::WheelDown)return "Wheel down";
    if(v>=Controls::MouseBase){
        constexpr const char* names[]={"Left mouse","Right mouse","Middle mouse","Mouse 4","Mouse 5","Mouse forward","Mouse back"};
        return names[v-Controls::MouseBase];
    }
    if(v>=32 && v<=96 && v!=32) return std::string(1,static_cast<char>(v));
    if(v>=KEY_F1 && v<=KEY_F12) return "F"+std::to_string(v-KEY_F1+1);
    if(v>=KEY_KP_0&&v<=KEY_KP_9)return "Num "+std::to_string(v-KEY_KP_0);
    switch(v) {
        case KEY_KP_ADD:return "Num +";case KEY_KP_SUBTRACT:return "Num -";case KEY_KP_MULTIPLY:return "Num *";
        case KEY_KP_DIVIDE:return "Num /";case KEY_KP_DECIMAL:return "Num .";case KEY_KP_EQUAL:return "Num =";
        case KEY_LEFT_SUPER:return "Super L";case KEY_RIGHT_SUPER:return "Super R";case KEY_INSERT:return "Insert";
        case KEY_LEFT_SHIFT:return "Shift";case KEY_LEFT_CONTROL:return "Ctrl";case KEY_SPACE:return "Space";case KEY_ESCAPE:return "Esc";case KEY_ENTER:return "Enter";case KEY_TAB:return "Tab";
        case KEY_UP:return "Up";case KEY_DOWN:return "Down";case KEY_LEFT:return "Left";case KEY_RIGHT:return "Right";
        case KEY_LEFT_ALT:return "Left Alt";case KEY_RIGHT_ALT:return "Right Alt";case KEY_RIGHT_SHIFT:return "Right Shift";case KEY_RIGHT_CONTROL:return "Right Ctrl";
        case KEY_HOME:return "Home";case KEY_END:return "End";case KEY_PAGE_UP:return "Page Up";case KEY_PAGE_DOWN:return "Page Down";
        case KEY_BACKSPACE:return "Backspace";case KEY_DELETE:return "Delete";default:return "Key "+std::to_string(v);
    }
}
}
Controls::Controls(){Reset(false);Reset(true);}
void Controls::Reset(bool pad) {
    for(int i=0;i<Count;++i) (pad?buttons_:keys_)[i]=pad?Defaults[i].pad:Defaults[i].key;
}
void Controls::ResetGameplay(bool pad){
    for(int i=Forward;i<Count;++i)(pad?buttons_:keys_)[i]=pad?Defaults[i].pad:Defaults[i].key;
}
void Controls::Poll() {
    device_=-1;axisKey_=0;
    for(int i=0;i<4;++i) if(IsGamepadAvailable(i)){device_=i;break;}
    float x=device_<0?0:GetGamepadAxisMovement(device_,GAMEPAD_AXIS_LEFT_X);
    float y=device_<0?0:GetGamepadAxisMovement(device_,GAMEPAD_AXIS_LEFT_Y);
    int dir=0;
    if(std::max(std::abs(x),std::abs(y))>=deadzone*.01f)
        dir=std::abs(x)>std::abs(y)?(x>0?KEY_RIGHT:KEY_LEFT):(y>0?KEY_DOWN:KEY_UP);
    if(dir && (dir!=lastDir_ || GetTime()>=repeatAt_)) {
        axisKey_=dir;repeatAt_=GetTime()+(dir==lastDir_?.17:.40);
    }
    lastDir_=dir;
}
bool Controls::Pressed(int original,bool typing) const {
    for(int i=0;i<Forward;++i) if(Defaults[i].key==original) {
        bool keyboard=(!typing || keys_[i]==original || keys_[i]>=KEY_ESCAPE) && IsKeyPressed(keys_[i]);
        return keyboard || axisKey_==original ||
            (device_>=0 && buttons_[i]>0 && IsGamepadButtonPressed(device_,buttons_[i]));
    }
    return IsKeyPressed(original);
}
bool Controls::GameInput(Gameplay action,bool held) const {
    int button=buttons_[action];
    if(device_>=0&&button>0&&(held?IsGamepadButtonDown(device_,button):IsGamepadButtonPressed(device_,button)))return true;
    int key=keys_[action]&PrimaryMask;
    if(!activePrimary(key,held))return false;
    // A more specific chord claims this primary input. Unrelated modifiers still allow sprinting or sneaking.
    int down=modifiersDown(),best=-1,winner=-1;
    for(int i=Forward;i<Count;++i){
        if((keys_[i]&PrimaryMask)!=key)continue;
        int required=keys_[i]&~PrimaryMask;
        if((down&required)!=required)continue;
        int specificity=std::popcount(unsigned(required));
        if(specificity>best){best=specificity;winner=i;}
    }
    return winner==action;
}
int Controls::CaptureGesture(int& pendingModifier){
    int down=modifiersDown();
    while(int key=GetKeyPressed()){
        if(modifier(key)){pendingModifier=key;continue;}
        pendingModifier=0;
        return key|down;
    }
    for(int button=MOUSE_BUTTON_LEFT;button<=MOUSE_BUTTON_BACK;++button)
        if(IsMouseButtonPressed(button)){pendingModifier=0;return (MouseBase+button)|down;}
    float wheel=GetMouseWheelMove();
    if(wheel!=0){pendingModifier=0;return (wheel>0?WheelUp:WheelDown)|down;}
    if(pendingModifier&&!IsKeyDown(pendingModifier)){
        int key=pendingModifier;
        pendingModifier=0;
        return key|(down&~modifier(key));
    }
    return 0;
}
int Controls::ButtonPressed() const {
    if(device_>=0) for(int i=1;i<=GAMEPAD_BUTTON_RIGHT_THUMB;++i) if(IsGamepadButtonPressed(device_,i)) return i;
    return 0;
}
bool Controls::Bind(int action,int code,bool pad) {
    int primary=code&PrimaryMask;
    if(!pad&&action>=Forward&&(primary==KEY_F3||(primary>=KEY_ONE&&primary<=KEY_NINE)))return false;
    if(action<0 || action>=Count || (pad?(code<1 || code>GAMEPAD_BUTTON_RIGHT_THUMB):!(action<Forward?allowedKey(code):validGesture(code)))) return false;
    auto& map=pad?buttons_:keys_;
    auto first=map.begin()+(action<Forward?0:Forward),last=map.begin()+(action<Forward?Forward:Count);
    auto conflict=std::find(first,last,code);
    if(conflict!=last) std::swap(*conflict,map[action]);else map[action]=code;
    return true;
}
const char* Controls::Device() const {
    const char* name=device_<0?nullptr:GetGamepadName(device_);return name && *name?name:"No controller connected";
}
std::string Controls::Binding(int action,bool pad) const {
    static const char* buttons[]={"Unassigned","D-pad up","D-pad right","D-pad down","D-pad left",
        "Y / Triangle","B / Circle","A / Cross","X / Square","LB / L1","LT / L2","RB / R1","RT / R2",
        "View / Select","Guide","Menu / Start","L3","R3"};
    int v=(pad?buttons_:keys_)[action];if(pad) return buttons[v];
    std::string prefix;
    if(v&Ctrl)prefix+="Ctrl + ";
    if(v&Shift)prefix+="Shift + ";
    if(v&Alt)prefix+="Alt + ";
    if(v&Super)prefix+="Super + ";
    v&=PrimaryMask;
    return prefix+primaryName(v);
}
bool Controls::Save(const std::filesystem::path& path) const {
    std::error_code ec;std::filesystem::create_directories(path.parent_path(),ec);
    auto tmp=path;tmp+=".tmp";std::ofstream out(tmp);
    out<<"ashen input 8\n"<<language<<' '<<deadzone<<'\n';
    for(int i=0;i<Count;++i) out<<keys_[i]<<' '<<buttons_[i]<<'\n';
    out.close();if(!out) return false;std::filesystem::rename(tmp,path,ec);return !ec;
}
bool Controls::Load(const std::filesystem::path& file) {
    Controls parsed;std::ifstream in(file);std::string header;
    if(!std::getline(in,header) || (header!="ashen input 1" && header!="ashen input 2" && header!="ashen input 3" && header!="ashen input 4" && header!="ashen input 5" && header!="ashen input 6" && header!="ashen input 7" && header!="ashen input 8") || !(in>>parsed.language>>parsed.deadzone) ||
       parsed.language<0 || parsed.language>1 || parsed.deadzone<10 || parsed.deadzone>50) return false;
    int stored=header=="ashen input 1"?Forward:header=="ashen input 2"?Inventory:header=="ashen input 3"?Perspective:header=="ashen input 4"?WorldMap:header=="ashen input 5"?DropItem:header=="ashen input 6"?Chat:header=="ashen input 7"?PreviousSlot:Count;
    for(int i=0;i<stored;++i) {
        int k,b;if(!(in>>k>>b) || !(i>=Forward&&header=="ashen input 8"?validGesture(k):allowedKey(k)) || b<0 || b>GAMEPAD_BUTTON_RIGHT_THUMB) return false;
        for(int j=i<Forward?0:Forward;j<i;++j) if(parsed.keys_[j]==k || (b && parsed.buttons_[j]==b)) return false;
        parsed.keys_[i]=k;parsed.buttons_[i]=b;
    }
    if(header=="ashen input 2"){
        if(parsed.keys_[Sprint]==KEY_LEFT_SHIFT&&parsed.keys_[Descend]==KEY_LEFT_CONTROL)std::swap(parsed.keys_[Sprint],parsed.keys_[Descend]);
        auto& keys=parsed.keys_;
        auto start=keys.begin()+Forward,end=keys.begin()+Inventory;
        if(keys[Interact]==KEY_E && std::find(start,end,KEY_R)==end)keys[Interact]=KEY_R;
        for(int candidate:{KEY_E,KEY_I,KEY_B,KEY_U,KEY_O,KEY_P,KEY_H,KEY_K,KEY_J,KEY_N,KEY_Y,KEY_Z,KEY_L,KEY_M,KEY_X,KEY_C})
            if(std::find(start,end,candidate)==end){keys[Inventory]=candidate;break;}
        auto& buttons=parsed.buttons_;
        if(std::find(buttons.begin()+Forward,buttons.begin()+Inventory,13)!=buttons.begin()+Inventory)buttons[Inventory]=0;
    }
    if(stored>=Inventory && stored<=Perspective){
        auto& keys=parsed.keys_;auto start=keys.begin()+Forward;
        if(keys[Material]==KEY_V && std::find(start,keys.begin()+Perspective,KEY_B)==keys.begin()+Perspective)keys[Material]=KEY_B;
        for(int action=Perspective;action<Count;++action){
            int preferred=Defaults[action].key;
            if(std::find(start,keys.begin()+action,preferred)!=keys.begin()+action){
                preferred=KEY_F1;while(preferred==KEY_F9 || std::find(start,keys.begin()+action,preferred)!=keys.begin()+action)++preferred;
            }
            keys[action]=preferred;
            if(std::find(parsed.buttons_.begin()+Forward,parsed.buttons_.begin()+action,Defaults[action].pad)!=parsed.buttons_.begin()+action)parsed.buttons_[action]=0;
        }
    }
    if(stored<=WorldMap){
        auto begin=parsed.keys_.begin()+Forward,end=parsed.keys_.begin()+WorldMap;
        for(int key:{KEY_M,KEY_J,KEY_K,KEY_U,KEY_O,KEY_P,KEY_H,KEY_L,KEY_N,KEY_X,KEY_C,KEY_Y,KEY_Z,KEY_I,KEY_T,KEY_F6})
            if(std::find(begin,end,key)==end){parsed.keys_[WorldMap]=key;break;}
    }
    if(stored<=DropItem){
        auto begin=parsed.keys_.begin()+Forward,end=parsed.keys_.begin()+DropItem;
        int key=KEY_Q;
        if(std::find(begin,end,key)!=end){
            key=KEY_A;while(std::find(begin,end,key)!=end)++key;
        }
        parsed.keys_[DropItem]=key;
    }
    if(stored<=Chat){
        auto first=parsed.keys_.begin()+Forward,last=parsed.keys_.begin()+Chat;
        int key=KEY_T;
        if(std::find(first,last,key)!=last){key=KEY_A;while(std::find(first,last,key)!=last)++key;}
        parsed.keys_[Chat]=key;
    }
    if(header!="ashen input 8"){
        // Older releases always listened to the mouse as well as the legacy F/G/B shortcuts.
        for(auto [action,legacy]:{std::pair{Break,KEY_F},std::pair{Place,KEY_G},std::pair{Material,KEY_B}})
            if(parsed.keys_[action]==legacy)parsed.keys_[action]=Defaults[action].key;
    }
    *this=parsed;return true;
}
