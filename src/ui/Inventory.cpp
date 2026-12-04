#include "ui/TitleScreen.h"
#include <algorithm>
#include <cmath>
using namespace wilds;

namespace {
constexpr Color paper{239,232,211,255},gold{218,179,113,255},quiet{171,184,179,255},border{73,91,91,255};

struct CraftPanel {
    Rectangle bounds;
    static constexpr float width=310,margin=22,inner=width-2*margin,slot=56,gap=12;
    Rectangle box(float x,float y,float w,float h)const{
        float scale=bounds.width/width;
        return {bounds.x+x*scale,bounds.y+y*scale,w*scale,h*scale};
    }
    Rectangle row(float y,float h)const{return box(margin,y,inner,h);}
    Rectangle item(int index)const{
        if(index==CraftOutput)return box((width-slot)/2,301,slot,slot);
        int n=index-CraftStart;
        return box((width-2*slot-gap)/2+(n%2)*(slot+gap),80+(n/2)*(slot+gap),slot,slot);
    }
    Rectangle action()const{return row(239,42);}
    Rectangle arrow(bool next)const{return box(next?width-margin-38:margin,395,38,33);}
    Rectangle ingredient(int i)const{
        constexpr float column=(inner-gap)/2;
        return box(margin+(i%2)*(column+gap),435+(i/2)*27.f,column,24);
    }
};
}

void TitleScreen::OpenPack(){
    EndPackGesture();dragByKeyboard_=false;packFocus_=realm_->player.selected;
    catalogue_=realm_->recipe.mode==Mode::Creative;artifacts_=searchFocus_=scrollDrag_=tabDrag_=false;tabWheel_=0;
    dragonRoster_=false;dragonScroll_=0;draggingDragonThumb_=false;summonMessage_.clear();
    catalogueRow_=0;itemQuery_.clear();packMessage_.clear();
    EnableCursor();Enter(Page::Inventory);
}
Appearance TitleScreen::WornLook()const{
    Appearance look=savedLook_;
    if(!realm_)return look;
    const auto& p=realm_->player;
    for(int i=0;i<WornCount;++i)if(p.fittings[i].amount)look.wornMask|=1u<<i;
    if(p.fittings[1].amount)look[Part::Shirt].style=1;
    if(p.fittings[2].amount)look[Part::Trousers].style=1;
    if(p.fittings[3].amount)look[Part::Boots].style=1;
    return look;
}
void TitleScreen::ReturnToGame(){
    if(page_==Page::Inventory)StowCarried();
    searchFocus_=false;
    Enter(Page::Playing);DisableCursor();captureLook_=true;
}
Rectangle TitleScreen::PackRect(float x,float y,float w,float h)const{
    float s=std::min(Width()/1280.f,Height()/720.f);
    return {(Width()-1280*s)*.5f+x*s,(Height()-720*s)*.5f+y*s,w*s,h*s};
}
void TitleScreen::PackText(const char* key,Rectangle r,float size,Color color,bool center)const{
    const char* text=Tr(key);float font=size*PackRect(0,0,1,1).width;
    float width=MeasureTextEx(nameFont_,text,font,0).x;
    if(width>r.width){font*=r.width/width;width=r.width;}
    DrawTextEx(nameFont_,text,{r.x+(center?(r.width-width)*.5f:0.f),r.y+(r.height-font)*.5f},font,0,color);
}
Rectangle TitleScreen::PackSlot(int i) const{
    if(i==OffhandSlot)return PackRect(366,547,50,50);
    if(i<TotalSlots){
        int n=i<BeltSlots?i:i-BeltSlots;
        return PackRect(366+(n%9)*61.5f,i<BeltSlots?471.f:215.f+(n/9)*61.5f,57,57);
    }
    if(i<CraftStart){
        int gear=i-TotalSlots;
        if(gear<4)return PackRect(43,211+gear*68.f,52,52);
        constexpr int positions[]={0,2,3,1,4,5,6,7,8,9,10};
        int n=positions[gear-4];return PackRect(40+(n%2)*147.f,197+(n/2)*57.f,43,43);
    }
    return CraftPanel{PackRect(950,112,310,506)}.item(i);
}
int TitleScreen::HoverPack(Vector2 mouse)const{
    for(int i=0;i<AllSlots;++i){
        if(i>=TotalSlots&&i<CraftStart&&(i>=TotalSlots+4)!=artifacts_)continue;
        if(CheckCollisionPointRec(mouse,PackSlot(i)))return i;
    }
    return -1;
}
void TitleScreen::EndPackGesture(){
    dragButton_=-1;pickedFrom_=-1;spreadSlots_.clear();
}
void TitleScreen::StowCarried(){
    EndPackGesture();
    auto& p=realm_->player;
    if(p.PlaceSlot(carryOrigin_,carried_,carried_.amount)&&carryOrigin_>=TotalSlots&&carryOrigin_<CraftStart)
        scene_.SetAppearance(WornLook());
    while(carried_.amount){
        int dest=p.StorageFor(carried_.type);
        if(dest<0){realm_->TossStack(carried_,carried_.amount);break;}
        p.PlaceSlot(dest,carried_,carried_.amount);
    }
    carryOrigin_=-1;
}
int TitleScreen::SpreadPreview(int slot)const{
    if(std::find(spreadSlots_.begin(),spreadSlots_.end(),slot)==spreadSlots_.end())return 0;
    const auto& p=realm_->player;
    const int share=dragButton_==MOUSE_BUTTON_RIGHT?1:carried_.amount/int(spreadSlots_.size());
    return std::min(share,p.SlotLimit(slot,carried_.type)-p.Slot(slot).amount);
}
void TitleScreen::DrawCarried(Vector2 mouse){
    if(!carried_.amount)return;
    int amount=carried_.amount;
    for(int slot:spreadSlots_)amount-=SpreadPreview(slot);
    if(!amount)return;
    if(dragByKeyboard_){auto r=PackSlot(packFocus_);mouse={r.x+r.width*.5f,r.y+r.height*.5f};}
    float size=PackSlot(0).width*.75f;
    realmView_.DrawItem(carried_.type,{mouse.x-size*.5f,mouse.y-size*.5f,size,size});
    if(amount>1)PackText(TextFormat("%d",amount),{mouse.x,mouse.y+size*.1f,size*.65f,size*.45f},16,paper,true);
}
void TitleScreen::UpdateSlotPointer(int hover,bool outside,Block catalogueItem){
    auto& p=realm_->player;
    const auto equipment=p.fittings;
    auto sound=[&](){audio_.Play(GameAudio::UI,.52f);};
    if(controls_.GameInput(Controls::DropItem)){
        EndPackGesture();
        if(carried_.amount)realm_->TossStack(carried_,1);
        else if(hover>=0)realm_->TossSlot(hover,1);
        else if(!catalogue_)realm_->TossSlot(packFocus_,1);
    }else{
        int button=-1;
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT))button=MOUSE_BUTTON_LEFT;
        else if(IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))button=MOUSE_BUTTON_RIGHT;
        if(button>=0&&dragButton_<0){
            dragByKeyboard_=false;
            if(hover>=0)packFocus_=hover;
            dragButton_=button;
            if(catalogueItem!=Block::Air){
                if(button==MOUSE_BUTTON_LEFT&&carried_.amount&&carryOrigin_<0){
                    carried_={};EndPackGesture();sound();
                }else if(!carried_.amount||carried_.type==catalogueItem){
                    const int limit=MaxStackFor(catalogueItem);
                    int amount=IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)?limit:std::min(limit,carried_.amount+1);
                    if(!carried_.amount)carryOrigin_=-1;
                    carried_={catalogueItem,amount,carried_.amount?carried_.wear:0};sound();
                }
            }else if(!carried_.amount){
                if(p.TakeSlot(hover,carried_,button==MOUSE_BUTTON_RIGHT)){pickedFrom_=carryOrigin_=hover;sound();}
                else EndPackGesture();
            }
        }
        if(dragButton_>=0){
            if(hover>=0&&hover!=pickedFrom_&&int(spreadSlots_.size())<carried_.amount){
                const auto& target=p.Slot(hover);
                if((!target.amount||target.type==carried_.type)&&p.SlotLimit(hover,carried_.type)>target.amount&&
                   std::find(spreadSlots_.begin(),spreadSlots_.end(),hover)==spreadSlots_.end())spreadSlots_.push_back(hover);
            }
            if(IsMouseButtonReleased(dragButton_)||!IsMouseButtonDown(dragButton_)){
                bool changed=false;
                if(outside){
                    changed=realm_->TossStack(carried_,dragButton_==MOUSE_BUTTON_RIGHT?1:carried_.amount);
                }else if(!spreadSlots_.empty()){
                    const int share=dragButton_==MOUSE_BUTTON_RIGHT?1:carried_.amount/int(spreadSlots_.size());
                    for(int slot:spreadSlots_)if(p.PlaceSlot(slot,carried_,share))changed=true;
                }else if(hover>=0&&hover!=pickedFrom_&&dragButton_==MOUSE_BUTTON_LEFT){
                    changed=p.PlaceSlot(hover,carried_,carried_.amount,true);
                    if(changed&&carried_.amount){
                        p.PlaceSlot(pickedFrom_,carried_,carried_.amount);
                        carryOrigin_=hover;
                    }
                }
                if(changed)sound();
                EndPackGesture();
            }
        }
    }
    for(int i=0;i<WornCount;++i)if(equipment[i].type!=p.fittings[i].type){
        scene_.SetAppearance(WornLook());break;
    }
}
void TitleScreen::UpdatePack(Vector2 mouse){
    if(dragonRoster_){UpdateDragonCards(mouse);return;}
    if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(mouse,PackRect(975,34,245,42))){
        StowCarried();EndPackGesture();dragonRoster_=true;searchFocus_=false;return;
    }
    if(catalogue_){UpdateCatalogue(mouse);return;}
    if(controls_.GameInput(Controls::Inventory)||Pressed(KEY_ESCAPE)){ReturnToGame();return;}
    auto& p=realm_->player;
    int hover=HoverPack(mouse);
    bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    auto hit=[&](Rectangle r){return click&&CheckCollisionPointRec(mouse,r);};
    auto sound=[&](){audio_.Play(GameAudio::UI,.52f);};
    auto move=[&](int source,int dest){
        if(!p.Transfer(source,dest))return false;
        if((source>=TotalSlots&&source<CraftStart)||(dest>=TotalSlots&&dest<CraftStart))scene_.SetAppearance(WornLook());
        packMessage_.clear();return true;
    };
    if(hit(PackRect(267,141,46,39))){artifacts_=!artifacts_;EndPackGesture();packFocus_=9;sound();return;}
    if(recipe_.mode==Mode::Creative&&hit(PackRect(736,137,175,41))){catalogue_=true;EndPackGesture();sound();return;}
    CraftPanel craft{PackRect(950,112,310,506)};
    bool previous=hit(craft.arrow(false)),next=hit(craft.arrow(true));
    if(previous||next){
        int n=int(CraftRecipes().size());
        recipePage_=(recipePage_+(previous?-1:1)+n)%n;sound();return;
    }
    if(hit(craft.action())){
        if(p.BeginCraft(recipePage_)){sound();packMessage_.clear();}return;
    }
    if(click&&!carried_.amount&&hover>=0&&p.CanRemove(hover)&&p.Slot(hover).amount&&
       (IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))){
        if(hover<TotalSlots&&IsGear(p.Slot(hover).type)){
            for(int j=TotalSlots;j<CraftStart;++j)if(move(hover,j)){sound();return;}
        }
        int first=hover<BeltSlots?BeltSlots:0,end=hover<BeltSlots||hover>=TotalSlots?TotalSlots:BeltSlots;
        for(int pass=0;pass<2;++pass)for(int j=first;j<end&&p.Slot(hover).amount;++j)
            if(pass==0?p.Slot(j).type==p.Slot(hover).type:!p.Slot(j).amount)move(hover,j);
        return;
    }
    UpdateSlotPointer(hover,hover<0);
    int step=int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT))+9*(int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP)));
    if(step){
        int visual=(packFocus_+TotalSlots-BeltSlots)%TotalSlots;
        packFocus_=((visual+step+TotalSlots)%TotalSlots+BeltSlots)%TotalSlots;
        if(carried_.amount)dragByKeyboard_=true;
    }
    if(Pressed(KEY_ENTER)){
        if(carried_.amount)p.PlaceSlot(packFocus_,carried_,carried_.amount,true);
        else if(p.TakeSlot(packFocus_,carried_,false))carryOrigin_=packFocus_;
        dragByKeyboard_=true;
        if(packFocus_>=TotalSlots&&packFocus_<CraftStart)scene_.SetAppearance(WornLook());
    }
}

void TitleScreen::DrawPack(){
    auto viewport=graphics_.Viewport();Vector2 mouse=GetMousePosition();mouse.x-=viewport.x;mouse.y-=viewport.y;
    DrawRectangleRec({0,0,Width(),Height()},{7,12,16,166});
    if(dragonRoster_){DrawDragonCards();return;}
    auto dragonButton=PackRect(975,34,245,42);PanelSurface(dragonButton);
    PackText("My dragons",dragonButton,20,gold,true);
    if(catalogue_){DrawCatalogue(mouse);return;}
    auto& p=realm_->player;int hover=HoverPack(mouse);
    auto rect=[&](float x,float y,float w,float h){return PackRect(x,y,w,h);};
    auto label=[&](const char* t,float x,float y,float w,float h,float size,Color ink){PackText(t,rect(x,y,w,h),size,ink);};
    auto button=[&](Rectangle r,const char* t,bool enabled){
        DrawRectangleRec(r,enabled?Color{82,66,44,255}:Color{31,39,42,255});
        DrawRectangleLinesEx(r,1,enabled?gold:border);PackText(t,r,17,enabled?paper:quiet,true);
    };
    CraftPanel craft{rect(950,112,310,506)};
    PanelSurface(rect(20,112,310,506));PanelSurface(rect(342,112,596,506));PanelSurface(craft.bounds);
    label(artifacts_?"Artifacts":"Traveler",40,134,225,44,28,paper);
    Rectangle switcher=rect(267,141,46,39);
    DrawRectangleLinesEx(switcher,1,gold);realmView_.DrawInventoryIcon(artifacts_?21:19,rect(277,148,25,25));
    if(!artifacts_){
        DrawModelSlot(rect(104,200,207,277),0,false);
        PackText(name_.c_str(),rect(42,499,266,32),19,gold,true);
    }
    label("Inventory",366,134,278,45,30,paper);
    if(recipe_.mode==Mode::Creative)button(rect(736,137,175,41),"Creative catalogue",true);
    label("Backpack",366,180,360,30,16,quiet);label("Hotbar",366,429,520,31,17,gold);
    PackText("Crafting",craft.box(craft.margin,22,220,44),28,paper);
    realmView_.DrawInventoryIcon(22,craft.box(craft.width-craft.margin-28,30,28,28));
    for(int i=0;i<AllSlots;++i){
        if(i>=TotalSlots&&i<CraftStart&&(i>=TotalSlots+4)!=artifacts_)continue;
        Rectangle r=PackSlot(i);Stack s=p.Slot(i);
        if(int added=SpreadPreview(i))s={carried_.type,s.amount+added};
        bool locked=i>=CraftStart+2&&i<CraftOutput&&!p.ExpandedBench();
        realmView_.DrawInventoryIcon(23,r);
        if(locked)DrawRectangleRec(r,{8,12,14,188});
        DrawRectangleLinesEx(r,(i==hover||i==packFocus_)?2:1,(i==hover||i==packFocus_)?gold:border);
        float u=r.width;Rectangle icon{r.x+u*.15f,r.y+u*(i>=CraftStart?.15f:.12f),u*.70f,u*.70f};
        if(s.amount){realmView_.DrawItem(s.type,icon);
            if(s.amount>1){const char* n=TextFormat("%d",s.amount);PackText(n,{r.x+u*.49f,r.y+u*.67f,u*.49f,u*.30f},14,paper,true);}}
        else if(i>=TotalSlots&&i<CraftStart)realmView_.DrawInventoryIcon(int(WornKinds[i-TotalSlots]),icon,{175,188,178,152});
        if(locked)realmView_.DrawInventoryIcon(12,icon,{183,173,154,195});
        if(i>=TotalSlots+4&&i<CraftStart)PackText(WornNames[i-TotalSlots],{r.x+u+4,r.y,u*2.13f,r.height},14,quiet);
        if(i<BeltSlots)PackText(TextFormat("%d",i+1),{r.x+3,r.y,u*.25f,u*.29f},12,quiet);
        if(i==OffhandSlot)PackText("Off hand",{r.x+u+8,r.y,u*2.5f,r.height},16,quiet);
        if(i==p.selected)DrawRectangleRec({r.x+u*.22f,r.y+u-3,u*.56f,2},gold);
    }
    if(!p.ExpandedBench())PackText("Equip an artisan field pack",craft.row(207,26),14,quiet,true);
    int match=p.MatchingRecipe(recipePage_);
    if(match>=0&&!p.Slot(CraftOutput).amount){
        const auto& preview=CraftRecipes()[match];
        auto output=craft.item(CraftOutput);
        realmView_.DrawItem(preview.result,{output.x+output.width*.15f,output.y+output.height*.15f,output.width*.70f,output.height*.70f});
        PackText(TextFormat("%.1f s",preview.seconds),craft.box(195,301,93,56),17,gold,true);
    }
    PackText("Output",craft.box(craft.margin,301,93,56),14,quiet);
    button(craft.action(),p.craftRemaining>0?"Crafting in progress":"Craft",match>=0&&!p.Slot(CraftOutput).amount);
    if(p.craftRemaining>0){
        auto& result=p.Slot(CraftOutput);
        const auto& recipes=CraftRecipes();
        auto found=std::find_if(recipes.begin(),recipes.end(),[&](auto& r){return r.result==result.type;});
        float duration=found==recipes.end()?p.craftRemaining:found->seconds;
        Rectangle bar=craft.row(277,4);bar.width*=std::clamp(1-p.craftRemaining/duration,0.f,1.f);DrawRectangleRec(bar,gold);
        PackText(TextFormat("%.1f s",p.craftRemaining),craft.box(195,301,93,56),17,gold,true);
    }
    const auto& formula=CraftRecipes()[recipePage_];
    DrawRectangleRec(craft.row(365,1),border);
    button(craft.arrow(false),"<",true);button(craft.arrow(true),">",true);
    PackText(BlockName(formula.result),craft.box(craft.margin+44,395,craft.inner-88,33),16,gold,true);
    int count=formula.ingredients[2]==Block::Air?2:4;
    for(int j=0;j<count;++j){
        auto cell=craft.ingredient(j);float inset=cell.height*1.18f;
        realmView_.DrawItem(formula.ingredients[j],{cell.x,cell.y,cell.height,cell.height});
        PackText(BlockName(formula.ingredients[j]),{cell.x+inset,cell.y,cell.width-inset,cell.height},13,quiet);
    }
    PackText("Recipe",craft.row(369,24),14,quiet);
    const char* seconds=TextFormat("%.1f s",formula.seconds);
    auto timing=craft.row(369,24);
    float tw=MeasureTextEx(nameFont_,seconds,14*craft.bounds.width/craft.width,0).x;
    timing.x+=timing.width-tw;timing.width=tw;
    PackText(seconds,timing,14,quiet);
    if(!packMessage_.empty())PackText(packMessage_.c_str(),rect(565,550,340,34),19,gold);
    if(!carried_.amount){
        Stack tip=hover>=0?p.Slot(hover):Stack{};
        if(hover==CraftOutput&&!tip.amount&&match>=0){const auto& output=CraftRecipes()[match];tip={output.result,output.amount};}
        for(int j=0;j<count;++j)if(CheckCollisionPointRec(mouse,craft.ingredient(j)))tip={formula.ingredients[j],1};
        DrawItemTooltip(tip,mouse);
    }
    DrawCarried(mouse);
}
