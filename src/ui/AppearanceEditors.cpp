#include "ui/TitleScreen.h"
#include "core/ImageFile.h"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>

namespace {
constexpr Color paper{238,231,213,255},gold{213,173,113,255},muted{174,187,181,255},ink{16,23,26,255},edge{82,84,76,255};
float fraction(float x,float left,float width){return std::clamp((x-left)/width,0.f,1.f);}
std::filesystem::path utfPath(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(),text.end()));
}
int packed(Color c){return (c.r<<16)|(c.g<<8)|c.b;}
std::string hexColor(Color c){return TextFormat("#%06X",packed(c));}
bool parseHex(std::string s,int& rgb) {
    if(s.starts_with('#')) s.erase(0,1);
    if(s.size()==3) s={s[0],s[0],s[1],s[1],s[2],s[2]};
    if(s.size()!=6) return false;
    auto result=std::from_chars(s.data(),s.data()+s.size(),rgb,16);
    return result.ec==std::errc{} && result.ptr==s.data()+s.size();
}
}
Rectangle TitleScreen::EditorBox(float x,float y,float w,float h) const {
    auto row=DressingRow(0);
    return {row.x+row.width*x,Height()*y,row.width*w,Height()*h};
}
Rectangle TitleScreen::PrintCanvas() const {
    auto box=EditorBox(0,.295f,.51f,.397f);
    const float ratio=draftLook_[Part::Cape].style==1?256.f/272:256.f/480;
    float w=std::min(box.width,box.height*ratio),h=w/ratio;
    return {box.x+(box.width-w)*.5f,box.y+(box.height-h)*.5f,w,h};
}
void TitleScreen::EditorButton(Rectangle r,const char* title,bool active) const {
    title=Tr(title);
    DrawRectangleRec(r,active?Color{91,72,50,255}:Color{35,44,47,255});
    DrawRectangleLinesEx(r,1,active?gold:edge);
    float size=std::min(Height()*.024f,r.height*.53f);
    float width=MeasureTextEx(font_,title,size,.2f).x;
    if(width>r.width-8) size*=(r.width-8)/width;
    width=MeasureTextEx(font_,title,size,.2f).x;
    Label(title,r.x+(r.width-width)*.5f,r.y+(r.height-size)*.5f,size,paper,.2f);
}
void TitleScreen::OpenEditor(Editor editor,Part part) {
    editor_=editor;editedPart_=part;editorError_.clear();dragging_=-1;textFocus_=false;replaceText_=false;
    editorText_.clear();
    if(editor==Editor::Color) {
        originalColor_=draftLook_[part];Color c=draftLook_.ColorFor(part);
        hsv_=ColorToHSV(c);editorText_=hexColor(c);
    } else {
        if(!draftLook_[Part::Cape].style) {draftLook_[Part::Cape].style=2;scene_.SetAppearance(draftLook_);}
        turnBeforePrint_=scene_.PreviewTurn();
        scene_.TurnPreview(197.f-turnBeforePrint_);
        layer_=std::max(0,int(draftLook_.layers.size())-1);
        firstLayer_=std::max(0,layer_-4);
    }
}
void TitleScreen::EditorCharacter(int code) {
    if(!textFocus_ || code<32 || code==127) return;
    if(editor_==Editor::Color && (code>127 || (!std::isxdigit(static_cast<unsigned char>(code)) && code!='#'))) return;
    if(replaceText_) {editorText_.clear();replaceText_=false;}
    if(editorText_.size()>=(editor_==Editor::Color?7u:32768u)) return;
    int n=0;auto text=CodepointToUTF8(code,&n);editorText_.append(text,n);editorError_.clear();
}
void TitleScreen::ImportLayers(const std::vector<std::filesystem::path>& files) {
    editorError_.clear();
    for(const auto& path:files) {
        CapeLayer l;
        if(scene_.Prints().Import(path,l,editorError_)) {
            draftLook_.layers.push_back(std::move(l));layer_=static_cast<int>(draftLook_.layers.size()-1);
            firstLayer_=std::max(0,layer_-4);
        }
    }
    scene_.SetAppearance(draftLook_);
}
void TitleScreen::UpdateEditor(bool click,Vector2 mouse) {
    const auto at=[&](float x,float y,float w,float h){return CheckCollisionPointRec(mouse,EditorBox(x,y,w,h));};
    const bool enter=Pressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER);
    const bool held=IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if(!held && !click) dragging_=-1;
    if(textFocus_) {
        if((IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_A)) replaceText_=true;
        if((IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_V)) {
            const char* p=GetClipboardText();
            while(p&&*p) {int n=0;int c=GetCodepointNext(p,&n);EditorCharacter(c);p+=n;}
        }
        for(int c=GetCharPressed();c;c=GetCharPressed()) EditorCharacter(c);
        if((IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE)) && !editorText_.empty()) {
            if(replaceText_) editorText_.clear();
            else {auto n=editorText_.size()-1;while(n>0 && (static_cast<unsigned char>(editorText_[n])&0xc0)==0x80) --n;editorText_.resize(n);}
            replaceText_=false;
        }
    }
    if(editor_==Editor::Color) {
        auto sv=EditorBox(0,.255f,.83f,.326f),hue=EditorBox(.875f,.255f,.095f,.326f);
        if(click && at(0,.671f,1,.070f)) {textFocus_=true;replaceText_=true;}
        if(click && CheckCollisionPointRec(mouse,sv)) dragging_=0;
        if(click && CheckCollisionPointRec(mouse,hue)) dragging_=1;
        if(dragging_>=0 && (held||click)) {
            textFocus_=false;
            if(dragging_==0) {hsv_.y=fraction(mouse.x,sv.x,sv.width);hsv_.z=1-fraction(mouse.y,sv.y,sv.height);}
            else hsv_.x=std::min(359.99f,360*fraction(mouse.y,hue.y,hue.height));
            editorText_=hexColor(ColorFromHSV(hsv_.x,hsv_.y,hsv_.z));editorError_.clear();
        }
        int value=0;
        bool valid=parseHex(editorText_,value);
        if(valid && (textFocus_||dragging_>=0) && draftLook_[editedPart_].rgb!=value) {
            draftLook_[editedPart_].rgb=value;scene_.SetAppearance(draftLook_);
            if(textFocus_) hsv_=ColorToHSV(draftLook_.ColorFor(editedPart_));
        }
        if(Pressed(KEY_ESCAPE)||(click && at(0,.85f,.44f,.069f))) {
            draftLook_[editedPart_]=originalColor_;scene_.SetAppearance(draftLook_);editor_=Editor::None;
        } else if(enter||(click && at(.47f,.85f,.53f,.069f))) {
            if(!valid) {editorError_="Enter three or six hexadecimal digits.";return;}
            draftLook_[editedPart_].rgb=value;scene_.SetAppearance(draftLook_);editor_=Editor::None;
        }
        return;
    }
    if(Pressed(KEY_ESCAPE)||(click && at(.62f,.873f,.38f,.055f))) {
        if(textFocus_ && !click){textFocus_=false;return;}
        scene_.TurnPreview(turnBeforePrint_-scene_.PreviewTurn());editor_=Editor::None;return;
    }
    if(click && at(.36f,.185f,.64f,.056f)) {textFocus_=true;replaceText_=true;editorError_.clear();return;}
    if(textFocus_ && enter) {
        if(editorText_.size()>1 && editorText_.front()=='"' && editorText_.back()=='"') editorText_=editorText_.substr(1,editorText_.size()-2);
        if(!editorText_.empty()) ImportLayers({utfPath(editorText_)});
        if(editorError_.empty()){editorText_.clear();textFocus_=false;}
        return;
    }
    if(click) textFocus_=false;
    if(click && at(0,.185f,.34f,.056f)) {auto files=ChooseImages(GetWindowHandle());if(!files.empty()) ImportLayers(files);return;}
    if(IsFileDropped()) {
        auto files=LoadDroppedFiles();std::vector<std::filesystem::path> paths;
        for(unsigned i=0;i<files.count;++i) paths.push_back(utfPath(files.paths[i]));
        UnloadDroppedFiles(files);ImportLayers(paths);return;
    }
    auto& stack=draftLook_.layers;
    int count=static_cast<int>(stack.size());if(!count || textFocus_) return;
    auto select=[&](int i){layer_=std::clamp(i,0,count-1);firstLayer_=std::clamp(firstLayer_,std::max(0,layer_-4),layer_);};
    int wheel=static_cast<int>(GetMouseWheelMove());
    if(wheel && at(.53f,.29f,.47f,.32f)) select(layer_+wheel);
    if(Pressed(KEY_UP)) select(layer_+1);
    if(Pressed(KEY_DOWN)) select(layer_-1);
    for(int row=0;click && row<std::min(5,count);++row) if(at(.53f,.305f+row*.048f,.47f,.045f)) {
        select(std::min(count-1,firstLayer_+4)-row);return;
    }
    bool changed=false;
    if(click && at(.53f,.56f,.22f,.046f) && layer_>0) {
        std::swap(stack[layer_],stack[layer_-1]);select(layer_-1);changed=true;
    } else if(click && at(.77f,.56f,.23f,.046f) && layer_+1<count) {
        std::swap(stack[layer_],stack[layer_+1]);select(layer_+1);changed=true;
    } else if((click && at(.53f,.622f,.47f,.046f))||IsKeyPressed(KEY_DELETE)) {
        stack.erase(stack.begin()+layer_);layer_=std::max(0,std::min(layer_,count-2));firstLayer_=std::max(0,layer_-4);
        scene_.SetAppearance(draftLook_);return;
    }
    auto& layer=stack[layer_];auto canvas=PrintCanvas();
    if(click && CheckCollisionPointRec(mouse,canvas)) dragging_=0;
    if(dragging_==0 && (held||click)) {
        layer.x=fraction(mouse.x,canvas.x,canvas.width);layer.y=fraction(mouse.y,canvas.y,canvas.height);changed=true;
    }
    for(int i=0;i<3;++i) {
        auto bar=EditorBox(.27f,.714f+i*.049f,.73f,.038f);
        if(click && CheckCollisionPointRec(mouse,bar)) dragging_=i+1;
        if(dragging_==i+1 && (held||click)) {
            float u=fraction(mouse.x,bar.x,bar.width);
            if(i==0) layer.width=.05f+u*1.95f;
            if(i==1) layer.angle=360*u-180;
            if(i==2) layer.opacity=u;
            changed=true;
        }
    }
    if(held && mouse.x>Width()*.49f && dragging_<0) scene_.TurnPreview(GetMouseDelta().x*.45f);
    if(changed) scene_.SetAppearance(draftLook_);
}
void TitleScreen::DrawEditor() {
    const float h=Height(),x=DressingRow(0).x;
    auto label=[&](const char* s,float y,float size,Color c){Label(s,x,h*y,h*size,c,.3f);};
    auto field=[&](Rectangle box,const char* text,bool focus) {
        DrawRectangleRec(box,ink);DrawRectangleLinesEx(box,1,focus?gold:edge);
        const char* visible=text;float fs=h*.024f;
        while(*visible && MeasureTextEx(nameFont_,visible,fs,.4f).x>box.width-16) {int n=0;GetCodepointNext(visible,&n);visible+=n;}
        DrawTextEx(nameFont_,visible,{box.x+8,box.y+(box.height-fs)*.5f},fs,.4f,focus?paper:muted);
    };
    if(editor_==Editor::Color) {
        label(OptionsFor(editedPart_).name,.081f,.023f,gold);label("Custom color",.117f,.055f,paper);
        auto sv=EditorBox(0,.255f,.83f,.326f),hue=EditorBox(.875f,.255f,.095f,.326f);
        Color pure=ColorFromHSV(hsv_.x,1,1);
        DrawRectangleGradientEx(sv,WHITE,WHITE,pure,pure);
        DrawRectangleGradientEx(sv,{0,0,0,0},BLACK,BLACK,{0,0,0,0});
        for(int i=0;i<6;++i) {
            Rectangle strip{hue.x,hue.y+hue.height*i/6,hue.width,hue.height/6+.6f};
            Color a=ColorFromHSV(i*60.f,1,1),b=ColorFromHSV((i+1)%6*60.f,1,1);
            DrawRectangleGradientEx(strip,a,b,b,a);
        }
        Vector2 p{sv.x+sv.width*hsv_.y,sv.y+sv.height*(1-hsv_.z)};
        DrawCircleLinesV(p,7,BLACK);DrawCircleLinesV(p,6,WHITE);
        DrawRectangleLinesEx({hue.x-2,hue.y+hue.height*hsv_.x/360-2,hue.width+4,5},1.5f,WHITE);
        label("Hex color",.618f,.027f,gold);field(EditorBox(0,.671f,1,.070f),editorText_.c_str(),textFocus_);
        auto sample=EditorBox(.84f,.685f,.12f,.041f);DrawRectangleRec(sample,draftLook_.ColorFor(editedPart_));
        if(!editorError_.empty()) label(editorError_.c_str(),.761f,.021f,gold);
        EditorButton(EditorBox(0,.85f,.44f,.069f),"Cancel");EditorButton(EditorBox(.47f,.85f,.53f,.069f),"Apply color",true);
        return;
    }
    label("Cape artwork",.086f,.055f,paper);
    EditorButton(EditorBox(0,.185f,.34f,.056f),"Import images");
    field(EditorBox(.36f,.185f,.64f,.056f),editorText_.empty()?Tr("Paste image path + Enter"):editorText_.c_str(),textFocus_);
    label("Placement",.255f,.023f,gold);
    Label("Layers",EditorBox(.53f,0,0,0).x,h*.255f,h*.023f,gold);
    auto canvas=PrintCanvas();auto tex=scene_.Prints().Texture();
    if(tex.id) DrawTexturePro(tex,{0,0,float(tex.width),float(tex.height)},canvas,{},0,WHITE);
    DrawRectangleLinesEx(canvas,1,gold);
    int count=static_cast<int>(draftLook_.layers.size());
    int top=std::min(count-1,firstLayer_+4);
    for(int row=0;row<5 && top-row>=0;++row) {
        auto box=EditorBox(.53f,.305f+row*.048f,.47f,.045f);int i=top-row;
        std::string item=std::to_string(i+1)+"  "+draftLook_.layers[i].name;
        field(box,item.c_str(),i==layer_);
        if(i==layer_) DrawRectangleRec({box.x,box.y,3,box.height},gold);
    }
    if(count) {
        EditorButton(EditorBox(.53f,.56f,.22f,.046f),"Lower");
        EditorButton(EditorBox(.77f,.56f,.23f,.046f),"Raise");
        EditorButton(EditorBox(.53f,.622f,.47f,.046f),"Remove");
        const auto& l=draftLook_.layers[layer_];
        Vector2 p{canvas.x+canvas.width*l.x,canvas.y+canvas.height*l.y};
        DrawCircleLinesV(p,5,WHITE);
        float values[]={(l.width-.05f)/1.95f,(l.angle+180)/360,l.opacity};
        const char* names[]={"Size","Angle","Opacity"};
        for(int i=0;i<3;++i) {
            auto bar=EditorBox(.27f,.714f+i*.049f,.73f,.038f);
            label(names[i],.715f+i*.049f,.024f,muted);
            float y=bar.y+bar.height*.53f;
            DrawRectangleRec({bar.x,y-1,bar.width,2},edge);
            DrawRectangleRec({bar.x,y-1,bar.width*values[i],2},gold);
            DrawCircleV({bar.x+bar.width*values[i],y},h*.007f,paper);
        }
    } else Label("Drop an image here",EditorBox(.53f,0,0,0).x,h*.329f,h*.023f,muted);
    if(!editorError_.empty()) label(editorError_.c_str(),.865f,.018f,gold);
    EditorButton(EditorBox(.62f,.873f,.38f,.055f),"Done",true);
}
