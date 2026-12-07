#include "ui/TitleScreen.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr Color paper{241,231,211,255}, brass{219,179,115,255}, dim{176,185,183,255};
constexpr Color panel{19,27,30,242},inset{31,39,42,244};
constexpr const char* categories[]={"Features","Clothing","Accessories"};
constexpr const char* previewClips[]={"Idle","Walk","Run","Jump","SwimBreaststroke"};
constexpr const char* previewNames[]={"Idle","Walk","Run","Jump","Swim"};
const std::vector<Part>& Parts(int tab) {
    static const std::vector<Part> groups[]={{Part::Hair,Part::Face,Part::Eyes,Part::Nose,Part::Ears,Part::Mouth,Part::Brows},
        {Part::Shirt,Part::Trousers,Part::Boots},{Part::Glasses,Part::Cape}};
    return groups[tab];
}
int Cycle(int i,int d,int count){return (i+d+count)%count;}
}
Rectangle TitleScreen::ChestSlider(int side) const {
    return {Width()*.625f,Height()*(.724f+.052f*side),Width()*.26f,Height()*.046f};
}
Rectangle TitleScreen::DressingTab(int tab) const {
    float x=Width()*.044f,w=Width()*.385f;
    return {x+tab*(w/3),Height()*.205f,w/3-2,Height()*.056f};
}
Rectangle TitleScreen::DressingRow(int row) const {
    float h=Height();
    return {Width()*.044f,h*(.303f+row*.070f),Width()*.385f,h*.063f};
}
Rectangle TitleScreen::DyeSwatch(int i) const {
    const float h=Height(),w=DressingRow(0).width;
    const float step=std::min(w/9,h*.055f),size=step*.78f;
    return {DressingRow(0).x+(i%9)*step,h*.674f+(i/9)*step,size,size};
}
Rectangle TitleScreen::DressButton(int i) const {
    float w=Width(),h=Height();
    if(i==0) return {w*.044f+w*.103f,h*.848f,w*.282f,h*.069f};
    if(i==4) return {w*.044f,h*.848f,w*.097f,h*.069f};
    if(i==1) return {w*.61f,h*.862f,h*.062f,h*.053f};
    if(i==2) return {w*.61f+h*.074f,h*.862f,h*.22f,h*.053f};
    return {w*.61f+h*.304f,h*.862f,h*.062f,h*.053f};
}

void TitleScreen::OpenDressing(Page destination,bool first,bool create) {
    newSkin_=create;
    editor_=Editor::None;afterDress_=destination;firstDress_=first;dressTab_=0;dressPart_=0;motionPreview_=0;
    draftLook_=create?Appearance{}:savedLook_;
    draftLook_.female=library_.IsFemale();
    hairPage_=draftLook_[Part::Hair].style/6;dressError_.clear();
    Enter(Page::Dressing);scene_.SetAppearance(draftLook_);
    const auto& clips=scene_.Clips();auto idle=std::find(clips.begin(),clips.end(),"Idle");
    if(idle!=clips.end()) scene_.SelectClip(static_cast<int>(idle-clips.begin()));
}
void TitleScreen::SaveDressing() {
    auto next=library_;
    next.name=name_;
    if(newSkin_ || next.skins.empty()) {
        next.active=static_cast<int>(next.skins.size());
        next.skins.push_back(draftLook_);
    } else next.skins[next.active]=draftLook_;
    if(!CommitLibrary(std::move(next))) {dressError_="Could not save appearance. Try again.";return;}
    galleryPage_=library_.active/6;galleryCursor_=library_.active;
    const auto& clips=scene_.Clips();auto idle=std::find(clips.begin(),clips.end(),"Idle");
    if(idle!=clips.end()) currentClip_=static_cast<int>(idle-clips.begin());
    scene_.SelectClip(currentClip_);Enter(afterDress_);
    if(afterDress_==Page::Character) CharacterTab(0);
    TraceLog(LOG_INFO,"PROFILE: saved appearance");
}
void TitleScreen::UpdateDressing(bool click,Vector2 mouse) {
    if(editor_!=Editor::None) {UpdateEditor(click,mouse);return;}
    if(draftLook_.female && dressTab_==1 && dressPart_==0 && (click || IsMouseButtonDown(MOUSE_BUTTON_LEFT))) {
        for(int side=0;side<2;++side) {
            auto bar=ChestSlider(side);
            if(!CheckCollisionPointRec(mouse,bar)) continue;
            draftLook_.chestSize[side]=std::clamp(.55f+.9f*(mouse.x-bar.x)/bar.width,.55f,1.45f);
            scene_.SetAppearance(draftLook_);
            return;
        }
    }
    if(Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)||(click&&CheckCollisionPointRec(mouse,DressButton(0)))) {
        SaveDressing();return;
    }
    if(Pressed(KEY_ESCAPE) || (click && CheckCollisionPointRec(mouse,DressButton(4)))) {
        if(firstDress_) {returnPage_=Page::Dressing;chosenGender_=library_.gender;editName_=name_;nameError_.clear();Enter(Page::Name);}
        else {scene_.SetAppearance(savedLook_);scene_.SelectClip(currentClip_);Enter(afterDress_);if(afterDress_==Page::Character) CharacterTab(characterTab_);}
        return;
    }
    if(Pressed(KEY_TAB)) {dressTab_=Cycle(dressTab_,IsKeyDown(KEY_LEFT_SHIFT)?-1:1,3);dressPart_=0;}
    for(int i=0;click&&i<3;++i) if(CheckCollisionPointRec(mouse,DressingTab(i))) {dressTab_=i;dressPart_=0;return;}
    const auto& list=Parts(dressTab_);
    int rows=static_cast<int>(list.size());
    int vertical=static_cast<int>(Pressed(KEY_DOWN))-static_cast<int>(Pressed(KEY_UP));
    if(vertical) dressPart_=Cycle(dressPart_,vertical,rows);
    int delta=static_cast<int>(Pressed(KEY_RIGHT))-static_cast<int>(Pressed(KEY_LEFT));
    for(int i=0;click&&i<rows;++i) {
        if(CheckCollisionPointRec(mouse,PartTab(i))) {dressPart_=i;return;}
    }
    auto part=list[dressPart_];auto& choice=draftLook_[part];
    if(part==Part::Cape&&(Pressed(KEY_C)||(click && CheckCollisionPointRec(mouse,EditorBox(0,.784f,.49f,.046f))))) {OpenEditor(Editor::Color,part);return;}
    if(part==Part::Cape && (Pressed(KEY_L)||(click && CheckCollisionPointRec(mouse,EditorBox(.51f,.784f,.49f,.046f))))) {
        OpenEditor(Editor::Print,part);return;
    }
    const auto& menu=OptionsFor(part);const auto& palette=PaletteFor(part);
    bool changed=false;
    const int total=static_cast<int>(menu.styles.size());
    if(part==Part::Hair) {
        int pageStep=int(click && CheckCollisionPointRec(mouse,EditorBox(.89f,.569f,.11f,.039f)))-
                     int(click && CheckCollisionPointRec(mouse,EditorBox(.70f,.569f,.11f,.039f)));
        if(CheckCollisionPointRec(mouse,EditorBox(0,.322f,1,.246f))) {
            float wheel=GetMouseWheelMove();pageStep+=int(wheel<0)-int(wheel>0);
        }
        hairPage_=std::clamp(hairPage_+pageStep,0,(total-1)/6);
    }
    int first=part==Part::Hair?hairPage_*6:0;
    for(int i=first;click && i<std::min(first+6,total);++i) {
        if(CheckCollisionPointRec(mouse,StyleSlot(i))) {choice.style=i;changed=true;break;}
    }
    if(delta) {choice.style=Cycle(choice.style,delta,total);if(part==Part::Hair) hairPage_=choice.style/6;changed=true;}
    int dye=static_cast<int>(Pressed(KEY_X))-static_cast<int>(Pressed(KEY_Z));
    if(part==Part::Cape&&dye) {choice.rgb=-1;choice.dye=Cycle(choice.dye,dye,static_cast<int>(palette.size()));changed=true;}
    for(int i=0;click && part==Part::Cape&&i<static_cast<int>(palette.size());++i) if(CheckCollisionPointRec(mouse,DyeSwatch(i))) {
        choice.rgb=-1;choice.dye=i;changed=true;break;
    }
    if(changed) {dressError_.clear();scene_.SetAppearance(draftLook_);}
    if(Pressed(KEY_Q)||(click && CheckCollisionPointRec(mouse,DressButton(1)))) scene_.TurnPreview(-30);
    if(Pressed(KEY_R)||(click && CheckCollisionPointRec(mouse,DressButton(3)))) scene_.TurnPreview(30);
    if(mouse.x>Width()*.49f && mouse.y<Height()*.83f && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        scene_.TurnPreview(GetMouseDelta().x*.45f);
    if(Pressed(KEY_SPACE)||(click && CheckCollisionPointRec(mouse,DressButton(2)))) {
        const auto& clips=scene_.Clips();
        motionPreview_=Cycle(motionPreview_,1,static_cast<int>(std::size(previewClips)));
        auto found=std::find(clips.begin(),clips.end(),previewClips[motionPreview_]);
        if(found!=clips.end()) scene_.SelectClip(static_cast<int>(found-clips.begin()));
    }
}
void TitleScreen::DrawDressing() {
    const float w=Width(),h=Height(),x=DressingRow(0).x;
    DrawRectangleGradientH(0,0,static_cast<int>(w*.59f),static_cast<int>(h),{9,16,19,200},{9,16,19,0});
    Rectangle card{x-h*.022f,h*.052f,DressingRow(0).width+h*.044f,h*.902f};
    PanelSurface(card);
    DrawRectangleRec({card.x,card.y+h*.016f,2,h*.09f},brass);
    if(editor_!=Editor::None) {DrawEditor();return;}
    Label("Appearance",x,h*.078f,h*.069f,paper,.3f);
    auto byline=MeasureTextEx(nameFont_,name_.c_str(),h*.022f,.2f);
    DrawTextEx(nameFont_,name_.c_str(),{x+DressingRow(0).width-byline.x,h*.147f},h*.022f,.2f,brass);
    DrawRectangleRec({x,h*.18f,DressingRow(0).width,1},Fade(brass,.47f));
    auto center=[&](Rectangle rect,const char* s,float fs,Color c) {
        s=Tr(s);
        auto size=MeasureTextEx(font_,s,fs,.3f);
        Label(s,rect.x+(rect.width-size.x)*.5f,rect.y+(rect.height-fs)*.5f,fs,c,.3f);
    };
    for(int i=0;i<3;++i) {
        auto tab=DressingTab(i);
        const int icons[]={1,4,AccessoriesIcon};
        IconButton(tab,icons[i],categories[i],i==dressTab_);
    }
    const auto& list=Parts(dressTab_);
    for(int i=0;i<static_cast<int>(list.size());++i) {
        auto rect=PartTab(i);
        IconButton(rect,static_cast<int>(list[i]),OptionsFor(list[i]).name,i==dressPart_);
    }
    auto part=list[dressPart_];auto& colors=PaletteFor(part);auto dye=draftLook_[part].dye;
    const auto& menu=OptionsFor(part);
    int first=part==Part::Hair?hairPage_*6:0,total=static_cast<int>(menu.styles.size());
    for(int i=first;i<std::min(first+6,total);++i)
        DrawModelSlot(StyleSlot(i),i-first,i==draftLook_[part].style);
    if(total>6) {
        EditorButton(EditorBox(.70f,.569f,.11f,.039f),"<");
        Label(TextFormat("%d/%d",hairPage_+1,(total+5)/6),x+DressingRow(0).width*.823f,h*.574f,h*.022f,dim);
        EditorButton(EditorBox(.89f,.569f,.11f,.039f),">");
    }
    const char* style=menu.styles[draftLook_[part].style];
    Label(style,x,h*.573f,h*.022f,brass,.3f);
    if(part==Part::Cape){
    Label("Palette",x,h*.612f,h*.034f,paper,.2f);
    const char* current=draftLook_[part].rgb<0?colors[dye].name:TextFormat("#%06X",draftLook_[part].rgb); float fs=h*.023f;current=Tr(current);
    Label(current,x+DressingRow(0).width-MeasureTextEx(font_,current,fs,.4f).x,h*.623f,fs,brass,.4f);
    for(int i=0;i<static_cast<int>(colors.size());++i) {
        auto s=DyeSwatch(i);
        Vector2 pos{s.x+s.width*.5f,s.y+s.height*.5f};
        DrawCircleV(pos,s.width*.49f,i==0 && part==Part::Nose?draftLook_.ColorFor(Part::Face):colors[i].color);
        if(i==dye && draftLook_[part].rgb<0) DrawRing(pos,s.width*.53f,s.width*.61f,0,360,32,brass);
    }
    EditorButton(EditorBox(0,.784f,.49f,.046f),"Custom color");
    }
    if(draftLook_.female && part==Part::Shirt) for(int side=0;side<2;++side) {
        auto bar=ChestSlider(side);
        float value=draftLook_.chestSize[side];
        DrawRectangleRec(bar,panel);
        DrawRectangleRec({bar.x,bar.y+bar.height-3,bar.width*(value-.55f)/.9f,3},brass);
        center(bar,TextFormat("%s   %.0f%%",Tr(side?"Right chest":"Left chest"),value*100),h*.022f,paper);
    }
    if(part==Part::Cape) EditorButton(EditorBox(.51f,.784f,.49f,.046f),"Cape artwork");
    if(!dressError_.empty()) Label(dressError_.c_str(),x,h*.922f,h*.019f,brass);
    EditorButton(DressButton(4),firstDress_?"Back":"Cancel");
    for(int i=0;i<4;++i) {
        auto b=DressButton(i);DrawRectangleRec(b,i==0?Color{107,80,48,255}:panel);
        DrawRectangleLinesEx(b,1,Fade(brass,.70f));
        center(b,i==0?(firstDress_?"Enter the wilds":"Save appearance"):i==1?"<":i==3?">":previewNames[motionPreview_],h*(i==0?.031f:.025f),paper);
    }
    auto previewKey=controls_.Binding(7,false);
    Label(TextFormat(Tr("Drag to turn  /  %s to preview motion"),Tr(previewKey.c_str())),w*.61f,h*.925f,std::min(h*.019f,w*.0114f),paper,.2f);
}

Rectangle TitleScreen::PartTab(int index) const {
    int count=static_cast<int>(Parts(dressTab_).size());
    float cell=DressingRow(0).width/count;
    return {DressingRow(0).x+cell*index,Height()*.271f,cell-3,Height()*.041f};
}
Rectangle TitleScreen::StyleSlot(int i) const {
    float step=DressingRow(0).width/3;
    bool singleRow=OptionsFor(Parts(dressTab_)[dressPart_]).styles.size()<=3;
    return {DressingRow(0).x+step*(i%3),Height()*(.324f+.123f*((i%6)/3)),step-4,Height()*(singleRow?.239f:.116f)};
}
void TitleScreen::DrawModelSlot(Rectangle box,int index,bool active) const {
    DrawRectangleGradientV(int(box.x),int(box.y),int(box.width),int(box.height),
        active?Color{68,70,61,255}:Color{45,59,62,255},Color{23,32,35,255});
    auto tex=thumbnails_.At(index);
    if(tex.id) {
        float scale=std::min((box.width-4)/tex.width,(box.height-4)/tex.height);
        float w=scale*tex.width,h=scale*tex.height;
        DrawTexturePro(tex,{0,0,float(tex.width),-float(tex.height)},
                       {box.x+(box.width-w)/2,box.y+(box.height-h)/2,w,h},{},0,WHITE);
    }
    DrawRectangleLinesEx(box,active?2.f:1.f,active?brass:Color{84,95,94,255});
    if(active) DrawPoly({box.x+9,box.y+9},4,3.5f,0,brass);
}
void TitleScreen::PrepareModelSlots() {
    if(!scene_.CanDress()) return;
    std::vector<Appearance> looks;
    Part focus=Part::Count;
    if(page_==Page::Dressing && editor_==Editor::None) {
        focus=Parts(dressTab_)[dressPart_];
        Appearance candidate=draftLook_;
        if(focus==Part::Face || focus==Part::Eyes || focus==Part::Nose || focus==Part::Ears) candidate[Part::Glasses].style=0;
        if(focus==Part::Ears) candidate[Part::Hair].style=0;
        int first=focus==Part::Hair?hairPage_*6:0;
        for(int i=first;i<std::min(first+6,static_cast<int>(OptionsFor(focus).styles.size()));++i) {
            candidate[focus].style=i;looks.push_back(candidate);
        }
    } else if(page_==Page::Inventory && !catalogue_ && !artifacts_) {
        looks.push_back(WornLook());
    } else if(page_==Page::Profile && !editingDetails_) {
        int start=galleryPage_*6,end=std::min(start+6,static_cast<int>(library_.skins.size()));
        for(int i=start;i<end;++i) looks.push_back(library_.skins[i]);
    }
    thumbnails_.Prepare(looks,focus,profilePath_.parent_path()/"cape-images");
}
