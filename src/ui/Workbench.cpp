#include "ui/TitleScreen.h"
#include "ui/WorkbenchLayout.h"
#include <algorithm>
#include <cmath>

using namespace wilds;

namespace {
constexpr Color paper{240,232,213,255}, gold{225,184,110,255}, muted{161,179,173,255};
void progressBar(Rectangle bounds,const WorkbenchGrid& grid){
    DrawRectangleRec(bounds,{52,63,63,255});
    bounds.width*=grid.remaining>0&&grid.duration>0?std::clamp(1-grid.remaining/grid.duration,0.f,1.f):1.f;
    DrawRectangleRec(bounds,grid.remaining>0?gold:Color{124,190,155,255});
}
}

void TitleScreen::DrawWorkbench(Vector2 mouse){
    auto& p=realm_->player;
    const auto& grid=*p.station;
    int hover=HoverPack(mouse);
    auto button=[&](Rectangle box,const char* label,bool active){
        PanelSurface(box);
        DrawRectangleLinesEx(box,1,active?gold:muted);
        PackText(label,box,18,active?paper:muted,true);
    };
    const WorkbenchLayout layout(Width(),Height());
    PanelSurface(layout.belt);
    PanelSurface(layout.bag);
    PackText("Inventory",layout.title(),22,paper);
    button(layout.close(),"X",true);
    button(layout.recipes(),"Recipe book",true);
    for(int i=0;i<TotalSlots;++i){
        auto r=PackSlot(i);bool selected=i==hover;
        realmView_.DrawInventoryIcon(23,r);
        DrawRectangleLinesEx(r,selected?2.f:1.f,selected?gold:Color{78,95,94,255});
        auto stack=p.Slot(i);
        if(int add=SpreadPreview(i))stack={carried_.type,stack.amount+add};
        if(stack.amount){
            realmView_.DrawItem(stack.type,{r.x+r.width*.12f,r.y+r.height*.11f,r.width*.76f,r.height*.76f});
            if(stack.amount>1)PackText(TextFormat("%d",stack.amount),{r.x+r.width*.49f,r.y+r.height*.64f,r.width*.48f,r.height*.33f},15,paper,true);
        }
        if(i<BeltSlots)PackText(TextFormat("%d",i+1),{r.x+2,r.y+1,r.width*.24f,r.height*.3f},12,gold,true);
    }
    if(!realmView_.WorkbenchReady(grid)){DrawCarried(mouse);return;}
    int match=p.MatchingRecipe(recipePage_);
    int result=BenchOutput;
    for(int i=BenchStart;i<=result;++i){
        if(!grid.Visible(i-BenchStart))continue;
        if(grid.kiln&&i==result&&(grid.remaining>0||!grid.slots.back().amount))continue;
        const auto quad=realmView_.WorkbenchSlot(grid,i-BenchStart,int(Width()),int(Height()));
        const auto r=PackSlot(i);
        int added=SpreadPreview(i);
        if(grid.anvil||grid.kiln||i==hover||added||i==result){
            auto ink=i==hover?gold:Color{185,164,103,190};
            for(int j=0;j<4;++j)DrawLineEx(quad[j],quad[(j+1)%4],i==hover?2.f:1.f,ink);
        }
        if(added)realmView_.DrawItem(carried_.type,{r.x+r.width*.22f,r.y+r.height*.1f,r.width*.55f,r.height*.62f});
        int amount=grid.slots[i-BenchStart].amount+added;
        if(amount>1&&(i!=result||grid.remaining<=0)){
            Rectangle count{r.x+r.width*.50f,r.y+r.height*.64f,r.width*.48f,r.height*.34f};
            DrawRectangleRec(count,{18,29,30,175});PackText(TextFormat("%d",amount),count,14,paper,true);
        }
        if(i==result||(grid.anvil&&i==BenchStart)){
            auto title=Rectangle{r.x,r.y-r.height*.28f,r.width,r.height*.27f};
            DrawRectangleRec(title,{17,29,31,212});PackText(i==result?"Output":"Blueprint",title,15,paper,true);
        }
    }
    if(grid.kiln){
        for(auto [index,label]:{std::pair{0,"Raw materials"},std::pair{grid.InputCount(),"Fuel"}}){
            auto r=PackSlot(BenchStart+index);
            float scale=PackRect(0,0,1,1).width,height=32*scale;
            auto title=Rectangle{r.x-132*scale,r.y+(r.height-height)*.5f,124*scale,height};
            PanelSurface(title);PackText(label,title,14,paper,true);
        }
        auto temp=PackRect(638,625,100,40);PanelSurface(temp);
        PackText(TextFormat("%.0f °C",grid.Heat()),temp,18,gold,true);
    }
    auto action=PackRect(390,624,234,48);
    if(grid.anvil){
        const char* text=!packMessage_.empty()?packMessage_.c_str():grid.slots.back().amount?"Collect the forged item":
            p.HammerSlot()<0?"A smithing hammer is required":grid.ForgePattern()>=0?"Strike inside the gold band":"Fit the blueprint and bring a smithing hammer";
        PackText(text,PackRect(140,575,745,34),18,gold,true);
    }
    button(action,grid.anvil?(grid.pattern>=0?"Resume forging":"Forge"):grid.kiln?(grid.remaining>0?"Firing":"Fire kiln"):(grid.remaining>0?"Crafting in progress":"Craft"),
           grid.anvil?grid.ForgePattern()>=0&&p.HammerSlot()>=0:grid.kiln?grid.CanFire():match>=0&&!grid.slots.back().amount);
    if(grid.remaining>0){
        progressBar(PackRect(390,675,234,5),grid);
        auto timer=PackRect(grid.kiln?302:632,626,78,43);PanelSurface(timer);PackText(TextFormat("%.1f s",grid.remaining),timer,17,gold,true);
    }
    if(!carried_.amount&&hover>=0){
        Stack tip=p.Slot(hover);
        if(hover==result&&!tip.amount&&match>=0)tip={CraftRecipes()[match].result,CraftRecipes()[match].amount};
        if(!(grid.kiln&&hover==result&&grid.remaining>0))DrawItemTooltip(tip,mouse);
    }
    DrawCarried(mouse);
}

void TitleScreen::DrawForgeMeter(){
    const auto& p=realm_->player;if(!p.forging)return;
    auto& g=*p.forging;
    auto panel=PackRect(393,460,494,76);PanelSurface(panel);
    const char* cue=g.pattern<0?(g.slots.back().amount?"Forging complete":"The blank cracked"):!p.ForgeInReach()?"Approach the anvil":g.sparkAge<.48f?(g.onMark?"Perfect strike":"Missed strike"):"Strike inside the gold band";
    PackText(cue,PackRect(407,465,400,28),18,paper,true);
    auto bar=PackRect(414,503,365,12);DrawRectangleRec(bar,{66,72,76,255});
    float window=g.Window(),x=g.Zone();
    DrawRectangleRec({bar.x+(x-window*.5f)*bar.width,bar.y,window*bar.width,bar.height},gold);
    float tick=bar.x+bar.width*g.Cursor();DrawLineEx({tick,bar.y-4},{tick,bar.y+bar.height+4},3,RAYWHITE);
    auto ring=PackRect(810,467,60,60);Vector2 c{ring.x+ring.width*.5f,ring.y+ring.height*.5f};
    DrawRing(c,ring.width*.37f,ring.width*.47f,0,360,56,muted);
    float done=g.pattern<0?1.f:float(g.hits)/g.Blows();
    if(done>0)DrawRing(c,ring.width*.37f,ring.width*.47f,-90,-90+360*done,56,gold);
    PackText(TextFormat("%d%%",int(done*100)),ring,13,paper,true);
}

void TitleScreen::DrawWorkbenchLabels(std::optional<Rectangle> inspected,const std::optional<Aim>& aim){
    const auto& w=*realm_;
    const auto& stations=w.Workbenches();
    std::optional<Cell> focus;
    Vector3 contact{};
    if(!inspected){
        if(aim&&aim->tumbleweed<0){
            Block part=w.Get(aim->solid.x,aim->solid.y,aim->solid.z);
            if(StationPart(part)){
                focus=BenchAnchor(aim->solid,part);
                contact={aim->solid.x+aim->hitX,aim->solid.y+aim->hitY,aim->solid.z+aim->hitZ};
            }
        }
    }
    struct Label {Cell anchor;const WorkbenchGrid* grid;float distance;};
    std::vector<Label> labels;
    if(focus){
        auto it=stations.find(VoxelWorld::Key(focus->x,focus->y,focus->z));
        labels.push_back({*focus,it==stations.end()?nullptr:it->second.get(),-1});
    }
    for(const auto& [key,grid]:stations){
        if(focus&&grid->anchor==*focus)continue;
        if(!grid->slots.back().amount&&grid->remaining<=0&&grid->pattern<0)continue;
        float dx=grid->anchor.x+.5f-w.player.x,dz=grid->anchor.z+.5f-w.player.z;
        labels.push_back({grid->anchor,grid.get(),dx*dx+dz*dz});
    }
    std::stable_sort(labels.begin(),labels.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
    std::vector<Rectangle> occupied;
    if(inspected)occupied.push_back(*inspected);
    const float scale=PackRect(0,0,1,1).width;
    for(const auto& label:labels){
        auto point=realmView_.WorkbenchLabel(w,label.anchor,int(Width()),int(Height()));
        if(!point&&focus&&*focus==label.anchor)
            point=realmView_.CreatureLabel(contact,int(Width()),int(Height()));
        if(!point)continue;
        auto card=HoloCard(*point,256*scale,70*scale);
        auto overlaps=[&](Rectangle r){return std::any_of(occupied.begin(),occupied.end(),[&](Rectangle other){
            return CheckCollisionRecs(r,other);
        });};
        if(overlaps(card)){
            card=HoloCard(*point,card.width,card.height,true);
            if(overlaps(card))continue;
        }
        occupied.push_back(card);
        DrawHoloLeader(*point,card);PanelSurface(card);
        auto box=[&](float x,float y,float width,float height){
            return Rectangle{card.x+x*scale,card.y+y*scale,width*scale,height*scale};
        };
        const auto* grid=label.grid;
        Block station=StationItem(w.Get(label.anchor.x,label.anchor.y,label.anchor.z));
        bool timed=grid&&grid->remaining>0,forging=grid&&grid->pattern>=0;
        Stack output=grid?grid->slots.back():Stack{};
        bool ready=output.amount>0&&!timed;
        auto icon=box(9,9,42,42);
        DrawRectangleRec(icon,{23,35,36,242});DrawRectangleLinesEx(icon,1,{162,135,92,240});
        realmView_.DrawItem(ready?output.type:station,icon);
        PackText(BlockName(station),box(59,6,189,22),18,paper);
        const char* status=Tr("Ready to use");
        if(forging)status=TextFormat("%s  %d/%d",Tr("Forging"),grid->hits,grid->Blows());
        else if(timed)status=TextFormat("%s  %.1f s",Tr(grid->kiln?"Firing":"Crafting in progress"),grid->remaining);
        else if(ready)status=TextFormat("%s · %s",Tr("Craft complete"),Tr(BlockName(output.type)));
        if(timed){
            const float elapsed=std::max(0.f,grid->duration-grid->remaining);
            DrawCursorTile(189+int(elapsed*8)%8,box(59,33,16,16));
        }
        PackText(status,timed?box(80,31,167,21):box(59,31,188,21),14,gold);
        if(timed||ready)progressBar(box(9,59,238,4),*grid);
        else if(forging){
            auto bar=box(9,59,238,4);
            DrawRectangleRec(bar,{52,63,63,255});
            bar.width*=float(grid->hits)/grid->Blows();DrawRectangleRec(bar,gold);
        }
    }
}
