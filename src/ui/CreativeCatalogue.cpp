#include "ui/TitleScreen.h"
#include "core/UiText.h"
#include <algorithm>
#include <cmath>
#include <string_view>

using namespace wilds;
namespace {
enum class Category { All, Terrain, Masonry, BuildingShapes, Woodland, Vegetation, IceFluids, Ores, Materials, Tools, Gear, Creatures };
struct Tab { Category id; const char* label; Block item; int icon=-1; };
constexpr Tab tabs[]={
    {Category::All,"All items",Block::Air,14},{Category::Terrain,"Terrain",Block::Grass},
    {Category::Masonry,"Building blocks",Block::Flagstone},{Category::BuildingShapes,"Planks, slabs and stairs",StairItem(0)},
    {Category::Woodland,"Trees and timber",Block::Wood},
    {Category::Vegetation,"Vegetation",Block::Fern},{Category::IceFluids,"Ice and fluids",BlueIce},
    {Category::Ores,"Ore deposits",MineralBlock(CoalIndex)},{Category::Materials,"Crafting materials",RawMineral(0)},
    {Category::Tools,"Tools and buckets",IronPickaxe},{Category::Gear,"Equipment",Block::Air,19},
    {Category::Creatures,"Creatures",GoblinEgg}
};
constexpr int columns=8,rows=4,tabTop=177,tabStep=34,tabHeight=30;
constexpr int visibleTabs=10,maxTabOffset=std::max(0,int(std::size(tabs))-visibleTabs);
Category category(Block b){
    if(StationPart(b)||b==Cobblestone)return Category::Masonry;
    if(b>=StoneFragments&&b<=LastItem&&!ToolFor(b))return Category::Materials;
    if(IsStair(b)||IsSlab(b)||b==WoodPlanks)return Category::BuildingShapes;
    if(EggFor(b)||IsDragonEgg(b)||b==DragonTreat)return Category::Creatures;
    if(ToolFor(b)||IsWoodBucket(b))return Category::Tools;
    if(IsGear(b))return Category::Gear;
    if(MineralIndex(b)>=0)return Category::Ores;
    if(RawIndex(b)>=0||ChipIndex(b)>=0||IsDesertIngredient(b))return Category::Materials;
    if(IsPlant(b)||IsCactus(b))return Category::Vegetation;
    if(IsTrunk(b)||TreePart(b)||IsCanopy(b))return Category::Woodland;
    if(IsIce(b)||b==Block::Water||b==TerrainLava)return Category::IceFluids;
    if(b==Block::Flagstone||b==Block::Carved||IsTorch(b))return Category::Masonry;
    return Category::Terrain;
}
std::string searchKey(const char* value){
    static constexpr std::u32string_view groups[]={U"aàáảãạăằắẳẵặâầấẩẫậAÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬ",
        U"eèéẻẽẹêềếểễệEÈÉẺẼẸÊỀẾỂỄỆ",U"iìíỉĩịIÌÍỈĨỊ",U"oòóỏõọôồốổỗộơờớởỡợOÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢ",
        U"uùúủũụưừứửữựUÙÚỦŨỤƯỪỨỬỮỰ",U"yỳýỷỹỵYỲÝỶỸỴ",U"dđDĐ"};
    std::string result;
    while(*value){
        int bytes=0,c=GetCodepointNext(value,&bytes);value+=bytes;
        for(auto group:groups)if(group.find(char32_t(c))!=group.npos){c=group.front();break;}
        if(c>='A'&&c<='Z')c+='a'-'A';
        int n=0;const char* chars=CodepointToUTF8(c,&n);result.append(chars,n);
    }
    return result;
}
}
std::vector<Block> TitleScreen::CatalogueItems()const{
    std::vector<Block> items;
    auto term=searchKey(itemQuery_.c_str());
    auto add=[&](Block b){
        if(catalogueTab_&&category(b)!=tabs[catalogueTab_].id)return;
        const char* name=BlockName(b);
        if(!term.empty()&&searchKey(Tr(name)).find(term)==std::string::npos&&searchKey(name).find(term)==std::string::npos)return;
        items.push_back(b);
    };
    for(int i=1;i<int(Block::BranchE);++i)if(Block(i)!=Block::Shrine)add(Block(i));
    for(auto a:WorkshopAssets)if(!ToolFor(a.item))add(a.item);
    add(ForgePlan);
    for(int id=int(Sandstone);id<=int(RiverClay);++id){add(Block(id));add(SlabFor(Block(id)));}
    add(TerrainLava);add(TorchItem);add(CactusStem);add(CactusCrown);add(CactusArm);add(CactusFlower);add(CactusFruit);add(StickItem);add(SandSlab);add(FloweringCrown);add(FruitingCrown);
    for(int i=OriginalPlants;i<PlantCount;++i)add(PlantBlock(i));
    for(int id=int(FirstTerrainSlab);id<=int(LastTerrainSlab);++id)add(Block(id));
    for(int i=0;i<SlabKinds;++i)add(SlabState(BottomSlab(i),SlabForm::West));
    for(int i=0;i<int(Gear::Count);++i)add(GearItem(Gear(i)));
    for(auto species:{TreeSpecies::Fir,TreeSpecies::Elder,TreeSpecies::Cherry})for(int part:{0,1,2,14})add(ForestPiece(species,part));
    for(auto ice:{FragileIce,PackedIce,BlueIce,CrystalIce}){add(ice);add(SlabFor(ice));}
    add(Block::BranchE);add(Block::RootE);add(WoodPlanks);
    for(int i=0;i<int(std::size(StairMaterials));++i)add(StairItem(i));
    for(int i=0;i<MineralCount;++i){
        if(MineralBlock(i)!=Block::Ore)add(MineralBlock(i));
        add(RawMineral(i));add(MineralChip(i));
    }
    add(DragonTreat);add(WoodBucket);add(WaterBucket(Full));for(auto& tool:Tools)add(tool.id);
    for(const auto& egg:SpawnEggs)add(egg.item);
    for(int i=0;i<DragonCount;++i)add(DragonSpawnItem(i));
    for(int i=0;i<HatchCount;++i)add(DragonHatchItem(i));
    return items;
}
void TitleScreen::UpdateCatalogue(Vector2 mouse){
    bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    auto hit=[&](Rectangle r){return click&&CheckCollisionPointRec(mouse,r);};
    auto sound=[&](){audio_.Play(GameAudio::UI,.52f);};
    if(hit(PackRect(775,111,218,48))){
        catalogue_=searchFocus_=scrollDrag_=false;EndPackGesture();sound();return;
    }
    if(hit(PackRect(474,112,279,46))){searchFocus_=true;sound();}
    else if(click)searchFocus_=false;
    if(searchFocus_){
        for(int ch=GetCharPressed();ch;ch=GetCharPressed())InputCharacter(ch);
        if(IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE)){
            if(!itemQuery_.empty()){size_t n=itemQuery_.size()-1;while(n&&(static_cast<unsigned char>(itemQuery_[n])&0xc0)==0x80)--n;itemQuery_.resize(n);}
            catalogueRow_=0;
        }
        if(IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(KEY_ENTER))searchFocus_=false;
    }else if(Pressed(KEY_ESCAPE)||controls_.GameInput(Controls::Inventory)){ReturnToGame();return;}
    const Rectangle sidebar=PackRect(188,tabTop,217,visibleTabs*tabStep);
    const Rectangle tabTrack=PackRect(393,tabTop,11,visibleTabs*tabStep-4);
    bool overSidebar=CheckCollisionPointRec(mouse,sidebar);
    float wheel=GetMouseWheelMove();
    if(overSidebar){
        tabWheel_-=wheel;
        int step=int(tabWheel_);
        tabWheel_-=step;
        tabOffset_=std::clamp(tabOffset_+step,0,maxTabOffset);
        if(!searchFocus_)tabOffset_=std::clamp(tabOffset_+int(IsKeyPressed(KEY_DOWN))-int(IsKeyPressed(KEY_UP))+
            visibleTabs*(int(IsKeyPressed(KEY_PAGE_DOWN))-int(IsKeyPressed(KEY_PAGE_UP))),0,maxTabOffset);
    }
    float tabThumb=tabTrack.height*visibleTabs/std::size(tabs);
    if(hit(tabTrack)){
        float thumbTop=tabTrack.y+(tabTrack.height-tabThumb)*tabOffset_/std::max(1,maxTabOffset);
        tabGrab_=mouse.y>=thumbTop&&mouse.y<thumbTop+tabThumb?mouse.y-thumbTop:tabThumb*.5f;
        tabDrag_=true;
    }
    if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))tabDrag_=false;
    if(tabDrag_&&maxTabOffset>0){
        tabOffset_=std::clamp(int(std::round((mouse.y-tabTrack.y-tabGrab_)/(tabTrack.height-tabThumb)*maxTabOffset)),0,maxTabOffset);
        return;
    }
    for(int i=tabOffset_;i<std::min(int(std::size(tabs)),tabOffset_+visibleTabs);++i)if(hit(PackRect(191,tabTop+(i-tabOffset_)*tabStep,199,tabHeight))){
        catalogueTab_=i;catalogueRow_=0;packMessage_.clear();sound();return;
    }
    const auto list=CatalogueItems();
    int maxRow=std::max(0,(int(list.size())+columns-1)/columns-rows);
    auto grid=PackRect(418,203,612,293);auto track=PackRect(1036,203,16,288);
    if(CheckCollisionPointRec(mouse,grid)||CheckCollisionPointRec(mouse,track))catalogueRow_-=int(wheel);
    if(!searchFocus_&&!overSidebar)catalogueRow_+=int(IsKeyPressed(KEY_DOWN))-int(IsKeyPressed(KEY_UP))+
        rows*(int(IsKeyPressed(KEY_PAGE_DOWN))-int(IsKeyPressed(KEY_PAGE_UP)));
    if(hit(track))scrollDrag_=true;
    if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))scrollDrag_=false;
    if(scrollDrag_&&maxRow>0){
        float thumb=track.height*rows/(maxRow+rows);
        catalogueRow_=int(std::round((mouse.y-track.y-thumb*.5f)/(track.height-thumb)*maxRow));
    }
    catalogueRow_=std::clamp(catalogueRow_,0,maxRow);
    if(searchFocus_||scrollDrag_)return;
    Block sample=Block::Air;
    for(int i=0;i<columns*rows&&catalogueRow_*columns+i<int(list.size());++i){
        if(CheckCollisionPointRec(mouse,PackRect(418+i%columns*76,203+i/columns*73,69,65))){
            sample=list[catalogueRow_*columns+i];break;
        }
    }
    int hover=CheckCollisionPointRec(mouse,PackRect(344,555,55,52))?OffhandSlot:-1;
    for(int i=0;i<BeltSlots;++i)if(CheckCollisionPointRec(mouse,PackRect(420+i*65,555,55,52))){
        hover=i;
        if(click)realm_->player.selected=i;
        break;
    }
    UpdateSlotPointer(hover,!CheckCollisionPointRec(mouse,PackRect(160,82,926,552)),sample);
}
void TitleScreen::DrawCatalogue(Vector2 mouse){
    constexpr Color paper{241,232,209,255},gold{220,180,114,255},quiet{165,179,174,255},line{75,91,90,255};
    auto rect=[&](float x,float y,float w,float h){return PackRect(x,y,w,h);};
    PanelSurface(rect(160,82,926,552));
    PackText("Creative catalogue",rect(190,108,270,51),29,paper);
    auto search=rect(474,112,279,46);DrawRectangleRec(search,{17,25,28,255});DrawRectangleLinesEx(search,1,searchFocus_?gold:line);
    realmView_.DrawInventoryIcon(13,rect(486,124,21,21));
    std::string query=itemQuery_;if(searchFocus_&&std::fmod(GetTime(),1.)<.55)query+="|";
    PackText(itemQuery_.empty()&&!searchFocus_?"Search items":query.c_str(),rect(516,112,228,46),16,quiet);
    auto bag=rect(775,111,218,48);DrawRectangleLinesEx(bag,1,gold);
    realmView_.DrawInventoryIcon(11,rect(789,121,27,27));PackText("Inventory",rect(826,111,151,48),18,paper);
    for(int i=tabOffset_;i<std::min(int(std::size(tabs)),tabOffset_+visibleTabs);++i){
        int y=tabTop+(i-tabOffset_)*tabStep;
        auto box=rect(191,y,199,tabHeight);bool active=i==catalogueTab_;
        DrawRectangleRec(box,active?Color{78,65,45,255}:Color{31,42,44,255});DrawRectangleLinesEx(box,1,active?gold:line);
        auto symbol=rect(199,y+3,23,23);
        if(tabs[i].icon>=0)realmView_.DrawInventoryIcon(tabs[i].icon,symbol);
        else realmView_.DrawItem(tabs[i].item,symbol);
        PackText(tabs[i].label,rect(232,y,151,tabHeight),15,active?paper:quiet);
    }
    auto tabTrack=rect(395,tabTop,6,visibleTabs*tabStep-4);
    DrawRectangleRec(tabTrack,{16,24,27,255});
    float tabThumb=tabTrack.height*visibleTabs/std::size(tabs);
    float tabY=tabTrack.y+(tabTrack.height-tabThumb)*tabOffset_/std::max(1,maxTabOffset);
    DrawRectangleRec({tabTrack.x,tabY,tabTrack.width,tabThumb},maxTabOffset?gold:line);
    auto list=CatalogueItems();int maxRow=std::max(0,(int(list.size())+columns-1)/columns-rows);
    int start=std::clamp(catalogueRow_,0,maxRow)*columns;
    Stack tip{};
    if(list.empty())PackText("No matching items",rect(419,247,594,55),20,quiet,true);
    for(int i=0;i<columns*rows&&start+i<int(list.size());++i){
        auto r=rect(418+i%columns*76,203+i/columns*73,69,65);
        bool over=CheckCollisionPointRec(mouse,r);Block b=list[start+i];
        realmView_.DrawInventoryIcon(23,r);DrawRectangleLinesEx(r,over?2:1,over?gold:line);
        realmView_.DrawItem(b,{r.x+r.width*.17f,r.y+r.height*.12f,r.width*.67f,r.height*.74f});
        if(over)tip={b,1};
    }
    auto track=rect(1036,203,9,288);
    DrawRectangleRec(track,{16,24,27,255});
    float thumb=track.height*rows/(rows+maxRow),dy=maxRow?(track.height-thumb)*catalogueRow_/maxRow:0;
    DrawRectangleRec({track.x,track.y+dy,track.width,thumb},maxRow?gold:line);
    PackText(packMessage_.c_str(),rect(418,501,617,37),18,gold);
    PackText("Off hand",rect(191,555,143,46),19,quiet);
    PackText("Hotbar",rect(420,526,180,26),16,quiet);
    for(int cell=-1;cell<BeltSlots;++cell){
        const int i=cell<0?OffhandSlot:cell;
        auto r=rect(cell<0?344:420+cell*65,555,55,52);auto s=realm_->player.Slot(i);
        realmView_.DrawInventoryIcon(23,r);DrawRectangleLinesEx(r,i==realm_->player.selected?2:1,i==realm_->player.selected?gold:line);
        if(int added=SpreadPreview(i))s={carried_.type,s.amount+added};
        if(CheckCollisionPointRec(mouse,r))tip=s;
        if(s.amount)realmView_.DrawItem(s.type,{r.x+r.width*.19f,r.y+r.height*.14f,r.width*.63f,r.height*.67f});
        if(s.amount>1)PackText(TextFormat("%d",s.amount),{r.x+r.width*.52f,r.y+r.height*.67f,r.width*.45f,r.height*.3f},14,paper,true);
    }
    if(carried_.amount)DrawCarried(mouse);else DrawItemTooltip(tip,mouse);
}
