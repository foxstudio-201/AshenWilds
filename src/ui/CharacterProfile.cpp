#include "ui/TitleScreen.h"
#include "core/UiText.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <system_error>

namespace {
constexpr Color paper{241,231,211,255}, gold{210,173,118,255}, quiet{184,190,182,255};
constexpr int nameLimit=24;
}

void TitleScreen::OpenName() {
    returnPage_=page_==Page::Splash ? Page::Main : page_;
    editName_=name_;chosenGender_=library_.gender; nameError_.clear();
    Enter(Page::Name);
}

void TitleScreen::InputCharacter(int code) {
    if(page_==Page::Playing&&chatOpen_){ChatCharacter(code);return;}
    if(page_==Page::Inventory&&catalogue_&&searchFocus_&&UiCodepoint(code)){
        AppendUiCharacter(itemQuery_,code,40);catalogueRow_=0;return;
    }
    if(page_==Page::Setup){WorldCharacter(code);return;}
    if(page_==Page::Profile && editingDetails_) {DetailCharacter(code);return;}
    if(page_==Page::Dressing && editor_!=Editor::None) {EditorCharacter(code);return;}
    if(page_!=Page::Name||!UiCodepoint(code))return;
    if(editName_.empty()&&(code==32||(code>=0x300&&code<=0x36f)))return;
    if(!AppendUiCharacter(editName_,code,nameLimit))return;
    nameError_.clear();
}

void TitleScreen::ConfirmName() {
    const auto last=editName_.find_last_not_of(' ');
    if(last==std::string::npos) {nameError_="Enter a name to continue."; return;}
    std::string chosen=editName_.substr(0,last+1);
    std::error_code ec;
    if(!profilePath_.parent_path().empty()) std::filesystem::create_directories(profilePath_.parent_path(),ec);
    bool first=name_.empty();
    auto next=library_;next.name=chosen;
    if(name_.empty() || returnPage_==Page::Dressing) next.gender=chosenGender_;
    if(ec || !CommitLibrary(std::move(next))) {nameError_="Could not save the name. Please try again.";return;}
    if(first && scene_.CanDress()) {OpenDressing(Page::Main,true); return;}
    Enter(returnPage_);
    if(returnPage_==Page::Character) CharacterTab(characterTab_);
}

void TitleScreen::UpdateName(bool click,Vector2 mouse) {
    if(Pressed(KEY_ESCAPE) && !name_.empty()) {
        Enter(returnPage_);
        if(returnPage_==Page::Character) CharacterTab(characterTab_);
        return;
    }
    if(name_.empty() || returnPage_==Page::Dressing) {
        for(int i=0;i<2;++i) if((click && CheckCollisionPointRec(mouse,GenderButton(i))) || Pressed(i?KEY_RIGHT:KEY_LEFT)) chosenGender_=i?"Female":"Male";
    }
    for(int code=GetCharPressed();code;code=GetCharPressed()) InputCharacter(code);
    if((IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_V)) {
        const char* pasted=GetClipboardText();
        for(const char* c=pasted;c && *c;) {
            int bytes=0; int code=GetCodepointNext(c,&bytes);
            if(code<32) break;
            InputCharacter(code); c+=bytes;
        }
    }
    if((IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE)) && !editName_.empty()) {
        size_t start=editName_.size()-1;
        while(start>0 && (static_cast<unsigned char>(editName_[start])&0xc0)==0x80) --start;
        editName_.resize(start);
    }
    if(Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)||(click && CheckCollisionPointRec(mouse,NameButton()))) ConfirmName();
}
Rectangle TitleScreen::NameButton() const {
    const float h=Height(),w=std::min(Width()*.78f,h*.74f);
    return {(Width()-w)*.5f,h*.677f,w,h*.067f};
}
Rectangle TitleScreen::GenderButton(int index) const {
    auto button=NameButton();float gap=Height()*.014f,w=(button.width-gap)*.5f;
    return {button.x+index*(w+gap),Height()*.548f,w,Height()*.063f};
}
void TitleScreen::DrawGenderButton(Rectangle box,int index,bool selected) const {
    constexpr Color blue{119,192,247,255},pink{247,154,192,255};
    IconButton(box,index?FemaleIcon:MaleIcon,index?"Female":"Male",selected,index?pink:blue);
}
void TitleScreen::DrawName() {
    const float h=Height(), w=Width(),mid=w*.5f;
    DrawRectangleRec({0,0,w,h},{10,17,21,143});
    Rectangle button=NameButton();
    Rectangle card{button.x-.042f*h,h*.223f,button.width+.084f*h,h*.55f};
    PanelSurface(card);
    DrawRectangleLinesEx(card,1,Fade(gold,.65f));
    DrawRectangleRec({mid-h*.070f,card.y, h*.14f,2},gold);
    auto center=[&](const char* text,float y,float size,Color color) {
        text=Tr(text);
        Label(text,mid-MeasureTextEx(font_,text,size,.5f).x*.5f,y,size,color,.5f);
    };
    center((name_.empty() || returnPage_==Page::Dressing)?"Name your character":"Rename character",h*.257f,h*.054f,paper);
    center("Character name",h*.342f,h*.022f,gold);
    Rectangle input{button.x,h*.39f,button.width,h*.071f};
    DrawRectangleRec(input,{11,18,21,251});DrawRectangleLinesEx(input,1,Fade(gold,.48f));
    const char* label=editName_.empty()?Tr("Type a name"):editName_.c_str();
    float size=h*.034f;
    float width=MeasureTextEx(nameFont_,label,size,.3f).x;
    if(width>input.width-24) size*=(input.width-24)/width;
    width=MeasureTextEx(nameFont_,label,size,.3f).x;
    DrawTextEx(nameFont_,label,{mid-width*.5f,input.y+(input.height-size)*.5f},size,.3f,editName_.empty()?quiet:paper);
    if(!editName_.empty() && std::fmod(elapsed_,1.f)<.6f)
        DrawRectangleRec({mid+width*.5f+2,input.y+input.height*.22f,1,input.height*.56f},gold);
    if(name_.empty() || returnPage_==Page::Dressing) {
        center("Gender",h*.501f,h*.022f,gold);
        for(int i=0;i<2;++i) {
            const char* option=i?"Female":"Male";
            DrawGenderButton(GenderButton(i),i,chosenGender_==option);
        }
    }
    if(!nameError_.empty()) center(nameError_.c_str(),h*.625f,h*.020f,{248,181,139,255});
    DrawRectangleRec(button,{100,78,49,255});DrawRectangleLinesEx(button,1,Fade(gold,.75f));
    center((name_.empty() || returnPage_==Page::Dressing)?"Continue":"Save name",button.y+h*.014f,h*.032f,paper);
}
Rectangle TitleScreen::AvatarBounds() const {
    float h=Height(), w=Width();
    const float side=h*.081f,fs=h*.026f;
    float length=std::min(w*.28f,MeasureTextEx(nameFont_,name_.c_str(),fs,.4f).x);
    float width=side+length+h*.046f;
    return {w-width-h*.033f,h*.045f,width,side};
}
void TitleScreen::DrawIdentity() {
    if(name_.empty()) return;
    const float h=Height();
    auto card=AvatarBounds();
    DrawRectangleRec(card,{19,25,27,225});
    DrawRectangleLinesEx(card,1,Fade(gold,.72f));
    auto avatar=scene_.Avatar();
    float s=card.height-6;
    if(avatar.id) DrawTexturePro(avatar,{0,0,static_cast<float>(avatar.width),-static_cast<float>(avatar.height)},
                                 {card.x+3,card.y+3,s,s},{},0,WHITE);
    else DrawTexturePro(seal_,{0,0,float(seal_.width),float(seal_.height)},{card.x+3,card.y+3,s,s},{},0,WHITE);
    float fs=h*.026f;
    auto nameWidth=[&](float scale){return MeasureTextEx(nameFont_,name_.c_str(),scale,.4f).x;};
    float available=card.width-card.height-12;
    if(nameWidth(fs)>available) fs*=available/nameWidth(fs);
    DrawTextEx(nameFont_,name_.c_str(),{card.x+card.height+6,card.y+(card.height-fs)*.5f},fs,.4f,paper);
}
void TitleScreen::DrawNameTag() {
    if(name_.empty()) return;
    float h=Height(),w=Width(),fs=h*.024f;
    auto nameWidth=[&](float scale){return MeasureTextEx(nameFont_,name_.c_str(),scale,.4f).x;};
    Vector2 pos=scene_.LabelPosition();
    float width=nameWidth(fs)+h*.029f;
    Rectangle tag{std::clamp(pos.x-width*.5f,2.f,std::max(2.f,w-width-2)),std::max(3.f,pos.y-h*.039f),width,h*.032f};
    DrawRectangleRec(tag,{18,24,26,195});
    DrawRectangleRec({tag.x+tag.width*.25f,tag.y+tag.height-1,tag.width*.5f,1},Fade(gold,.85f));
    DrawTextEx(nameFont_,name_.c_str(),{tag.x+(tag.width-nameWidth(fs))*.5f,tag.y+(tag.height-fs)*.5f},fs,.4f,paper);
}
