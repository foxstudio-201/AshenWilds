#include "ui/TitleScreen.h"
#include "ui/WorkbenchLayout.h"
#include "world/KilnRecipes.h"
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
};
}

void TitleScreen::OpenPack(){
    realm_->player.forging.reset();
    recipeBook_=false;recipeScroll_=0;recipeGroup_=0;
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
    if(page_==Page::Inventory){StowCarried();realm_->player.station.reset();}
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
    if(realm_->player.station){
        if(i>=BenchStart){
            auto points=realmView_.WorkbenchSlot(*realm_->player.station,i-BenchStart,int(Width()),int(Height()));
            float x=points[0].x,y=points[0].y,right=x,bottom=y;
            for(auto v:points){x=std::min(x,v.x);y=std::min(y,v.y);right=std::max(right,v.x);bottom=std::max(bottom,v.y);}
            return {x,y,right-x,bottom-y};
        }
        if(i<TotalSlots)return WorkbenchLayout(Width(),Height()).slot(i);
        return {};
    }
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
    const WorkbenchLayout layout(Width(),Height());
    for(int i=0;i<realm_->player.SlotCount();++i){
        if(realm_->player.station&&i>=TotalSlots&&i<BenchStart)continue;
        if(i>=TotalSlots&&i<CraftStart&&(i>=TotalSlots+4)!=artifacts_)continue;
        if(realm_->player.station&&i>=BenchStart){
            if(!realmView_.WorkbenchReady(*realm_->player.station)||
               CheckCollisionPointRec(mouse,layout.belt)||CheckCollisionPointRec(mouse,layout.bag))break;
            const auto& grid=*realm_->player.station;
            if(!grid.Visible(i-BenchStart)||(grid.kiln&&i==BenchOutput&&(grid.remaining>0||!grid.slots.back().amount)))continue;
            auto q=realmView_.WorkbenchSlot(*realm_->player.station,i-BenchStart,int(Width()),int(Height()));
            if(CheckCollisionPointTriangle(mouse,q[0],q[1],q[2])||CheckCollisionPointTriangle(mouse,q[0],q[2],q[3]))return i;
        }else if(CheckCollisionPointRec(mouse,PackSlot(i)))return i;
    }
    return -1;
}
void TitleScreen::EndPackGesture(){
    dragButton_=-1;pickedFrom_=-1;spreadSlots_.clear();
    quickSweep_=false;sweptSlots_.clear();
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
bool TitleScreen::QuickTransfer(int source){
    auto& p=realm_->player;
    if(source<0||!p.CanRemove(source)||!p.Slot(source).amount)return false;
    const Block type=p.Slot(source).type;
    if(!p.station&&!catalogue_&&source<TotalSlots&&IsGear(type)){
        for(int slot=TotalSlots;slot<CraftStart;++slot)if(p.Transfer(source,slot)){
            scene_.SetAppearance(WornLook());
            return true;
        }
    }
    int first=source<BeltSlots?BeltSlots:0;
    int end=source<BeltSlots||source>=TotalSlots?TotalSlots:BeltSlots;
    if(p.station&&source<TotalSlots){
        first=BenchStart;
        end=BenchOutput;
    }
    bool changed=false;
    for(int pass=0;pass<2;++pass){
        for(int slot=first;slot<end&&p.Slot(source).amount;++slot){
            const auto& dest=p.Slot(slot);
            if(pass==0?(dest.amount&&dest.type==type):!dest.amount){
                if(p.Transfer(source,slot))changed=true;
            }
        }
    }
    if(changed&&source>=TotalSlots&&source<CraftStart)scene_.SetAppearance(WornLook());
    return changed;
}
void TitleScreen::UpdateSlotPointer(int hover,bool outside,Block catalogueItem){
    auto& p=realm_->player;
    const auto equipment=p.fittings;
    auto sound=[&](){audio_.Play(GameAudio::UI,.52f);};
    const bool shift=IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);
    if(!carried_.amount&&dragButton_<0&&shift&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&
       (hover>=0||catalogueItem!=Block::Air))quickSweep_=true;
    if(quickSweep_){
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))EndPackGesture();
        else if(shift){
            // Catalogue samples have distinct identities even if the list scrolls during a drag.
            const int key=catalogueItem==Block::Air?hover:-2-int(catalogueItem);
            if(key!=-1&&sweptSlots_.insert(key).second){
                bool changed=catalogueItem==Block::Air?QuickTransfer(hover):
                    p.Store(catalogueItem,MaxStackFor(catalogueItem),0)>0;
                if(changed){packMessage_.clear();sound();}
            }
        }
        return;
    }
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
                if(button==MOUSE_BUTTON_LEFT&&carried_.amount){
                    carried_={};carryOrigin_=-1;EndPackGesture();sound();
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
                if(catalogueItem!=Block::Air&&pickedFrom_>=0&&dragButton_==MOUSE_BUTTON_LEFT){
                    carried_={};
                    carryOrigin_=-1;
                    changed=true;
                }else if(outside){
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
    auto& p=realm_->player;
    bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    auto hit=[&](Rectangle r){return click&&CheckCollisionPointRec(mouse,r);};
    const WorkbenchLayout layout(Width(),Height());
    if(hit(p.station&&!recipeBook_?layout.close():PackRect(1228,32,38,38))){ReturnToGame();return;}
    if(recipeBook_){
        if(controls_.GameInput(Controls::Inventory)||Pressed(KEY_ESCAPE)){ReturnToGame();return;}
        RecipeBook(mouse,false);return;
    }
    if(dragonRoster_){UpdateDragonCards(mouse);return;}
    if(hit(p.station?layout.recipes():PackRect(771,34,186,42))){StowCarried();recipeBook_=true;recipeScroll_=0;return;}
    if(!p.station&&hit(PackRect(975,34,245,42))){
        StowCarried();EndPackGesture();dragonRoster_=true;searchFocus_=false;return;
    }
    if(catalogue_){UpdateCatalogue(mouse);return;}
    if(controls_.GameInput(Controls::Inventory)||Pressed(KEY_ESCAPE)){ReturnToGame();return;}
    int hover=HoverPack(mouse);
    auto sound=[&](){audio_.Play(GameAudio::UI,.52f);};
    if(!p.station&&hit(PackRect(267,141,46,39))){artifacts_=!artifacts_;EndPackGesture();packFocus_=9;sound();return;}
    if(!p.station&&recipe_.mode==Mode::Creative&&hit(PackRect(736,137,175,41))){catalogue_=true;EndPackGesture();sound();return;}
    CraftPanel craft{PackRect(950,112,310,506)};
    if(hit(p.station?PackRect(390,624,234,48):craft.action())){
        if(p.station&&!realmView_.WorkbenchReady(*p.station))return;
        if(p.station&&p.station->anvil){
            if(p.BeginForge()){ReturnToGame();sound();}
            else if(p.HammerSlot()<0)packMessage_="A smithing hammer is required";
            else packMessage_=p.station->ForgePattern()<0?"Check blueprint and materials":"Approach the anvil";
            return;
        }
        if(p.BeginCraft(recipePage_)){if(p.station&&p.station->kiln){auto a=p.station->anchor;audio_.IgniteKiln({a.x+.5f,a.y+.6f,a.z+.5f});}else sound();packMessage_.clear();}return;
    }
    bool outside=p.station?false:
        !CheckCollisionPointRec(mouse,PackRect(20,112,1240,506));
    UpdateSlotPointer(hover,outside);
    int dx=int(Pressed(KEY_RIGHT))-int(Pressed(KEY_LEFT)),dy=int(Pressed(KEY_DOWN))-int(Pressed(KEY_UP));
    if(dx||dy){
        if(p.station){
            auto origin=PackSlot(packFocus_);
            float nearest=Width()+Height()*4;
            for(int i=0;i<p.SlotCount();++i){
                if(i>=TotalSlots&&(i<BenchStart||!realmView_.WorkbenchReady(*p.station)))continue;
                auto r=PackSlot(i);
                float x=(r.x+r.width*.5f)-(origin.x+origin.width*.5f);
                float y=(r.y+r.height*.5f)-(origin.y+origin.height*.5f);
                float along=x*dx+y*dy,across=std::abs(x*dy-y*dx);
                if(along<=1||across>along)continue;
                float score=along+3*across;
                if(score<nearest){nearest=score;packFocus_=i;}
            }
        }else{
            int visual=(packFocus_+TotalSlots-BeltSlots)%TotalSlots;
            packFocus_=((visual+dx+9*dy+TotalSlots)%TotalSlots+BeltSlots)%TotalSlots;
        }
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
    auto& p=realm_->player;
    if(p.station&&!recipeBook_){DrawWorkbench(mouse);return;}
    DrawRectangleRec({0,0,Width(),Height()},{7,12,16,166});
    auto close=PackRect(1228,32,38,38);PanelSurface(close);PackText("X",close,19,paper,true);
    if(recipeBook_){RecipeBook(mouse,true);return;}
    if(dragonRoster_){DrawDragonCards();return;}
    auto bookButton=PackRect(771,34,186,42);
    if(!p.station){PanelSurface(bookButton);PackText("Recipe book",bookButton,18,gold,true);
        auto dragonButton=PackRect(975,34,245,42);PanelSurface(dragonButton);PackText("My dragons",dragonButton,20,gold,true);}
    if(catalogue_){DrawCatalogue(mouse);return;}
    int hover=HoverPack(mouse);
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
    for(int i=0;i<p.SlotCount();++i){
        if(i>=TotalSlots&&i<CraftStart&&(i>=TotalSlots+4)!=artifacts_)continue;
        Rectangle r=PackSlot(i);Stack s=p.Slot(i);
        if(int added=SpreadPreview(i))s={carried_.type,s.amount+added};
        realmView_.DrawInventoryIcon(23,r);
        DrawRectangleLinesEx(r,(i==hover||i==packFocus_)?2:1,(i==hover||i==packFocus_)?gold:border);
        float u=r.width;Rectangle icon{r.x+u*.15f,r.y+u*(i>=CraftStart?.15f:.12f),u*.70f,u*.70f};
        if(s.amount){realmView_.DrawItem(s.type,icon);
            if(s.amount>1){const char* n=TextFormat("%d",s.amount);PackText(n,{r.x+u*.49f,r.y+u*.67f,u*.49f,u*.30f},14,paper,true);}}
        else if(i>=TotalSlots&&i<CraftStart)realmView_.DrawInventoryIcon(int(WornKinds[i-TotalSlots]),icon,{175,188,178,152});
        if(i>=TotalSlots+4&&i<CraftStart)PackText(WornNames[i-TotalSlots],{r.x+u+4,r.y,u*2.13f,r.height},14,quiet);
        if(i<BeltSlots)PackText(TextFormat("%d",i+1),{r.x+3,r.y,u*.25f,u*.29f},12,quiet);
        if(i==OffhandSlot)PackText("Off hand",{r.x+u+8,r.y,u*2.5f,r.height},16,quiet);
        if(i==p.selected)DrawRectangleRec({r.x+u*.22f,r.y+u-3,u*.56f,2},gold);
    }
    int match=p.MatchingRecipe(recipePage_);
    int outputIndex=p.OutputSlot();auto output=PackSlot(outputIndex);
    float remaining=p.CraftTime();
    if(match>=0&&!p.Slot(outputIndex).amount){
        const auto& preview=CraftRecipes()[match];
        realmView_.DrawItem(preview.result,{output.x+output.width*.16f,output.y+output.height*.16f,output.width*.68f,output.height*.68f});
    }
    auto action=craft.action();
    button(action,remaining>0?"Crafting in progress":"Craft",match>=0&&!p.Slot(outputIndex).amount);
    auto title=craft.box(craft.margin,301,93,56);
    PackText("Output",title,17,quiet);
    if(remaining>0){
        auto time=craft.box(195,301,93,56);
        PackText(TextFormat("%.1f s",remaining),time,18,gold,true);
    }
    if(!packMessage_.empty())PackText(packMessage_.c_str(),rect(565,550,340,34),19,gold);
    if(!carried_.amount){
        Stack tip=hover>=0?p.Slot(hover):Stack{};
        if(hover==outputIndex&&!tip.amount&&match>=0){const auto& r=CraftRecipes()[match];tip={r.result,r.amount};}
        DrawItemTooltip(tip,mouse);
    }
    DrawCarried(mouse);
}

void TitleScreen::RecipeBook(Vector2 mouse,bool draw){
    const auto& recipes=CraftRecipes();
    const char* groups[]={"All items","Crafting materials","Tools and buckets","Equipment","Building blocks"};
    auto group=[](Block b){
        if(IsGear(b))return 3;
        if(ToolFor(b)||IsWoodBucket(b))return 2;
        if(StationPart(b)||b==WoodPlanks||IsStair(b)||IsSlab(b)||b==Block::Flagstone)return 4;
        return 1;
    };
    auto hit=[&](Rectangle r){return !draw&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(mouse,r);};
    auto button=[&](Rectangle r,const char* name,bool active){
        if(!draw)return;
        DrawRectangleRec(r,active?Color{89,69,40,255}:Color{32,44,46,255});
        DrawRectangleLinesEx(r,1,active?gold:border);PackText(name,r,17,active?paper:quiet,true);
    };
    if(draw){
        PanelSurface(PackRect(132,77,1016,556));
        PackText("Recipe book",PackRect(159,93,410,44),29,paper);
    }
    auto back=PackRect(944,96,176,36);
    if(hit(back)){recipeBook_=false;return;}
    button(back,"Back to inventory",false);
    if(realm_->player.station&&realm_->player.station->anvil){
        if(draw){
            PackText("Forge blueprint",PackRect(159,162,650,46),25,gold);
            PackText("Iron plate: 1 iron ingot",PackRect(159,240,780,40),20,paper);
            PackText("Steel plate: 1 iron ingot and 1 coal",PackRect(159,300,780,40),20,paper);
            PackText("Hammer: 2 iron ingots and 1 cut stick",PackRect(159,360,780,40),20,paper);
            PackText("Fit the blueprint and bring a smithing hammer",PackRect(159,435,810,44),19,gold);
        }
        return;
    }
    if(realm_->player.station&&realm_->player.station->kiln){
        if(!draw)return;
        PackText(realm_->player.station->steel?"Steel furnace":"Earthenware kiln",PackRect(158,160,445,42),23,gold);
        for(size_t i=0;i<std::size(KilnRecipes);++i){
            int y=232+int(i)*90;
            auto [raw,product,seconds]=KilnRecipes[i];
            realmView_.DrawItem(raw,PackRect(170,y,62,62));
            PackText(BlockName(raw),PackRect(247,y,220,62),18,paper);
            PackText(">",PackRect(482,y,52,62),21,gold,true);
            realmView_.DrawItem(product,PackRect(556,y,62,62));
            PackText(BlockName(product),PackRect(640,y,286,62),18,paper);
        }
        PackText("Fuel",PackRect(158,445,170,38),21,gold);
        PackText("Sticks: 1 | Logs or planks: 2 | Coal: 4",PackRect(158,491,832,36),18,paper);
        return;
    }
    for(int i=0;i<5;++i){
        auto r=PackRect(158+i*192,150,183,36);
        if(hit(r)){recipeGroup_=i;recipeScroll_=0;}
        button(r,groups[i],recipeGroup_==i);
    }
    std::vector<int> entries;
    for(int i=0;i<int(recipes.size());++i)if(!recipeGroup_||group(recipes[i].result)==recipeGroup_)entries.push_back(i);
    constexpr int rows=7;
    int last=std::max(0,(int(entries.size())+1)/2-rows);
    auto up=PackRect(158,570,51,34),down=PackRect(650,570,51,34);
    if(!draw){
        int step=int(hit(down))-int(hit(up));
        if(CheckCollisionPointRec(mouse,PackRect(150,195,556,410)))step-=int(GetMouseWheelMove());
        recipeScroll_=std::clamp(recipeScroll_+step,0,last);
    }
    button(up,"<",recipeScroll_>0);button(down,">",recipeScroll_<last);
    int show=-1;
    for(int k=0;k<rows*2;++k){
        int at=recipeScroll_*2+k;if(at>=int(entries.size()))break;
        int index=entries[at];const auto& r=recipes[index];
        auto slot=PackRect(158+(k%2)*275,205+(k/2)*50,264,44);
        bool hover=CheckCollisionPointRec(mouse,slot);
        if(hover)show=index;
        if(hit(slot))recipePage_=index;
        if(draw){
            DrawRectangleRec(slot,hover?Color{75,66,49,255}:Color{28,41,43,255});
            DrawRectangleLinesEx(slot,1,hover?gold:border);
            auto icon=slot;icon.width=icon.height;realmView_.DrawItem(r.result,icon);
            slot.x+=icon.width;slot.width-=icon.width;PackText(BlockName(r.result),slot,16,paper);
        }
    }
    if(!draw)return;
    if(show<0&&std::find(entries.begin(),entries.end(),recipePage_)!=entries.end())show=recipePage_;
    if(show<0&&!entries.empty())show=entries.front();
    if(show<0)return;
    const auto& r=recipes[show];PanelSurface(PackRect(728,202,390,402));
    PackText(BlockName(r.result),PackRect(748,215,350,38),23,gold);
    PackText(TextFormat("×%d   ·   %.1f s",r.amount,r.seconds),PackRect(748,255,335,28),17,paper);
    int width=r.width;float side=width>2?26.f:50.f;
    int cells=width*width;
    while(cells>width&&std::all_of(r.ingredients.begin()+cells-width,r.ingredients.begin()+cells,[](Block b){return b==Block::Air;}))cells-=width;
    for(int i=0;i<cells;++i){
        auto slot=PackRect(748+(i%width)*(side+2),292+(i/width)*(side+2),side,side);
        DrawRectangleRec(slot,{29,44,46,255});DrawRectangleLinesEx(slot,1,border);
        if(r.ingredients[i]==Block::Air)continue;
        realmView_.DrawItem(r.ingredients[i],slot);
        if(r.Need(i)>1)PackText(TextFormat("%d",r.Need(i)),{slot.x+slot.width*.55f,slot.y+slot.height*.58f,slot.width*.4f,slot.height*.39f},15,paper,true);
    }
    std::vector<std::pair<Block,int>> totals;
    for(int i=0;i<36;++i)if(r.ingredients[i]!=Block::Air){
        auto pos=std::find_if(totals.begin(),totals.end(),[&](auto v){return v.first==r.ingredients[i];});
        if(pos==totals.end())totals.emplace_back(r.ingredients[i],r.Need(i));else pos->second+=r.Need(i);
    }
    float y=width>2?473.f:411.f;
    for(auto [b,n]:totals){
        const char* label=b==WoodAxe?"Any axe":b==Block::Wood?"Any whole log":BlockName(b);
        std::string line=std::string(Tr(label))+"  ×"+std::to_string(n);
        if(ToolFor(b))line+="  · "+std::string(Tr("1 durability"));
        PackText(line.c_str(),PackRect(748,y,349,26),16,quiet);y+=27.f;
    }
    PackText(r.width>2?"Requires workbench":r.shaped?"Use the shown arrangement":"Any arrangement",
             PackRect(748,554,350,32),15,gold);
}
