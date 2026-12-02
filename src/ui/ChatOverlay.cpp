#include "ui/TitleScreen.h"
#include "core/UiText.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace {
size_t previousChar(const std::string& text,size_t pos){
    if(!pos)return 0;
    while(--pos&&(static_cast<unsigned char>(text[pos])&0xc0)==0x80){}
    return pos;
}
size_t nextChar(const std::string& text,size_t pos){
    if(pos>=text.size())return text.size();
    int bytes;GetCodepointNext(text.c_str()+pos,&bytes);return pos+bytes;
}
std::string completion(const std::string& input){
    if(input.empty()||input.front()!='/')return {};
    constexpr const char* forms[]={"/help","/gamemode survival","/gamemode creative","/gamemode adventure",
        "/weather clear","/weather rain","/weather thunder","/weather tornado","/weather waterspout","/time set day","/time set noon",
        "/time set night","/time set midnight","/time query","/give torch","/tp ~ ~5 ~","/where","/seed","/heal","/clear"};
    for(std::string_view form:forms)if(form.starts_with(input)&&form.size()>input.size())return std::string(form);
    return {};
}
bool typed(int key){return IsKeyPressed(key)||IsKeyPressedRepeat(key);}
}

void TitleScreen::ChatCharacter(int code){
    if(!UiCodepoint(code))return;
    auto prefix=chatInput_.substr(0,chatCursor_);
    int rest=GetCodepointCount(chatInput_.c_str()+chatCursor_);
    if(!AppendUiCharacter(prefix,code,256-rest))return;
    chatInput_.replace(0,chatCursor_,prefix);
    chatCursor_=prefix.size();
}
bool TitleScreen::UpdateChat(){
    if(!chatOpen_){
        if(!controls_.GameInput(Controls::Chat)&&!IsKeyPressed(KEY_SLASH))return false;
        chatOpen_=true;EnableCursor();chatInput_=IsKeyPressed(KEY_SLASH)?"/":"";
        chatScroll_=0;chatRecall_=realm_->chat.size();chatCursor_=chatInput_.size();chatDraft_.clear();
        while(GetCharPressed()){}
        return true;
    }
    if(IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)){
        if(!IsKeyPressed(KEY_ESCAPE)&&chatInput_.find_first_not_of(' ')!=std::string::npos){
            const auto& player=realm_->player;
            const Vector3 before{player.x,player.y,player.z};
            const bool flying=player.flying;
            const auto worn=WornLook().wornMask;
            realm_->SubmitChat(name_,chatInput_);recipe_.mode=realm_->recipe.mode;
            const auto& p=realm_->player;
            if(p.x!=before.x||p.y!=before.y||p.z!=before.z||p.flying!=flying)motion_={};
            if(WornLook().wornMask!=worn)scene_.SetAppearance(WornLook());
            chatVisible_=8.f;
        }
        chatOpen_=false;chatInput_.clear();chatScroll_=0;DisableCursor();captureLook_=true;return true;
    }
    bool ctrl=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL);
    for(int c=GetCharPressed();c;c=GetCharPressed())if(!ctrl)ChatCharacter(c);
    if(ctrl&&IsKeyPressed(KEY_V)){
        if(const char* s=GetClipboardText())while(*s){int bytes;auto code=GetCodepointNext(s,&bytes);ChatCharacter(code);s+=bytes;}
    }
    if(typed(KEY_LEFT))chatCursor_=previousChar(chatInput_,chatCursor_);
    if(typed(KEY_RIGHT))chatCursor_=nextChar(chatInput_,chatCursor_);
    if(IsKeyPressed(KEY_HOME))chatCursor_=0;
    if(IsKeyPressed(KEY_END))chatCursor_=chatInput_.size();
    if(typed(KEY_BACKSPACE)&&chatCursor_){
        auto start=previousChar(chatInput_,chatCursor_);chatInput_.erase(start,chatCursor_-start);chatCursor_=start;
    }
    if(typed(KEY_DELETE))chatInput_.erase(chatCursor_,nextChar(chatInput_,chatCursor_)-chatCursor_);
    if(IsKeyPressed(KEY_TAB)){
        auto full=completion(chatInput_);
        if(!full.empty()){chatInput_=std::move(full);chatCursor_=chatInput_.size();}
    }
    auto count=realm_->chat.size();
    if(typed(KEY_UP)&&chatRecall_){
        if(chatRecall_==count)chatDraft_=chatInput_;
        chatInput_=realm_->chat[--chatRecall_].input;chatCursor_=chatInput_.size();
    }
    if(typed(KEY_DOWN)&&chatRecall_<count){
        ++chatRecall_;chatInput_=chatRecall_==count?chatDraft_:realm_->chat[chatRecall_].input;chatCursor_=chatInput_.size();
    }
    int page=4*(int(typed(KEY_PAGE_UP))-int(typed(KEY_PAGE_DOWN)));
    chatScroll_=std::clamp(chatScroll_+page+int(GetMouseWheelMove()),0,std::max(0,int(count)-1));
    return true;
}
void TitleScreen::DrawChat()const{
    if(!chatOpen_&&(chatVisible_<=0||realm_->chat.empty()))return;
    const float h=Height(),x=std::max(8.f,Width()*.016f);
    float font=std::max(14.f,h*.022f),line=font*1.38f,pad=font*.63f;
    float width=std::min(Width()*.65f,h*.94f),inside=width-2*pad;
    auto measure=[&](const std::string& s){return MeasureTextEx(nameFont_,s.c_str(),font,.4f).x;};
    struct Row {std::string text;Color color;};
    constexpr Color ivory{237,238,225,255},gold{237,194,126,255},quiet{157,177,180,255};
    int limit=chatOpen_?9:3;
    std::vector<Row> rows;
    auto wrap=[&](const std::string& s,Color color){
        std::vector<std::string> parts;size_t start=0;
        while(start<s.size()){
            size_t end=start,space=start;float widthSoFar=0;
            while(end<s.size()){
                int bytes,code=GetCodepointNext(s.c_str()+end,&bytes);
                auto glyph=GetGlyphInfo(nameFont_,code);
                float advance=(glyph.advanceX?float(glyph.advanceX):GetGlyphAtlasRec(nameFont_,code).width)*font/nameFont_.baseSize+.4f;
                if(widthSoFar+advance>inside&&end>start)break;
                end+=bytes;widthSoFar+=advance;if(code==' ')space=end;
            }
            if(end<s.size()&&space>start)end=space;
            parts.push_back(s.substr(start,end-start));start=end;
        }
        for(auto it=parts.rbegin();it!=parts.rend()&&int(rows.size())<limit;++it)rows.push_back({*it,color});
    };
    for(int i=int(realm_->chat.size())-1-chatScroll_;i>=0&&int(rows.size())<limit;--i){
        const auto& e=realm_->chat[i];
        if(!e.reply.empty())wrap(std::string(Tr(e.reply.c_str()))+(e.detail.empty()?"":"  "+std::string(Tr(e.detail.c_str()))),gold);
        wrap(e.reply.empty()?e.author+"   "+e.input:e.input,e.reply.empty()?ivory:quiet);
    }
    float fade=chatOpen_?1.f:std::min(1.f,chatVisible_);
    const float inputHeight=line+pad*1.4f,inputBottom=h-pad,inputTop=inputBottom-inputHeight;
    const float historyBottom=chatOpen_?inputTop-pad*1.3f:h*.835f;
    if(!rows.empty()){
        float top=historyBottom-2*pad-line*int(rows.size());
        if(chatOpen_)top-=line;
        DrawRectangleRec({x,top,width,historyBottom-top},Fade({14,22,27,255},.79f*fade));
        DrawRectangleRec({x,top,2,historyBottom-top},Fade(gold,fade*.8f));
        if(chatOpen_)DrawTextEx(nameFont_,Tr("World chat"),{x+pad,top+pad},font,.4f,gold);
        float y=historyBottom-pad;
        for(const auto& row:rows){y-=line;DrawTextEx(nameFont_,row.text.c_str(),{x+pad,y},font,.4f,Fade(row.color,fade));}
    }
    if(!chatOpen_)return;
    Rectangle input{x,inputTop,Width()-2*x,inputHeight};
    DrawRectangleRec(input,{19,31,37,235});
    DrawRectangleLinesEx(input,1,{95,110,109,200});
    DrawRectangleRec({x,inputTop,2,inputHeight},gold);
    float rowY=inputTop+(inputHeight-font)*.5f;
    float startX=x+pad*1.3f,right=Width()-x-pad*1.3f;
    auto prefix=chatInput_.substr(0,chatCursor_);
    float offset=std::max(0.f,measure(prefix)-(right-startX-4)),textX=startX-offset;
    auto viewport=graphics_.Viewport();
    BeginScissorMode(int(viewport.x+startX),int(viewport.y+rowY),int(right-startX),int(line));
    auto hint=completion(chatInput_);
    if(chatInput_.empty())hint=Tr("Message or /help");
    if(!hint.empty())DrawTextEx(nameFont_,hint.c_str(),{textX,rowY},font,.4f,{103,125,128,255});
    DrawTextEx(nameFont_,chatInput_.c_str(),{textX,rowY},font,.4f,ivory);
    if(std::fmod(GetTime(),1.)<.66)DrawRectangleRec({textX+measure(prefix)+1,rowY+2,2,font-2},gold);
    EndScissorMode();
    BeginScissorMode(int(viewport.x),int(viewport.y),int(viewport.width),int(viewport.height));
}
