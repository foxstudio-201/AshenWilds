#include "ui/TitleScreen.h"
#include <algorithm>
#include <cmath>

using namespace wilds;
namespace {
constexpr Color gold{232,190,121,255},paper{240,234,216,255},muted{177,198,193,255},dark{21,33,37,246};
struct CardStrip {
    static constexpr int visible=4;
    static constexpr float card=239,gap=16,stride=card+gap,top=180,height=354;
    float width,left,panelWidth,panelLeft,maxScroll;
    explicit CardStrip(int count){
        int shown=std::clamp(count,1,visible);
        width=shown*stride-gap;left=(1280-width)*.5f;
        panelWidth=std::max(440.f,width+60);panelLeft=(1280-panelWidth)*.5f;
        maxScroll=stride*std::max(0,count-visible);
    }
    Rectangle thumb(Rectangle track,float scroll) const{
        float w=track.width*width/(width+maxScroll);
        w=std::max(w,std::min(track.width,track.height*2.5f));
        float x=maxScroll>0?scroll/maxScroll*(track.width-w):0;
        return {track.x+x,track.y,w,track.height};
    }
};
void portrait(Texture2D image,Rectangle dest){
    if(image.id)DrawTexturePro(image,{0,0,float(image.width),-float(image.height)},dest,{},0,WHITE);
}
constexpr int orderCount=int(std::size(DragonOrders));
constexpr float sectorArc=360.f/orderCount;
constexpr const char* orderHelp[]={
    "Stays close and follows you as you travel.","Pursues and attacks the creature you choose.",
    "Follows you and fights any creature that hurts you.","Lands and rests until you give another order.",
    "Lands and sits at its current location.","Waits here and holds its position.",
    "Explores on its own, on foot or in flight."
};
static_assert(std::size(orderHelp)==orderCount);
float sectorOpen(int i,float age){
    float t=std::clamp((age-.027f*i)/.20f,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
int wheelSector(Vector2 mouse,Rectangle bounds,float age){
    float dx=mouse.x-bounds.x-bounds.width*.5f,dy=mouse.y-bounds.y-bounds.height*.5f;
    float radius=std::hypot(dx,dy)/(bounds.width*.5f);
    float degrees=std::fmod(std::atan2(dy,dx)*RAD2DEG+450.f+sectorArc*.5f,360.f);
    int index=std::min(orderCount-1,int(degrees/sectorArc));
    float open=sectorOpen(index,age);
    if(radius<.32f||radius>.72f+.28f*open||open<.1f||std::abs(std::remainder(degrees,sectorArc))<1.f)return -1;
    return index;
}
}
const char* TitleScreen::GroundSpeedText(DragonSpeeds speeds) const{
    return TextFormat(Tr("Walk %.2f  ·  Run %.2f m/s"),speeds.walk,speeds.run);
}
const char* TitleScreen::FlightSpeedText(DragonSpeeds speeds) const{
    return speeds.flight>0?TextFormat(Tr("Flight %.2f m/s"),speeds.flight):Tr("Flightless");
}
std::vector<const Dragon*> TitleScreen::OwnedDragons() const{
    std::vector<const Dragon*> result;
    for(auto& d:realm_->dragons)if(d.tamed&&d.health>0)result.push_back(&d);
    return result;
}
void TitleScreen::PrepareDragonCards(float time){
    if(page_==Page::Inventory&&dragonRoster_){
        auto list=OwnedDragons();
        CardStrip strip(int(list.size()));
        dragonScroll_=std::clamp(dragonScroll_,0.f,strip.maxScroll);
        int first=int(dragonScroll_/strip.stride);
        for(int i=first;i<int(list.size())&&i*strip.stride<dragonScroll_+strip.width;++i){
            int slot=i%(CardStrip::visible+1);
            dragonPictures_[slot]=realmView_.DragonPortrait(slot,*list[i],false,time);
        }
    }else if(page_==Page::Playing&&rideSlide_>0&&ridePortrait_)
        dragonPictures_[6]=realmView_.DragonPortrait(6,*ridePortrait_,true,time);
}
void TitleScreen::DrawDragonCards(){
    auto list=OwnedDragons();CardStrip strip(int(list.size()));
    PanelSurface(PackRect(strip.panelLeft,115,strip.panelWidth,490));
    PackText("My dragons",PackRect(strip.panelLeft+28,127,strip.panelWidth-218,39),29,gold);
    auto button=[&](Rectangle r,const char* label){
        DrawRectangleRec(r,{51,57,52,255});DrawRectangleLinesEx(r,1,{150,125,87,255});PackText(label,r,16,paper,true);
    };
    button(PackRect(strip.panelLeft+strip.panelWidth-172,130,145,32),"Back to inventory");
    Rectangle clip=PackRect(strip.left,strip.top,strip.width,strip.height);
    auto viewport=graphics_.Viewport();
    BeginScissorMode(int(viewport.x+clip.x),int(viewport.y+clip.y),int(std::ceil(clip.width)),int(std::ceil(clip.height)));
    if(list.empty())PackText("No tamed dragons yet",clip,20,muted,true);
    int first=int(dragonScroll_/strip.stride);
    for(int i=first;i<int(list.size())&&i*strip.stride<dragonScroll_+strip.width;++i){
        const auto& d=*list[i];float x=strip.left+i*strip.stride-dragonScroll_,y=strip.top;
        auto rect=[&](float xx,float yy,float w,float h){return PackRect(x+xx,y+yy,w,h);};
        auto stat=[&](const char* value,float yy,Color tint=paper){PackText(value,rect(13,yy,strip.card-26,19),15,tint);};
        auto card=rect(0,0,strip.card,strip.height);DrawRectangleRec(card,dark);DrawRectangleLinesEx(card,1,{85,103,101,255});
        PackText(DragonBreeds[d.breed].name,rect(13,9,strip.card-65,27),21,gold);
        PackText(TextFormat("#%u",d.id),rect(strip.card-48,12,37,21),15,muted,true);
        Rectangle display=rect(9,39,strip.card-18,107);
        DrawRectangleRec(display,{25,42,46,255});portrait(dragonPictures_[i%(CardStrip::visible+1)],display);
        stat(TextFormat("%s  ·  %s",Tr(d.female?"Female dragon":"Male dragon"),Tr(d.LifeStage())),149);
        auto minutes=static_cast<long long>(d.age*1440./DaySeconds);
        stat(TextFormat(Tr("Age  %lld d  %02d h %02d m"),minutes/1440,int(minutes/60%24),int(minutes%60)),168,muted);
        stat(TextFormat("%s %d/%d     %s %.0f/100",Tr("Health"),d.health,Dragon::MaxHealth,Tr("Hunger"),d.hunger),190);
        auto meter=[&](float left,float fill,Color color){
            auto r=rect(left,211,99,3);DrawRectangleRec(r,{52,64,62,255});r.width*=std::clamp(fill,0.f,1.f);DrawRectangleRec(r,color);
        };
        meter(13,float(d.health)/Dragon::MaxHealth,{190,83,70,255});meter(126,d.hunger/100.f,{197,155,83,255});
        auto speeds=d.Speeds(realm_->recipe.seed);
        float dist=std::hypot(std::hypot(d.x-realm_->player.x,d.z-realm_->player.z),d.y-realm_->player.y);
        stat(GroundSpeedText(speeds),221);
        stat(FlightSpeedText(speeds),241);
        stat(TextFormat("%s   %.0f m",Tr("Distance"),dist),262,muted);
        stat(TextFormat("%s  ·  %s",Tr(DragonTemperName(DragonBreeds[d.breed].temper)),Tr(DragonOrders[int(d.order)])),286,gold);
        button(rect(12,316,strip.card-24,28),"Summon");
    }
    EndScissorMode();BeginScissorMode(int(viewport.x),int(viewport.y),int(viewport.width),int(viewport.height));
    Rectangle track=PackRect(strip.left,551,strip.width,12);DrawRectangleRec(track,{26,40,44,255});
    auto thumb=strip.thumb(track,dragonScroll_);DrawRectangleRec(thumb,strip.maxScroll?Color{173,147,100,255}:Color{76,91,89,255});
    if(strip.maxScroll>0){
        for(int j=-1;j<=1;++j)DrawLineEx({thumb.x+thumb.width*.5f+j*4,thumb.y+2},{thumb.x+thumb.width*.5f+j*4,thumb.y+thumb.height-2},1,{77,73,58,255});
    }
    if(!summonMessage_.empty())PackText(summonMessage_.c_str(),PackRect(strip.left,568,strip.width,24),16,gold,true);
}
void TitleScreen::UpdateDragonCards(Vector2 mouse){
    auto clicked=[&](Rectangle rect){return IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(mouse,rect);};
    auto list=OwnedDragons();CardStrip strip(int(list.size()));
    if(controls_.GameInput(Controls::Inventory)){ReturnToGame();dragonRoster_=draggingDragonThumb_=false;return;}
    if(Pressed(KEY_ESCAPE)||clicked(PackRect(strip.panelLeft+strip.panelWidth-172,130,145,32))){
        dragonRoster_=draggingDragonThumb_=false;return;
    }
    Rectangle track=PackRect(strip.left,551,strip.width,12);auto thumb=strip.thumb(track,dragonScroll_);
    if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))draggingDragonThumb_=false;
    if(strip.maxScroll>0&&clicked(PackRect(strip.left,546,strip.width,22))){
        dragonThumbGrab_=mouse.x>=thumb.x&&mouse.x<=thumb.x+thumb.width?mouse.x-thumb.x:thumb.width*.5f;
        draggingDragonThumb_=true;
    }
    if(draggingDragonThumb_&&track.width>thumb.width){
        float t=std::clamp((mouse.x-track.x-dragonThumbGrab_)/(track.width-thumb.width),0.f,1.f);
        dragonScroll_=t*strip.maxScroll;return;
    }
    Vector2 wheel=GetMouseWheelMoveV();
    dragonScroll_=std::clamp(dragonScroll_+strip.stride*(int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT))-.65f*(wheel.x+wheel.y)),0.f,strip.maxScroll);
    if(Pressed(KEY_HOME))dragonScroll_=0;if(Pressed(KEY_END))dragonScroll_=strip.maxScroll;
    if(!CheckCollisionPointRec(mouse,PackRect(strip.left,strip.top,strip.width,strip.height)))return;
    int first=int(dragonScroll_/strip.stride);
    for(int i=first;i<int(list.size())&&i*strip.stride<dragonScroll_+strip.width;++i){
        float x=strip.left+i*strip.stride-dragonScroll_;
        if(!clicked(PackRect(x+12,strip.top+316,strip.card-24,28)))continue;
        const auto& d=*list[i];
        bool far=std::hypot(d.x-realm_->player.x,d.z-realm_->player.z)>20*Chunk;
        if(d.id==realm_->mountedDragon)summonMessage_="Already riding";
        else if(realm_->RecallDragon(d.id))summonMessage_=far?"Dragon summoned":"Dragon is coming";
        else summonMessage_="No room for this dragon nearby";
        break;
    }
}
void TitleScreen::UpdateDragonWheel(Vector2 mouse){
    auto close=[&]{dragonWheel_=0;DisableCursor();captureLook_=true;};
    if(!realm_->FindDragon(dragonWheel_)||Pressed(KEY_ESCAPE)||IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)){close();return;}
    if(!IsMouseButtonPressed(MOUSE_BUTTON_LEFT))return;
    int index=wheelSector(mouse,PackRect(397,117,486,486),dragonWheelAge_);
    if(index<0&&wheelSector(mouse,PackRect(397,117,486,486),1.f)>=0)return;
    if(index==int(DragonOrder::Attack))dragonTargeting_=dragonWheel_;
    else if(index>=0)realm_->SetDragonOrder(dragonWheel_,DragonOrder(index));
    close();
}
void TitleScreen::DrawDragonWheel(){
    auto d=realm_->FindDragon(dragonWheel_);if(!d)return;
    auto box=PackRect(397,117,486,486);Vector2 center{box.x+box.width*.5f,box.y+box.height*.5f};
    float r=box.width*.5f,opening=sectorOpen(0,dragonWheelAge_);
    DrawRectangleRec({0,0,Width(),Height()},Fade({6,12,16,255},.48f*opening));
    auto mouse=GetMousePosition();auto viewport=graphics_.Viewport();mouse.x-=viewport.x;mouse.y-=viewport.y;
    int hot=wheelSector(mouse,box,dragonWheelAge_);
    for(int i=0;i<orderCount;++i){
        float open=sectorOpen(i,dragonWheelAge_);
        if(open<=0)continue;
        bool hover=i==hot,active=i==int(d->order);
        float angle=-90.f+i*sectorArc,from=angle-sectorArc*.5f+1.f,to=angle+sectorArc*.5f-1.f;
        float outer=r*(.72f+.28f*open),inner=r*.32f;
        Color outline=hover?gold:active?Color{147,184,166,255}:Color{91,112,108,255};
        DrawRing(center,inner,outer,from,to,28,Fade(hover?Color{78,65,45,255}:Color{17,32,36,255},open*.96f));
        DrawRing(center,outer-2*r/243,outer,from,to,28,Fade(outline,open));
        DrawRing(center,inner,inner+1.5f*r/243,from,to,28,Fade(outline,open*.85f));
        float reach=155.f+14.f*open,x=640+std::cos(angle*DEG2RAD)*reach,y=360+std::sin(angle*DEG2RAD)*reach;
        auto icon=dragonOrderIcons_[i];float iconSize=(hover?66.f:60.f)*(.8f+.2f*open);
        if(icon.id)DrawTexturePro(icon,{0,0,float(icon.width),float(icon.height)},PackRect(x-iconSize*.5f,y-10-iconSize*.5f,iconSize,iconSize),{},0,Fade(WHITE,open));
        PackText(DragonOrders[i],PackRect(x-76,y+23,152,26),18,Fade(hover?gold:paper,open),true);
    }
    DrawCircleV(center,r*.301f,Fade({16,29,33,255},opening));
    DrawRing(center,r*.292f,r*.299f,0,360,80,Fade(gold,.76f*opening));
    PackText(DragonBreeds[d->breed].name,PackRect(578,334,124,30),20,Fade(gold,opening),true);
    PackText(DragonOrders[int(d->order)],PackRect(583,366,114,22),15,Fade(muted,opening),true);
    if(hot>=0){
        auto scale=PackRect(0,0,1,1).width;
        const float w=388*scale,h=73*scale,gap=16*scale;
        float x=mouse.x+gap+w<=Width()-gap?mouse.x+gap:mouse.x-gap-w;
        Rectangle tip{std::clamp(x,gap,Width()-gap-w),std::clamp(mouse.y+8*scale,gap,Height()-gap-h),w,h};
        PanelSurface(tip);
        PackText(orderHelp[hot],{tip.x+12*scale,tip.y+7*scale,w-24*scale,30*scale},17,paper);
        PackText(hot==int(DragonOrder::Attack)?"Select, then aim at a creature and left-click.":"Click to give this order.",
                 {tip.x+12*scale,tip.y+37*scale,w-24*scale,26*scale},15,gold);
    }
}
void TitleScreen::DrawMountPanel(){
    if(rideSlide_<=0||!ridePortrait_)return;
    auto& d=*ridePortrait_;
    float s=std::min(Width()/1280.f,Height()/720.f),t=rideSlide_*rideSlide_*(3-2*rideSlide_);
    Rectangle card{(-314.f+334.f*t)*s,Height()*.42f,314*s,139*s};
    PanelSurface(card);
    Rectangle face{card.x+10*s,card.y+15*s,92*s,92*s};
    DrawRectangleRec(face,{20,32,38,245});DrawRectangleLinesEx(face,s,{122,108,79,255});
    portrait(dragonPictures_[6],face);
    auto row=[&](const char* label,int y,Color tone){PackText(label,{card.x+114*s,card.y+y*s,184*s,19*s},16,tone);};
    auto bar=[&](float value,float y,Color tint){
        Rectangle line{card.x+114*s,card.y+y*s,182*s,3*s};
        DrawRectangleRec(line,{57,65,63,255});line.width*=std::clamp(value,0.f,1.f);DrawRectangleRec(line,tint);
    };
    row(DragonBreeds[d.breed].name,8,gold);
    row(TextFormat("%s  %d/%d",Tr("Health"),d.health,Dragon::MaxHealth),30,paper);
    bar(float(d.health)/Dragon::MaxHealth,50,{190,83,70,255});
    row(TextFormat("%s  %.0f/100",Tr("Hunger"),d.hunger),57,paper);
    bar(d.hunger/100.f,77,{197,155,83,255});
    auto speeds=d.Speeds(realm_->recipe.seed);
    row(GroundSpeedText(speeds),88,paper);
    row(FlightSpeedText(speeds),111,paper);
}
