#include "ui/TitleScreen.h"
#include "core/UiText.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace {
constexpr Color cream{240,230,209,255},gold{217,179,119,255},quiet{183,194,187,255};
constexpr int perPage=6;
constexpr const char* fieldNames[]={"Character name","Age","Gender"};

size_t nextCharacter(const std::string& text,size_t pos) {
    if(pos==text.size()) return pos;
    int bytes=0;
    GetCodepointNext(text.c_str()+pos,&bytes);
    return std::min(pos+bytes,text.size());
}
size_t previousCharacter(const std::string& text,size_t pos) {
    if(pos==0) return 0;
    --pos;
    while(pos && (static_cast<unsigned char>(text[pos])&0xc0)==0x80) --pos;
    return pos;
}
constexpr float textSpacing=.35f;
float fitText(Font font,const std::string& text,float size,float width) {
    float measured=MeasureTextEx(font,text.c_str(),size,textSpacing).x;
    return measured>width?size*width/measured:size;
}
float insertionX(Font font,const std::string& text,size_t pos,float size) {
    if(pos==0) return 0;
    return MeasureTextEx(font,text.substr(0,pos).c_str(),size,textSpacing).x+(pos<text.size()?textSpacing:0);
}
Rectangle entryContent(Rectangle box) {
    box.x+=10;box.width-=22;
    return box;
}
}
Rectangle TitleScreen::BackButton() const {
    float h=Height(),w=std::min(Width()*.23f,h*.32f);
    return {Width()-h*.033f-w,h*.893f,w,h*.064f};
}
void TitleScreen::DrawBackButton(bool focused) const {
    EditorButton(BackButton(),page_==Page::Settings&&realm_?"Back to pause menu":"Back to title",focused);
}
Rectangle TitleScreen::ProfileBox(float x,float y,float w,float h) const {
    return {Width()*(.052f+x*.44f),Height()*y,Width()*w*.44f,Height()*h};
}
Rectangle TitleScreen::ProfileEntry(int field) const {
    return ProfileBox(0,.263f+.15f*field,1,.072f);
}
Rectangle TitleScreen::ProfileGenderButton(int index) const {
    auto row=ProfileEntry(2);
    float gap=Height()*.016f;
    row.width=(row.width-gap)*.5f;
    row.x+=index*(row.width+gap);
    return row;
}
Rectangle TitleScreen::SkinSlot(int index) const {
    return ProfileBox((index%3)/3.f,.391f+(index/3)*.202f,1.f/3.f-.012f,.165f);
}
void TitleScreen::OpenProfile() {
    editingDetails_=false;profileError_.clear();galleryCursor_=library_.active;
    galleryPage_=galleryCursor_/perPage;
    Enter(Page::Profile);
}
bool TitleScreen::CommitLibrary(CharacterLibrary next) {
    const bool female=next.IsFemale();
    for(auto& skin:next.skins) skin.female=female;
    if(!next.Save(libraryPath_)) return false;
    library_=std::move(next);name_=library_.name;
    outfitSaved_=!library_.skins.empty();
    if(outfitSaved_) {
        savedLook_=library_.skins[library_.active];
        scene_.SetAppearance(savedLook_);
        if(!savedLook_.Save(outfitPath_)) TraceLog(LOG_WARNING,"PROFILE: could not update legacy appearance copy");
    }
    // Existing tools can still read the legacy files. The library is authoritative.
    auto temp=profilePath_;temp+=".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out<<name_<<'\n';out.close();
    std::error_code ec;
    if(out) std::filesystem::rename(temp,profilePath_,ec);
    if(!out || ec) TraceLog(LOG_WARNING,"PROFILE: could not update legacy name copy");
    return true;
}
void TitleScreen::ApplySkin(int i) {
    if(i<0 || i>=static_cast<int>(library_.skins.size())) return;
    galleryCursor_=i;
    if(i==library_.active) return;
    auto next=library_;next.active=i;
    if(!CommitLibrary(std::move(next))) profileError_="Could not apply this skin.";
    else profileError_.clear();
}
void TitleScreen::BeginDetails() {
    details_={name_,library_.age};
    detailGender_=library_.GenderOption();
    editingDetails_=true;FocusDetail(0);profileError_.clear();
}
void TitleScreen::FocusDetail(int field) {
    detailField_=field;
    replaceDetail_=field<2 && !details_[field].empty();
    detailCursor_=field<2?details_[field].size():0;
    detailBlinkStart_=elapsed_;
}
void TitleScreen::DetailCharacter(int code) {
    if(!editingDetails_ || detailField_>=2) return;
    bool valid=detailField_==1 ? code>='0' && code<='9' :
        UiCodepoint(code);
    if(!valid) return;
    auto& field=details_[detailField_];
    if((replaceDetail_ || detailCursor_==0) && code==' ') return;
    std::string prefix=replaceDetail_?std::string{}:field.substr(0,detailCursor_);
    const auto tail=replaceDetail_?std::string{}:field.substr(detailCursor_);
    if(prefix.empty() && code>=0x300 && code<=0x36f) return;
    if(!AppendUiCharacter(prefix,code,(detailField_==1?3:24)-GetCodepointCount(tail.c_str()))) return;
    detailCursor_=prefix.size();field=prefix+tail;
    replaceDetail_=false;detailBlinkStart_=elapsed_;
    profileError_.clear();
}
void TitleScreen::UpdateProfile(bool click,Vector2 mouse) {
    bool enter=Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
    auto hit=[&](Rectangle r){return click && CheckCollisionPointRec(mouse,r);};
    if(editingDetails_) {
        if(Pressed(KEY_ESCAPE) || hit(ProfileBox(0,.779f,.35f,.063f))) {
            editingDetails_=false;profileError_.clear();return;
        }
        if(Pressed(KEY_TAB)) FocusDetail((detailField_+(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?2:1))%3);
        for(int i=0;i<2;++i) {
            if(hit(ProfileGenderButton(i))) {FocusDetail(2);detailGender_=i;}
            auto box=ProfileEntry(i);
            if(!hit(box)) continue;
            FocusDetail(i);
            replaceDetail_=false;
            box=entryContent(box);
            const auto& text=details_[i];
            float size=fitText(nameFont_,text,Height()*.032f,box.width),left=0;
            detailCursor_=0;
            while(detailCursor_<text.size()) {
                size_t next=nextCharacter(text,detailCursor_);
                float right=insertionX(nameFont_,text,next,size);
                if(mouse.x<box.x+(left+right)*.5f) break;
                detailCursor_=next;left=right;
            }
        }
        if(detailField_==2) {
            if(Pressed(KEY_LEFT)) detailGender_=0;
            if(Pressed(KEY_RIGHT)) detailGender_=1;
        } else {
            auto& field=details_[detailField_];
            const bool ctrl=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL);
            if(ctrl && IsKeyPressed(KEY_A)) FocusDetail(detailField_);
            const bool left=Pressed(KEY_LEFT)||IsKeyPressedRepeat(KEY_LEFT);
            const bool right=Pressed(KEY_RIGHT)||IsKeyPressedRepeat(KEY_RIGHT);
            if(left || right || IsKeyPressed(KEY_HOME) || IsKeyPressed(KEY_END)) {
                if(IsKeyPressed(KEY_HOME) || (left && replaceDetail_)) detailCursor_=0;
                else if(IsKeyPressed(KEY_END) || (right && replaceDetail_)) detailCursor_=field.size();
                else detailCursor_=left?previousCharacter(field,detailCursor_):nextCharacter(field,detailCursor_);
                replaceDetail_=false;detailBlinkStart_=elapsed_;
            }
            if(ctrl && IsKeyPressed(KEY_V)) {
                const char* p=GetClipboardText();
                while(p && *p) {int n=0;int c=GetCodepointNext(p,&n);DetailCharacter(c);p+=n;}
            }
            const bool back=IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE);
            if(back || IsKeyPressed(KEY_DELETE) || IsKeyPressedRepeat(KEY_DELETE)) {
                size_t begin=replaceDetail_?0:back?previousCharacter(field,detailCursor_):detailCursor_;
                size_t end=replaceDetail_?field.size():back?detailCursor_:nextCharacter(field,detailCursor_);
                field.erase(begin,end-begin);detailCursor_=begin;
                replaceDetail_=false;detailBlinkStart_=elapsed_;
            }
        }
        for(int c=GetCharPressed();c;c=GetCharPressed()) DetailCharacter(c);
        if(enter || hit(ProfileBox(.38f,.779f,.62f,.063f))) {
            auto values=details_;
            for(auto& s:values) {auto end=s.find_last_not_of(' ');s.resize(end==std::string::npos?0:end+1);}
            if(values[0].empty()) {profileError_="Enter a character name.";FocusDetail(0);return;}
            auto next=library_;next.name=values[0];next.age=values[1];
            if(detailGender_>=0) next.gender=detailGender_?"Female":"Male";
            if(!CommitLibrary(std::move(next))) {profileError_="Could not save profile.";return;}
            editingDetails_=false;profileError_.clear();
        }
        return;
    }
    if(Pressed(KEY_ESCAPE)||IsKeyPressed(KEY_BACKSPACE)||hit(BackButton())) {Back();return;}
    if(Pressed(KEY_I)||hit(ProfileBox(.68f,.172f,.32f,.052f))) {BeginDetails();return;}
    if(!scene_.CanDress()) return;
    if(mouse.x>Width()*.55f && mouse.y<Height()*.85f && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        scene_.TurnPreview(GetMouseDelta().x*.45f);
    if(Pressed(KEY_Q)) scene_.TurnPreview(-30);
    if(Pressed(KEY_R)) scene_.TurnPreview(30);
    if(Pressed(KEY_N)||hit(ProfileBox(0,.832f,.53f,.064f))) {OpenDressing(Page::Profile,false,true);return;}
    if(!library_.skins.empty() && (Pressed(KEY_E)||hit(ProfileBox(.56f,.832f,.44f,.064f)))) {OpenDressing(Page::Profile,false);return;}
    const int count=static_cast<int>(library_.skins.size());
    if(!count) return;
    int pages=(count+perPage-1)/perPage;
    int turn=int(hit(ProfileBox(.89f,.326f,.105f,.045f)))-int(hit(ProfileBox(.68f,.326f,.105f,.045f)));
    if(CheckCollisionPointRec(mouse,ProfileBox(0,.38f,1,.43f))) {
        float wheel=GetMouseWheelMove();
        turn+=int(wheel<0)-int(wheel>0);
    }
    if(turn) {galleryPage_=std::clamp(galleryPage_+turn,0,pages-1);galleryCursor_=galleryPage_*perPage;}
    int move=int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT))+
        3*(int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP)));
    if(move) {galleryCursor_=std::clamp(galleryCursor_+move,0,count-1);galleryPage_=galleryCursor_/perPage;}
    for(int i=0;i<perPage && galleryPage_*perPage+i<count;++i) {
        auto area=SkinSlot(i);area.height+=Height()*.028f;
        if(hit(area)) {ApplySkin(galleryPage_*perPage+i);return;}
    }
    if(enter) ApplySkin(galleryCursor_);
}
void TitleScreen::DrawProfile() {
    float h=Height();
    auto card=ProfileBox(-.046f,.050f,1.092f,.895f);
    DrawRectangleRec(card,{19,27,30,246});DrawRectangleLinesEx(card,1,Fade(gold,.48f));
    auto line=[&](float y){auto b=ProfileBox(0,y,1,0);DrawLineEx({b.x,b.y},{b.x+b.width,b.y},1,Fade(gold,.38f));};
    auto label=[&](const char* s,float x,float y,float size,Color c) {
        auto p=ProfileBox(x,y,0,0);Label(s,p.x,p.y,h*size,c,.4f);
    };
    auto userText=[&](const std::string& s,Rectangle r,float fs,Color c) {
        fs=fitText(nameFont_,s,fs,r.width);
        DrawTextEx(nameFont_,s.c_str(),{r.x,r.y+(r.height-fs)*.5f},fs,textSpacing,c);
    };
    label(editingDetails_?"Edit profile":"Player profile",0,.075f,.058f,cream);
    line(.149f);
    if(editingDetails_) {
        for(int i=0;i<2;++i) {
            float y=.263f+.15f*i;label(fieldNames[i],0,y-.048f,.026f,gold);
            auto box=ProfileEntry(i);
            DrawRectangleRec(box,{12,20,23,255});DrawRectangleLinesEx(box,i==detailField_?2.f:1.f,i==detailField_?gold:quiet);
            box=entryContent(box);
            const auto& text=details_[i];
            const bool active=i==detailField_;
            const float size=fitText(nameFont_,text,h*.032f,box.width);
            const float baseline=box.y+(box.height-size)*.5f;
            if(active && replaceDetail_)
                DrawRectangleRec({box.x,baseline-1,insertionX(nameFont_,text,text.size(),size),size+2},{68,78,77,255});
            if(!active && text.empty()) userText(Tr(i?"Optional":"Character name"),box,size,quiet);
            else DrawTextEx(nameFont_,text.c_str(),{box.x,baseline},size,textSpacing,cream);
            if(active && std::fmod(elapsed_-detailBlinkStart_,1.f)<.6f) {
                float x=box.x+insertionX(nameFont_,text,detailCursor_,size);
                DrawRectangleRec({std::round(x),baseline-1,2,size+2},gold);
            }
        }
        label(fieldNames[2],0,.515f,.026f,gold);
        for(int i=0;i<2;++i) DrawGenderButton(ProfileGenderButton(i),i,detailGender_==i);
        if(detailField_==2) {
            auto row=ProfileEntry(2);
            DrawRectangleLinesEx({row.x-3,row.y-3,row.width+6,row.height+6},1,gold);
        }
        EditorButton(ProfileBox(0,.779f,.35f,.063f),"Cancel");
        EditorButton(ProfileBox(.38f,.779f,.62f,.063f),"Save profile",true);
    } else {
        userText(name_,ProfileBox(0,.159f,.64f,.07f),h*.043f,cream);
        EditorButton(ProfileBox(.68f,.172f,.32f,.052f),"Update info");
        for(int i=0;i<2;++i) {
            float x=.5f*i;
            label(i?"Gender":"Age",x,.236f,.019f,gold);
            auto& value=i?library_.gender:library_.age;
            userText(value.empty()?Tr("Unspecified"):(i && (value=="Male" || value=="Female")?Tr(value.c_str()):value),ProfileBox(x,.256f,.48f,.042f),h*.027f,quiet);
        }
        line(.312f);
        label("Saved skins",0,.327f,.037f,cream);
        const int count=static_cast<int>(library_.skins.size()),pages=(count+perPage-1)/perPage;
        if(pages>1) {
            EditorButton(ProfileBox(.68f,.326f,.105f,.045f),"<");EditorButton(ProfileBox(.89f,.326f,.105f,.045f),">");
            label(TextFormat("%d/%d",galleryPage_+1,pages),.792f,.336f,.018f,quiet);
        }
        if(scene_.CanDress()) {
            for(int i=0;i<perPage && galleryPage_*perPage+i<count;++i) {
                int index=galleryPage_*perPage+i;auto box=SkinSlot(i);
                bool active=index==library_.active;
                DrawModelSlot(box,i,active);
                if(index==galleryCursor_ && !active) DrawRectangleLinesEx(box,2,quiet);
                auto caption=TextFormat(Tr(active?"Skin %02d  /  Active":"Skin %02d"),index+1);
                Label(caption,box.x+2,box.y+box.height+2,std::min(h*.020f,box.width*.108f),active?gold:quiet,.2f);
            }
            EditorButton(ProfileBox(0,.832f,.53f,.064f),"+ Create skin",true);
            if(count) EditorButton(ProfileBox(.56f,.832f,.44f,.064f),"Edit active skin");
        } else label("The current model pack supplies your character.",0,.41f,.024f,quiet);
        DrawBackButton(false);
    }
    if(!profileError_.empty()) label(profileError_.c_str(),0,.907f,.021f,gold);
}
