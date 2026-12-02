#include "ui/TitleScreen.h"
#include <algorithm>
#include <fstream>
#include <string_view>

namespace {
constexpr Color paper{240,231,211,255},gold{217,177,115,255},muted{181,191,183,255};
constexpr const char* languages[]={"English","Tiếng Việt"};
constexpr int pageSize=6,pageCount=(Controls::Count+pageSize-1)/pageSize;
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
bool TitleScreen::UpdatePreferences(bool click,Vector2 mouse) {
    auto hit=[&](Rectangle r){return click && CheckCollisionPointRec(mouse,r);};
    if(bindingCapture_>=0) {
        if(IsKeyPressed(KEY_ESCAPE) || hit(BackButton())) {bindingCapture_=-1;prefError_.clear();return true;}
        int code=0;
        if(sub_==2) code=controls_.ButtonPressed();
        else for(int k=32;k<=KEY_KB_MENU && !code;++k) if(IsKeyPressed(k)) code=k;
        if(code && sub_==1 && (code==KEY_F9 || code==KEY_BACKSPACE || code==KEY_KP_ENTER)) {
            prefError_="This key is reserved.";return true;
        }
        if(code && controls_.Bind(bindingCapture_,code,sub_==2)) {SavePreferences();bindingCapture_=-1;}
        return true;
    }
    if(languageOpen_) {
        if(Pressed(KEY_ESCAPE)) {languageOpen_=false;return true;}
        if(Pressed(KEY_UP)||Pressed(KEY_DOWN)) languageCursor_=1-languageCursor_;
        bool choose=Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
        for(int i=0;i<2;++i) if(hit(RowBounds(1+i))) {languageCursor_=i;choose=true;}
        if(choose){controls_.language=languageCursor_;SavePreferences();}
        if(choose || click) languageOpen_=false;
        return true;
    }
    if(sub_==0) {
        if(Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)||hit(RowBounds(0))) {
            languageCursor_=controls_.language;languageOpen_=true;return true;
        }
        return false;
    }
    auto row=RowBounds(0);
    float w=row.width,h=Height();
    auto tool=[&](int n){return Rectangle{row.x+n*w*.247f,h*.834f,w*(n==2?.49f:.23f),h*.053f};};
    int start=inputPage_*pageSize,end=std::min(start+pageSize,Controls::Count),count=end-start;
    const int extra=(sub_==2?1:0);
    int step=int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP));
    int max=count+extra+3; // rows, dead zone, previous/next page, restore
    if(step) selected_=(selected_+step+max)%max;
    auto activate=[&](int id) {
        if(id<count) {bindingCapture_=start+id;prefError_.clear();return;}
        if(extra && id==count) {controls_.deadzone=controls_.deadzone>=50?10:controls_.deadzone+5;SavePreferences();return;}
        id-=count+extra;
        if(id==2){controls_.Reset(sub_==2);SavePreferences();}
        else {inputPage_=(inputPage_+(id==1?1:pageCount-1))%pageCount;selected_=0;}
    };
    for(int i=0;i<count+extra;++i) if(hit(RowBounds(i))) {selected_=i;activate(i);return true;}
    for(int n=0;n<3;++n) if(hit(tool(n))) {selected_=count+extra+n;activate(selected_);return true;}
    if(Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)) {activate(selected_);return true;}
    return step!=0;
}
void TitleScreen::DrawPreferences() {
    auto row=RowBounds(0);float h=Height(),w=row.width;
    if(sub_==0) {
        auto field=row;field.width*=.56f;
        IconButton(field,LanguageIcon,"Language",false);
        Rectangle select{row.x+row.width*.57f,row.y,row.width*.43f,row.height};
        EditorButton(select,TextFormat("%s   v",languages[controls_.language]),true);
        if(languageOpen_) for(int i=0;i<2;++i) {
            auto choice=RowBounds(1+i);choice.x=select.x;choice.width=select.width;
            EditorButton(choice,languages[i],languageCursor_==i);
        }
    } else {
        int start=inputPage_*pageSize,end=std::min(start+pageSize,Controls::Count),count=end-start,extra=sub_==2;
        const char* device=sub_==1?"Keyboard":controls_.Device();
        Label(device,row.x,h*.399f,h*.022f,gold,.3f);
        for(int i=0;i<count;++i) {
            int action=start+i;auto b=controls_.Binding(action,sub_==2);
            Row(RowBounds(i),Controls::Defaults[action].title,bindingCapture_==action?"…":b.c_str(),selected_==i);
        }
        if(extra) Row(RowBounds(count),"Stick dead zone",TextFormat("%d%%",controls_.deadzone),selected_==count);
        for(int i=0;i<3;++i) {
            Rectangle b{row.x+i*w*.247f,h*.834f,w*(i==2?.49f:.23f),h*.053f};
            EditorButton(b,i==0?"<":i==1?TextFormat("%d/%d  >",inputPage_+1,pageCount):"Restore defaults",selected_==count+extra+i);
        }
        if(bindingCapture_>=0) {
            auto b=Rectangle{row.x,h*.49f,w,h*.20f};PanelSurface(b);
            const char* prompt=Tr(sub_==1?"Press a keyboard key":"Press a controller button");
            Label(prompt,b.x+h*.028f,b.y+h*.034f,h*.034f,paper);
            Label("Esc to cancel",b.x+h*.028f,b.y+h*.113f,h*.023f,muted);
        }
    }
    if(!prefError_.empty()) Label(prefError_.c_str(),row.x,h*.888f,h*.021f,gold);
    DrawBackButton(false);
}
