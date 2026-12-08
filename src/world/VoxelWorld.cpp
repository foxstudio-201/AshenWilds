#include "world/VoxelWorld.h"
#include "world/KilnRecipes.h"
#include "world/Atmosphere.h"
#include "world/Overworld263.h"
#include "world/Ecology.h"
#include "world/ForestLayouts.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <utility>

namespace wilds {
uint32_t Hash(int x,int z,uint32_t seed) {
    uint32_t v=uint32_t(x)*0x8da6b343u ^ uint32_t(z)*0xd8163841u ^ seed;
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}
float TerrainNoise(float x,float z,uint32_t seed) {
    int ix=int(std::floor(x)),iz=int(std::floor(z));
    float u=x-ix,v=z-iz;u=u*u*(3-2*u);v=v*v*(3-2*v);
    auto value=[&](int a,int b){return float(Hash(a,b,seed)&65535)/65535.f;};
    return std::lerp(std::lerp(value(ix,iz),value(ix+1,iz),u),std::lerp(value(ix,iz+1),value(ix+1,iz+1),u),v);
}
namespace {
constexpr auto forestMeshParts=[]{
    std::array<int,TreeLinkCount> parts{};
    for(int part=2;part<SpeciesStates+ExtendedForestStates;part+=4)
        parts[(int(BranchMesh(ForestPiece(TreeSpecies::Fir,part)))-FirstTreeLink)/4]=part;
    return parts;
}();
static_assert([]{
    for(auto pattern:forestPatterns)for(auto v:pattern)
        if(v.shape>=0&&(v.shape>=TreeLinkCount||!forestMeshParts[v.shape]))return false;
    return true;
}());
Block patternBlock(int kind,int shape,int direction){
    if(kind<2){
        if(shape==-1)return Block::Wood;
        if(shape==-2)return kind==1?Block::Pine:Block::Leaves;
        return Block(FirstTreeLink+shape*4+direction);
    }
    const auto species=TreeSpecies(kind-2);
    if(shape<0)return ForestPiece(species,shape==-1?0:1);
    return ForestPiece(species,forestMeshParts[shape]+direction);
}
float riverCenter(float z,uint32_t seed){
    return 67.f+12.f*std::sin(z*.044f+float(seed%101)*.032f)+6.f*std::sin(z*.081f);
}
int floorChunk(int v){return v>=0?v/Chunk:-1-(-(v+1))/Chunk;}
VoxelWorld::ChunkPos chunkAt(int x,int z){return {floorChunk(x),floorChunk(z)};}
int slotOf(VoxelWorld::ChunkPos c){return ((c.second%Grid+Grid)%Grid)*Grid+(c.first%Grid+Grid)%Grid;}
constexpr Cell steps[]={{0,-1,0},{1,0,0},{0,0,1},{-1,0,0},{0,0,-1},{0,1,0}};
bool header(std::istream& in,Recipe& r,int* version=nullptr) {
    std::string tag;int mode;
    if(!(in>>tag))return false;
    int format=1;
    while(format<=10&&tag!="ASHEN_WORLD_"+std::to_string(format))++format;
    if(format>10||!(in>>std::quoted(r.name)>>mode>>r.seed>>r.relief>>r.plants))return false;
    if(r.name.empty()||r.name.size()>144||mode<0||mode>2||r.relief<0||r.relief>2||r.plants<0||r.plants>2)return false;
    r.landscape=0;
    if(format>=5){
        int preset;
        if(!(in>>preset)||preset<0||preset>=int(TerrainPreset::Legacy))return false;
        r.terrain=TerrainPreset(preset);
        if(format>=6&&(!(in>>r.landscape)||r.landscape!=format-5))return false;
    }else{
        if(r.seed<0||r.seed>UINT32_MAX)return false;
        r.terrain=TerrainPreset::Legacy;
    }
    if(version)*version=format;
    r.mode=Mode(mode);return true;
}
}
const char* BlockName(Block type){
    if(ExtraSlabState(type)){
        const int kind=SlabKind(type);
        if(!VerticalSlab(type))return BlockName(BottomSlab(kind));
        static const auto names=[]{
            std::array<std::string,SlabKinds> result;
            for(int i=0;i<SlabKinds;++i)result[i]=std::string("Vertical ")+BlockName(BottomSlab(i));
            return result;
        }();
        return names[kind].c_str();
    }
    type=ForgeBase(type);
    if(type==ForgePlan)return "Forge blueprint";
    if(StationPart(type))type=StationItem(type);
    for(const auto& a:WorkshopAssets)if(a.item==type)return a.name;
    if(IsGroundMaterial(type))return GroundMaterials[int(type)-int(Sandstone)].name;
    if(IsGroundSlab(type))return GroundMaterials[int(type)-int(FirstGroundSlab)].slab;
    if(int index=MineralIndex(type);index>=0)return Minerals[index].deposit;
    if(int i=RawIndex(type);i>=0)return Minerals[i].raw;
    if(int i=ChipIndex(type);i>=0)return Minerals[i].chip;
    if(type==DragonTreat)return "Dragon treat";
    if(IsWoodBucket(type))return type==WoodBucket?"Wooden bucket":"Wooden water bucket";
    if(int i=DragonSpawnIndex(type);i>=0)return DragonBreeds[i].spawnName;
    if(int i=DragonHatchIndex(type);i>=0)return StingerVariantEgg(i)?StingerEggNames[i-FirstStingerHatch]:DragonBreeds[HatchBreed(i)].eggName;
    if(auto egg=EggFor(type))return egg->name;
    if(auto tool=ToolFor(type))return tool->name;
    if(ForestBlock(type)){
        static constexpr const char* names[][4]={{"Tall fir log","Tall fir needles","Fir bough","Fir root"},
            {"Elderwood log","Elderwood leaves","Elderwood bough","Elderwood root"},
            {"Cherry log","Cherry blossoms","Cherry bough","Cherry root"}};
        int part=ForestPart(type);
        return names[int(SpeciesOf(type))][part<2?part:IsRoot(type)?3:2];
    }
    static constexpr const char* iceNames[]={"Floe ice","Packed ice","Blue ice","Crystal ice"};
    static constexpr const char* iceSlabs[]={"Floe ice slab","Packed ice slab","Blue ice slab","Crystal ice slab"};
    if(IsIce(type))return iceNames[int(type)-int(FragileIce)];
    if(IsIceSlab(type))return iceSlabs[int(type)-int(FirstIceSlab)];
    if(IsStair(type))return StairMaterials[StairMaterialIndex(type)].name;
    if(type==WoodPlanks)return "Wood planks";
    if(type==TerrainLava)return "Lava";
    if(type==SandSlab)return "Sand slab";
    if(IsSlab(type))return SlabMaterials[int(type)-int(FirstTerrainSlab)].name;
    if(type==StickItem)return "Stick";
    if(type==CactusFlower)return "Cactus flower";
    if(type==CactusFruit)return "Cactus fruit";
    if(type==FloweringCrown)return "Flowering cactus";
    if(type==FruitingCrown)return "Fruiting cactus";
    if(IsCactus(type))return type==CactusStem?"Cactus stem":type==CactusCrown?"Cactus crown":"Cactus arm";
    if(IsGear(type))return GearNames[int(type)-512];
    constexpr const char* names[]={"","Grass block","Loam","Stone","Slate","River sand","Snow","Bedrock","Timber","Leaves","Pine needles","Ember shrine","Flagstone","Carved stone","Ember ore","Water","Gravel","Mud","Meadow grass","Wildflower","Fern","Marsh reed","Pondweed","Oak bough","Oak bough","Oak bough","Oak bough","Buttress root","Buttress root","Buttress root","Buttress root"};
    if(IsPlant(type))return PlantModels[PlantIndex(type)].name;
    if(IsTorch(type))return "Torch";
    if(TreePart(type))return IsRoot(type)?"Buttress root":"Oak bough";
    return names[int(type)];
}
static float toolSpeed(Block tool,ToolKind kind){
    constexpr float speed[]={1.85f,3.5f,5.3f};
    auto def=ToolFor(tool);return def&&def->kind==kind?speed[def->tier]:1.f;
}
static bool insideVein(int x,int y,int z,uint32_t h){
    float a=float(x-5),b=float(y-5),c=float(z-5);
    if((h&3)==1)std::swap(a,b);
    if((h&3)>=2)std::swap(a,c);
    float length=3.f+float((h>>2)&3);
    if(std::abs(a)>length)return false;
    b-=int((h>>4)&3)-1.5f+a*(int((h>>6)&7)-3)*.13f;
    c-=int((h>>9)&3)-1.5f+a*(int((h>>11)&7)-3)*.19f+.04f*a*a;
    float radius=1.38f+((h>>14)&3)*.24f;
    return (b*b+c*c)/(radius*radius)+a*a/(length*length)<1.f;
}
Block VeinMaterial(int x,int y,int z,int depth,uint32_t seed,Block host){
    if(depth<3||(host!=Block::Deep&&host!=Block::Stone))return host;
    constexpr int span=11;
    auto grid=[](int n){return n>=0?n/span:-1-(-(n+1))/span;};
    int gx=grid(x),gy=grid(y),gz=grid(z);
    auto h=Hash(gx,gz,seed^(uint32_t(gy)*0x9e3779b9u));
    static constexpr int totalWeight=[](){
        int sum=0;
        for(int i=0;i<CoalIndex;++i)sum+=Minerals[i].frequency;
        return sum;
    }();
    int weight=int((h>>18)%totalWeight);
    int index=0;
    while(weight>=Minerals[index].frequency){
        weight-=Minerals[index].frequency;
        ++index;
    }
    if(depth>=Minerals[index].minDepth&&insideVein(x-gx*span,y-gy*span,z-gz*span,h))return MineralBlock(index);
    int cx=grid(x+5),cy=grid(y+3),cz=grid(z-4);
    auto coal=Hash(cx,cz,seed^0x19bd46c7u^(uint32_t(cy)*0x85ebca6bu));
    if(coal%100<Minerals[CoalIndex].frequency&&insideVein(x+5-cx*span,y+3-cy*span,z-4-cz*span,coal))return MineralBlock(CoalIndex);
    auto fold=[](unsigned phase){return std::abs(int(phase%128)-64);};
    int warp=(fold(unsigned(x)+seed)+fold(unsigned(z)*2+(seed>>8)))/10;
    int bed=int((unsigned(y+warp)+(seed>>16))%53);
    if(bed<4)return Shale;
    if(bed>=13&&bed<17)return Quartzite;
    if(depth>18&&bed>=23&&bed<27)return Marble;
    if(depth>30&&bed>=38&&bed<44)return Basalt;
    return host;
}
HarvestRequirement HarvestRule(Block block){
    const Block b=BuildingMaterial(block);
    if(b==StoneFragments)return HarvestRequirement::Gather;
    if(IsTrunk(b)||TreePart(b)||b==WoodPlanks||b==StrippedLog||BenchPart(b))return HarvestRequirement::Axe;
    if(b==Block::Stone||b==Block::Deep||b==Block::Ore||b==Block::Flagstone||b==Block::Carved||
       b==Cobblestone||MineralIndex(b)>=0||(IsGroundMaterial(b)&&b!=RiverClay)||SteelPart(b)||AnvilPart(b))
        return HarvestRequirement::StonePickaxe;
    return HarvestRequirement::None;
}
bool CanMine(Block b,Block tool){
    if(b==Block::Shrine||BuildingMaterial(b)==Block::Bedrock)return false;
    const auto* held=ToolFor(tool);
    switch(HarvestRule(b)){
    case HarvestRequirement::Axe:return held&&held->kind==ToolKind::Axe;
    case HarvestRequirement::StonePickaxe:return held&&held->kind==ToolKind::Pickaxe&&held->tier>=1;
    case HarvestRequirement::Gather:return false;
    default:return true;
    }
}
float MiningSeconds(Block b,Block tool,int depth){
    if(PairedSlab(b))return MiningSeconds(SlabBase(b),tool,depth);
    if(int i=MineralIndex(b);i>=0)
        return Minerals[i].hardness*(1.f+std::clamp(depth,0,240)*.0025f)/toolSpeed(tool,ToolKind::Pickaxe);
    if(IsIce(b)){
        constexpr float hardness[]={.19f,1.1f,1.85f,.78f};
        return hardness[int(b)-int(FragileIce)]/toolSpeed(tool,ToolKind::Pickaxe);
    }
    if(IsStair(b))return MiningSeconds(BuildingMaterial(b),tool,depth);
    if(IsGroundMaterial(b))return b==RiverClay?.68f/toolSpeed(tool,ToolKind::Shovel):
        (b==Basalt||b==Quartzite?2.2f:b==Sandstone||b==RedSandstone?1.05f:1.55f)/toolSpeed(tool,ToolKind::Pickaxe);
    if(b==WoodPlanks)return .65f/toolSpeed(tool,ToolKind::Axe);
    if(IsCactus(b))return .38f;
    if(IsSlab(b))return .7f*MiningSeconds(SlabBase(b),tool,depth);
    if(IsPlant(b))return .11f;
    if(IsCanopy(b))return .22f;
    if(b==Block::Gravel||b==Block::Snow)return 1.05f/toolSpeed(tool,ToolKind::Shovel);
    if(b==Block::Sand)return 1.55f/(ToolFor(tool)&&ToolFor(tool)->kind==ToolKind::Shovel?3.f*toolSpeed(tool,ToolKind::Shovel):1.f);
    if(b==Block::Mud||b==Block::Soil||b==Block::Grass)return .42f/toolSpeed(tool,ToolKind::Shovel);
    if(IsTrunk(b)||TreePart(b))return .78f/toolSpeed(tool,ToolKind::Axe);
    return 1.05f/toolSpeed(tool,ToolKind::Pickaxe);
}
int64_t Traveler::Count() const {int64_t n=0;for(int i=0;i<TotalSlots;++i)n+=Slot(i).amount;return n;}
int Traveler::StorageFor(Block type) const {
    const int limit=MaxStackFor(type);
    for(int i=0;i<TotalSlots;++i)if(Slot(i).type==type && Slot(i).amount<limit)return i;
    for(int i=0;i<TotalSlots;++i)if(!Slot(i).amount)return i;
    return -1;
}
int Traveler::Store(Block type,int amount,int wear){
    Stack pending{type,amount,wear};
    while(pending.amount>0){
        int slot=StorageFor(type);
        if(slot<0||!PlaceSlot(slot,pending,pending.amount))break;
    }
    return amount-pending.amount;
}
namespace {
int kilnFuel(Block item){
    if(item==RawMineral(CoalIndex))return 4;
    if(IsTrunk(item)||item==StrippedLog||item==WoodPlanks)return 2;
    return item==StickItem||item==CutStick?1:0;
}
}
int WorkbenchGrid::ForgePattern()const{
    if(!anvil||slots[0].type!=ForgePlan||!slots[0].amount||slots.back().amount)return -1;
    if(pattern>=0)return pattern;
    int iron=0,coal=0,sticks=0;
    for(int i=1;i<=9;++i){
        const auto& s=slots[i];if(!s.amount)continue;
        if(s.type==IronIngot)iron+=s.amount;
        else if(s.type==RawMineral(CoalIndex))coal+=s.amount;
        else if(s.type==CutStick)sticks+=s.amount;
        else return -1;
    }
    if(sticks)return iron>=2&&!coal?2:-1;
    if(coal)return iron?1:-1;
    return iron?0:-1;
}
std::array<float,3> WorkbenchGrid::Contact()const{
    int odd=facing&1;float cx=anchor.x+1.f-.5f*odd,cz=anchor.z+.5f+.5f*odd;
    constexpr int c[]={1,0,-1,0},s[]={0,1,0,-1};
    return {cx+c[facing]*contactX+s[facing]*contactZ,anchor.y+1.f,cz-s[facing]*contactX+c[facing]*contactZ};
}
void WorkbenchGrid::SetContact(float x,float z){
    int odd=facing&1;float dx=x-(anchor.x+1.f-.5f*odd),dz=z-(anchor.z+.5f+.5f*odd);
    constexpr int c[]={1,0,-1,0},s[]={0,1,0,-1};
    contactX=std::clamp(dx*c[facing]-dz*s[facing],-.72f,.34f);
    contactZ=std::clamp(dx*s[facing]+dz*c[facing],-.18f,.20f);
}
bool WorkbenchGrid::WithinHammerReach(float x,float y,float z)const{
    auto q=Contact();
    return std::hypot(q[0]-x,q[2]-z)<1.12f&&std::abs(q[1]-y-1.f)<.78f;
}
int Traveler::HammerSlot()const{
    if(ForgeBase(belt[selected].type)==SmithingHammer)return selected;
    for(int i=0;i<TotalSlots;++i)if(ForgeBase(Slot(i).type)==SmithingHammer)return i;
    return ForgeBase(Offhand().type)==SmithingHammer?OffhandSlot:-1;
}
bool Traveler::BeginForge(){
    if(!station||!station->anvil)return false;
    int kind=station->ForgePattern(),hammer=HammerSlot();
    if(kind<0||hammer<0)return false;
    auto& g=*station;
    g.SetContact(x,z);
    if(!g.WithinHammerReach(x,y,z))return false;
    if(hammer<BeltSlots)selected=hammer;else std::swap(Slot(hammer),belt[selected]);
    if(g.pattern<0){
        int iron=kind==2?2:1,coal=kind==1,sticks=kind==2;
        for(int i=1;i<=9;++i){
            auto& s=g.slots[i];int& left=s.type==IronIngot?iron:s.type==CutStick?sticks:coal;
            int take=std::min(s.amount,left);if(!take)continue;
            g.consumed.push_back({s.type,take});left-=take;
            if(!(s.amount-=take))s={};
        }
        g.pattern=kind;g.hits=g.perfect=0;g.phase=0;
    }
    g.pendingHit=false;g.stroke=0;forging=station;return true;
}
bool Traveler::ForgeInReach()const{
    if(!forging||ForgeBase(belt[selected].type)!=SmithingHammer)return false;
    return forging->WithinHammerReach(x,y,z);
}
bool Traveler::SwingForge(){
    if(!ForgeInReach()||forging->stroke>0||forging->pattern<0)return false;
    forging->onMark=std::abs(forging->Cursor()-forging->Zone())<=forging->Window()*.5f;
    forging->stroke=.45f;forging->pendingHit=true;return true;
}
bool WorkbenchGrid::CanFire()const{
    if(!kiln||!Accessible()||remaining>0||slots.back().amount)return false;
    bool fuel=false,ore=false;
    for(int i=0;i<InputCount();++i)ore|=slots[i].amount&&KilnRecipeFor(slots[i].type)!=nullptr;
    for(int i=InputCount();i<InputCount()+2;++i)fuel|=slots[i].amount&&kilnFuel(slots[i].type)>0;
    return fuel&&ore;
}
bool WorkbenchGrid::Fire(){
    if(!CanFire())return false;
    auto use=[&](Stack& s,int n){consumed.push_back({s.type,n});s.amount-=n;if(!s.amount)s={};};
    auto& fuel=slots[InputCount()+(slots[InputCount()].amount?0:1)];
    int capacity=kilnFuel(fuel.type);
    int count=0;const KilnRecipe* recipe=nullptr;
    for(int i=0;i<InputCount()&&count<capacity;++i){
        auto& s=slots[i];const auto* next=KilnRecipeFor(s.type);
        if(!s.amount||!next||(recipe&&next!=recipe))continue;
        recipe=next;int n=std::min(capacity-count,s.amount);count+=n;use(s,n);
    }
    if(--fuel.amount==0)fuel={};
    slots.back()={recipe->product,count};
    remaining=duration=5.f+count*recipe->seconds;
    return true;
}
int Traveler::SlotLimit(int slot,Block type) const {
    if(slot<0||slot>=SlotCount()||slot==CraftOutput||slot==BenchOutput||type==Block::Air)return 0;
    if(station&&station->anvil&&slot>=BenchStart){
        int i=slot-BenchStart;
        if(station->pattern>=0||!station->Visible(i))return 0;
        return i==0?(type==ForgePlan?1:0):type==ForgePlan?0:MaxStackFor(type);
    }
    if(station&&station->kiln&&slot>=BenchStart){
        int n=slot-BenchStart;
        if(!station->Accessible())return 0;
        int inputs=station->InputCount();
        bool valid=n<inputs?KilnRecipeFor(type)!=nullptr:n<inputs+2&&kilnFuel(type)>0;
        return valid?MaxStackFor(type):0;
    }
    if(slot==OffhandSlot)return MaxStackFor(type);
    if(slot<TotalSlots)return MaxStackFor(type);
    if(slot<CraftStart)return type==GearItem(WornKinds[slot-TotalSlots])?1:0;
    return MaxStackFor(type);
}
bool Traveler::TakeSlot(int slot,Stack& carried,bool half){
    if(carried.amount||slot<0||slot>=SlotCount()||!CanRemove(slot))return false;
    auto& stack=Slot(slot);
    if(!stack.amount)return false;
    carried={stack.type,half?(stack.amount+1)/2:stack.amount,stack.wear};
    stack.amount-=carried.amount;
    if(!stack.amount)stack={};
    return true;
}
bool Traveler::PlaceSlot(int slot,Stack& carried,int amount,bool allowSwap){
    const int limit=SlotLimit(slot,carried.type);
    if(!limit||amount<=0||!carried.amount)return false;
    auto& target=Slot(slot);
    if(target.amount&&target.type!=carried.type){
        if(!allowSwap||amount<carried.amount||carried.amount>limit||!CanRemove(slot))return false;
        std::swap(target,carried);return true;
    }
    int moved=std::min({amount,carried.amount,limit-target.amount});
    if(moved<=0)return false;
    target={carried.type,target.amount+moved,carried.wear};carried.amount-=moved;
    if(!carried.amount)carried={};
    return true;
}
bool Traveler::Transfer(int source,int destination){
    if(source<0||source>=SlotCount()||destination<0||destination>=SlotCount()||source==destination||!CanRemove(source))return false;
    auto& a=Slot(source);auto& b=Slot(destination);
    if(!a.amount)return false;
    if(!SlotLimit(destination,a.type))return false;
    if(destination>=TotalSlots && destination<CraftStart){
        if(b.amount)return false;
        b={a.type,1,a.wear};if(!--a.amount)a={};return true;
    }
    if(b.amount&&b.type!=a.type&&(source==CraftOutput||source==BenchOutput||!SlotLimit(source,b.type)||(source>=TotalSlots&&source<CraftStart&&b.amount!=1)))return false;
    if(b.type!=a.type){std::swap(a,b);return true;}
    int n=std::min(a.amount,std::max(0,SlotLimit(destination,a.type)-b.amount));
    b.amount+=n;a.amount-=n;if(!a.amount)a={};return n>0;
}
bool Traveler::CanRemove(int slot) const {
    if(station&&slot>=BenchStart&&(!station->Accessible()||!station->Visible(slot-BenchStart)))return false;
    if(station&&station->anvil&&station->pattern>=0&&slot>=BenchStart)return false;
    if(slot==CraftOutput)return craftRemaining<=0;
    return slot!=BenchOutput||(station&&station->remaining<=0);
}
const std::vector<CraftRecipe>& CraftRecipes(){
    using B=Block;using G=Gear;
    static const std::vector<CraftRecipe> recipes=[]{
        std::vector<CraftRecipe> entries={
            {TorchItem,4,1.2f,{B::Wood,B::Ore}},
            {GearItem(G::FieldPack),1,3.f,{B::Wood,B::MeadowGrass}},
            {B::Flagstone,2,2.f,{B::Stone,B::Gravel}},
            {GearItem(G::Hood),1,2.4f,{B::Leaves,B::Fern}},
            {GearItem(G::Tunic),1,2.8f,{B::Fern,B::MeadowGrass}},
            {GearItem(G::Trousers),1,2.6f,{B::Reed,B::MeadowGrass}},
            {GearItem(G::Boots),1,2.5f,{B::Reed,B::Wood}},
            {GearItem(G::Earring),1,1.8f,{B::Flower,B::Ore}},
            {GearItem(G::Cuff),1,2.f,{B::Ore,B::Stone}},
            {GearItem(G::Belt),1,2.2f,{B::Wood,B::Fern}},
            {GearItem(G::Anklet),1,2.f,{B::Gravel,B::Reed}},
            {GearItem(G::Circlet),1,4.2f,{B::Ore,B::Flower,B::Stone,B::Fern}},
            {GearItem(G::Pendant),1,3.6f,{B::Gravel,B::Reed,B::Ore,B::Pondweed}},
            {GearItem(G::Ring),1,4.8f,{B::Ore,B::Deep,B::Flower,B::Sand}}
        };
        entries.push_back({WoodPlanks,4,1.f,{B::Wood,B::Wood}});
        entries.push_back({DragonTreat,2,1.2f,{CactusFruit,B::Flower}});
        entries.push_back({DragonStaff,1,2.4f,{StickItem,RawMineral(EmberIndex)}});
        entries.push_back({StickItem,4,.55f,{WoodPlanks}});
        entries.push_back({WoodBucket,1,1.8f,{WoodPlanks,B::Wood}});
        entries.push_back({WoodPickaxe,1,1.7f,{WoodPlanks,StickItem}});
        entries.push_back({StonePickaxe,1,2.4f,{B::Stone,StickItem}});
        for(int i=0;i<int(std::size(StairMaterials));++i){
            auto base=StairMaterials[i].base;
            if(base!=B::Bedrock)entries.push_back({StairItem(i),2,1.4f,{base,base}});
        }
        for(auto ice:{FragileIce,PackedIce,BlueIce,CrystalIce})
            entries.push_back({SlabFor(ice),2,.8f,{ice}});
        for(const auto& tool:Tools){
            if(tool.id==IronShortSword){
                entries.push_back({IronShortSword,1,3.f,{IronIngot,CutStick}});
                continue;
            }
            if(tool.id==WoodPickaxe||tool.id==StonePickaxe||tool.id==WoodenClub||tool.id==DragonStaff||tool.id==KnappingHammer||tool.id==SmithingHammer)continue;
            Block head=tool.tier==0?WoodPlanks:tool.tier==1?B::Stone:RawMineral(1);
            entries.push_back({tool.id,1,1.7f+.7f*tool.tier,{head,StickItem}});
        }
        entries.push_back({TorchItem,4,1.2f,{RawMineral(CoalIndex),StickItem}});
        entries.push_back({StrippedLog,1,2.4f,{B::Wood,WoodAxe}});
        entries.push_back({CutStick,4,2.8f,{StrippedLog,WoodAxe}});
        entries.push_back({GrassCord,1,2.f,{GrassFiber,GrassFiber},{2,2},true});
        entries.push_back({BoundStick,1,1.8f,{CutStick,GrassCord}});
        entries.push_back({KnappingHammer,1,3.6f,{StoneFragments,StickItem},{2,1}});
        entries.push_back({StoneNail,1,4.5f,{StoneFragments,KnappingHammer},{4,1}});
        entries.push_back({WoodBench,1,18.f,{B::Wood,B::Wood,BoundStick,StoneNail},{1,1,4,1},true});
        entries.push_back({EarthenKiln,1,12.f,{B::Mud,RiverClay},{4,4}});
        entries.push_back({Cobblestone,1,1.6f,{StoneFragments},{4}});
        entries.push_back({SteelFurnace,1,32.f,{
            SteelPlate,SteelPlate,SteelPlate,SteelPlate,
            SteelPlate,IronIngot,IronIngot,SteelPlate,
            Cobblestone,Cobblestone,Cobblestone,Cobblestone},
            {4,12,12,4, 4,9,9,4, 1,2,2,1},true,4});
        entries.push_back({StoneAnvil,1,12.f,{Cobblestone,Cobblestone,Cobblestone,B::Stone},{2,2,2,2}});
        entries.push_back({ForgePlan,1,2.f,{GrassFiber,GrassCord,RawMineral(CoalIndex)},{2,1,1}});
        entries.push_back({SmithingHammer,1,5.f,{IronIngot,CutStick,GrassCord},{2,1,1}});
        CraftRecipe batch{GrassCord,18,20.f,{}, {},true,6};
        batch.ingredients.fill(GrassFiber);batch.quantities.fill(2);entries.push_back(batch);
        for(int i=0;i<SlabKinds;++i){
            auto flat=BottomSlab(i),upright=SlabState(flat,SlabForm::West),base=SlabBase(flat);
            if(base!=B::Bedrock&&!IsIce(base))entries.push_back({flat,2,.8f,{base}});
            entries.push_back({upright,1,.4f,{flat}});
            entries.push_back({flat,1,.4f,{upright}});
        }
        entries.push_back({StoneAxe,1,3.2f,{StoneFragments,B::Air,StickItem,GrassCord},{2,0,1,1},true});
        entries.push_back({StonePickaxe,1,3.2f,{StoneFragments,StoneFragments,StickItem},{1,1,1},true});
        return entries;
    }();
    return recipes;
}
namespace {
bool acceptsIngredient(Block required,const Stack& s,int count){
    if(s.amount<count)return false;
    if(required==Block::Wood)return IsTrunk(s.type);
    if(required==WoodAxe){auto t=ToolFor(s.type);return t&&t->kind==ToolKind::Axe;}
    if(required==Block::Ore||required==RawMineral(EmberIndex))return s.type==Block::Ore||s.type==RawMineral(EmberIndex);
    return ForgeBase(s.type)==required;
}
using CraftSlots=std::array<int,36>;
bool matchGrid(const Traveler& p,const CraftRecipe& r,CraftSlots& found){
    int width=p.GridWidth(),start=p.GridStart(),used=0,left=width,top=width,needed=0;
    for(int i=0;i<width*width;++i)if(p.Slot(start+i).amount){
        ++used;left=std::min(left,i%width);top=std::min(top,i/width);
    }
    for(auto b:r.ingredients)if(b!=Block::Air)++needed;
    if(!used||used!=needed||r.width>width)return false;
    found.fill(-1);std::array<bool,36> assigned{};
    for(int i=0;i<36;++i){
        auto item=r.ingredients[i];if(item==Block::Air)continue;
        if(r.shaped){
            int x=left+i%r.width,y=top+i/r.width;
            if(x>=width||y>=width||!acceptsIngredient(item,p.Slot(start+y*width+x),r.Need(i)))return false;
            found[i]=start+y*width+x;
        }else{
            for(int j=0;j<width*width;++j)if(!assigned[j]&&acceptsIngredient(item,p.Slot(start+j),r.Need(i))){
                found[i]=start+j;assigned[j]=true;break;
            }
            if(found[i]<0)return false;
        }
    }
    return true;
}
}
int Traveler::MatchingRecipe(int preferred) const{
    if(station&&(station->kiln||station->anvil))return -1;
    const auto& recipes=CraftRecipes();
    CraftSlots slots;
    auto matches=[&](int i){return matchGrid(*this,recipes[i],slots);};
    if(preferred>=0&&preferred<int(recipes.size())&&matches(preferred))return preferred;
    for(int i=0;i<int(recipes.size());++i)if(matches(i))return i;
    return -1;
}
void Traveler::GainExperience(int amount){
    experience+=std::clamp(amount,0,std::numeric_limits<int>::max()-experience);
}
bool Traveler::SpendMana(float cost){
    if(!(cost>=0&&cost<=mana))return false;
    mana-=cost;return true;
}
bool Traveler::EatSelected(){
    auto& stack=belt[selected];
    if(stack.type!=CactusFruit||stack.amount<=0||hunger>=MeterMax)return false;
    hunger=std::min(float(MeterMax),hunger+24.f);
    if(--stack.amount==0)stack={};
    return true;
}
int Traveler::Armor()const{
    constexpr int defense[]={3,8,6,3};
    int points=0;
    for(int i=0;i<4;++i)if(fittings[i].amount&&fittings[i].type==GearItem(WornKinds[i]))points+=defense[i];
    return points;
}
void Traveler::Hit(int impact,Cause cause){
    if(impact<=0||health<=0)return;
    health=std::max(0,health-std::max(1,int(std::round(impact*(1.f-.03f*Armor())))));
    if(!health)deathCause=cause;
    for(int i=0;i<WornCount;++i)fittings[i].Wear();
}
bool Traveler::BeginCraft(int preferred){
    if(station&&station->anvil)return BeginForge();
    if(station&&station->kiln)return station->Fire();
    int i=MatchingRecipe(preferred);
    if(i<0||Slot(OutputSlot()).amount||CraftTime()>0)return false;
    const auto& recipe=CraftRecipes()[i];
    CraftSlots slots;if(!matchGrid(*this,recipe,slots))return false;
    for(int n=0;n<36;++n)if(slots[n]>=0){
        auto& s=Slot(slots[n]);if(ToolFor(s.type))s.Wear();
        else{
            if(station)station->consumed.push_back({s.type,recipe.Need(n)});
            if((s.amount-=recipe.Need(n))==0)s={};
        }
    }
    if(station)station->duration=recipe.seconds;
    Slot(OutputSlot())={recipe.result,recipe.amount};CraftTime()=recipe.seconds;return true;
}
VoxelWorld::VoxelWorld(Recipe value):VoxelWorld(std::move(value),false,{}){}
VoxelWorld::VoxelWorld(Recipe value,bool scenery,std::shared_ptr<Overworld263> terrain):recipe(std::move(value)),terrain_(std::move(terrain)),terrainCache_(scenery?16:256),scenery_(scenery),columns_(scenery?0:Side*Side){
    if(Modern()&&!scenery)terrain_=std::make_shared<Overworld263>(recipe);
    for(int i=0;i<Grid*Grid;++i)resident_[i]={i%Grid,i/Grid};

}
float VoxelWorld::WaterHeight(int x,int y,int z) const {
    int n=Water(x,y,z);if(!n)return 0;
    return Water(x,y+1,z)?1.f:(n/float(Full))*FullSurface;
}
bool VoxelWorld::Inside(int x,int y,int z){return x>=-8388608&&x<8388608&&z>=-8388608&&z<8388608&&y>=Bottom&&y<=Ceiling;}
VoxelWorld::KeyType VoxelWorld::Key(int x,int y,int z){
    if(x>=0&&x<Side&&z>=0&&z<Side)return ((y-Bottom)*Side+z)*Side+x;
    return (int64_t(1)<<60)|(int64_t(uint32_t(x)&0xffffff)<<34)|(int64_t(uint32_t(z)&0xffffff)<<10)|(y-Bottom);
}
Cell VoxelWorld::Decode(KeyType k){
    if(k<(int64_t(1)<<60))return {int(k%Side),int(k/(Side*Side))+Bottom,int(k/Side%Side)};
    auto coord=[](int64_t v){int n=int(v&0xffffff);return n>=0x800000?n-0x1000000:n;};
    return {coord(k>>34),int(k&1023)+Bottom,coord(k>>10)};
}
const TerrainChunk263& VoxelWorld::NativeChunk(int x,int z)const{
    auto [cx,cz]=chunkAt(x,z);
    // Workers query a single chunk and its halo. Keep the larger simulation
    // neighborhood pinned independently of distant streaming's shared LRU.
    const int width=scenery_?4:16;
    auto& entry=terrainCache_[(cz&(width-1))*width+(cx&(width-1))];
    if(!entry||entry->cx!=cx||entry->cz!=cz)entry=terrain_->ChunkAt(cx,cz);
    return *entry;
}
Column VoxelWorld::SampleColumn(int x,int z) const{
    if(Modern())return NativeChunk(x,z).columns[(z&15)*16+(x&15)];
    Column c{};uint32_t seed=uint32_t(recipe.seed);
        float broad=TerrainNoise(x*.032f,z*.032f,seed), detail=TerrainNoise(x*.087f,z*.087f,seed+1);
        float river=riverCenter(float(z),seed);
        float distance=std::abs(x-river);
        float land=6+broad*6+detail*2-14*std::exp(-distance*distance/80);
        float ridge=0;
        for(int i=0;i<6;++i) {
            float cx=14+float(Hash(i,1,seed)%132),cz=i<4?8+float(Hash(i,2,seed)%48):60+float(Hash(i,2,seed)%85);
            if(i>=4)cx=i==4?5.f:155.f;
            float dx=(x-cx)/(17+float(i%3)*5),dz=(z-cz)/(14+float(i%2)*6);
            ridge+=std::exp(-(dx*dx+dz*dz))*(15+float(Hash(i,3,seed)%33));
        }
        if(x<0||z<0||x>=Side||z>=Side){
            float outer=std::clamp(std::max({-float(x),-float(z),float(x-Side+1),float(z-Side+1)})/48.f,0.f,1.f);
            ridge+=outer*(14+TerrainNoise(x*.012f,z*.012f,seed+37)*85)*std::pow(1.f-std::abs(2*TerrainNoise(x*.009f,z*.009f,seed+19)-1),3.f);
        }
        ridge*=.24f+.76f*std::clamp(distance/30.f,0.f,1.f);
        float spawn=std::clamp((std::hypot(x-80.f,z-104.f)-4)/20,0.f,1.f);
        land=std::lerp(14.f,land,spawn);
        land+=spawn*ridge*(.62f+.37f*recipe.relief)*(.65f+.58f*broad)+spawn*std::max(0.f,ridge*.12f)*(detail-.4f);
        c.height=short(std::clamp(int(std::floor(land)),Bottom+1,Ceiling-8));
        float moisture=TerrainNoise(x*.042f+13,z*.042f-11,seed+9);
        c.region=c.height<5?Region::Shore:c.height>=43?Region::Alpine:c.height>=24?Region::Highland:moisture>.46f?Region::Woodland:Region::Meadow;
        c.decoration=Hash(x,z,seed+7);
        constexpr Habitat legacy[]={Habitat::Meadow,Habitat::Forest,Habitat::Rocky,Habitat::Alpine,Habitat::Beach};
        constexpr const char* names[]={"Meadow","Forest","Highlands","Snowy slopes","Beach"};
        c.habitat=legacy[int(c.region)];c.biomeName=names[int(c.region)];
    return c;
}
const char* VoxelWorld::BiomeNameAt(Cell p)const{
    if(!Modern()||recipe.terrain==TerrainPreset::Superflat)return At(p.x,p.z).biomeName;
    const auto& chunk=NativeChunk(p.x,p.z);
    int y=std::clamp(p.y,-64,319);
    return chunk.biomeNames[((y+64)/4*4+(p.z&15)/4)*4+(p.x&15)/4];
}
const Column& VoxelWorld::At(int x,int z) const{
    if(!scenery_&&x>=0&&x<Side&&z>=0&&z<Side)return columns_[z*Side+x];
    auto k=Key(x,0,z);auto found=columnCache_.find(k);if(found!=columnCache_.end())return found->second;
    return columnCache_.emplace(k,SampleColumn(x,z)).first->second;
}
Cell VoxelWorld::ChunkOrigin(int slot) const {auto [x,z]=resident_[slot];return {x*Chunk,0,z*Chunk};}
const std::set<VoxelWorld::KeyType>& VoxelWorld::cells(const std::map<ChunkPos,std::set<KeyType>>& table,int slot) const{
    static const std::set<KeyType> empty;auto it=table.find(resident_[slot]);return it==table.end()?empty:it->second;
}
const std::set<VoxelWorld::KeyType>& VoxelWorld::Wet(int slot)const{return cells(wet_,slot);}
const std::set<VoxelWorld::KeyType>& VoxelWorld::Extras(int slot)const{return cells(extras_,slot);}
const std::set<VoxelWorld::KeyType>& VoxelWorld::Extras(ChunkPos pos) const {
    static const std::set<KeyType> empty;
    auto it=extras_.find(pos);
    return it==extras_.end()?empty:it->second;
}
void VoxelWorld::StreamAround(float x,float z,int budget){
    auto c=chunkAt(int(std::floor(x)),int(std::floor(z)));
    if(std::abs(c.first-streamCenter_.first)>1||std::abs(c.second-streamCenter_.second)>1){
        streamCenter_=c;pendingStream_.clear();
        for(int dz=-Grid/2;dz<Grid-Grid/2;++dz)for(int dx=-Grid/2;dx<Grid-Grid/2;++dx){
            ChunkPos next{c.first+dx,c.second+dz};
            if(resident_[slotOf(next)]!=next)pendingStream_.push_back(next);
        }
        auto distance=[&](ChunkPos q){int dx=q.first-c.first,dz=q.second-c.second;return dx*dx+dz*dz;};
        std::stable_sort(pendingStream_.begin(),pendingStream_.end(),[&](auto a,auto b){return distance(a)>distance(b);});
    }
    const bool incremental=budget<Grid*Grid;
    while(budget-->0&&!pendingStream_.empty()){
        auto next=pendingStream_.back();
        if(incremental&&terrain_&&!terrain_->PrepareNeighborhood(next.first,next.second))break;
        pendingStream_.pop_back();
        int slot=slotOf(next);resident_[slot]=next;waterReady_[slot]=false;
        if(explored_.insert(next).second){
            std::set<ChunkPos> changedSurveys{next};
            for(int zz=0;zz<Chunk;++zz)for(int xx=0;xx<Chunk;++xx)
                Populate(next.first*Chunk+xx,next.second*Chunk+zz,false,&changedSurveys);
            for(auto q:changedSurveys)TouchSurvey(q);
        }
        dirty.insert(slot);waterDirty.insert(slot);
    }
    for(int i=0;i<256&&columnCache_.size()>95000;++i)columnCache_.erase(columnCache_.begin());
    if(caves_.size()>2048){auto it=caves_.begin();if(std::abs(it->first.first-c.first)<12&&std::abs(it->first.second-c.second)<12)it=std::prev(caves_.end());caves_.erase(it);}
}
VoxelWorld::SceneryInput VoxelWorld::CaptureScenery(ChunkPos center,bool surveyOnly) const{
    SceneryInput input{recipe,terrain_,beacon};
    auto nearby=[&](KeyType key){
        Cell p=Decode(key);
        return p.x>=center.first*Chunk-SurveyHalo&&p.x<(center.first+1)*Chunk+SurveyHalo&&
               p.z>=center.second*Chunk-SurveyHalo&&p.z<(center.second+1)*Chunk+SurveyHalo;
    };
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        auto& tile=input.tiles[(dz+1)*3+dx+1];
        tile.pos={center.first+dx,center.second+dz};
        tile.explored=explored_.contains(tile.pos);
        if(auto it=extras_.find(tile.pos);it!=extras_.end()){
            tile.extras.reserve(it->second.size());
            for(auto key:it->second){
                if(surveyOnly&&!nearby(key))continue;
                tile.extras.push_back(key);
                if(auto e=edits_.find(key);e!=edits_.end()){
                    input.edits.push_back(*e);
                    if(auto l=lavaAmounts_.find(key);l!=lavaAmounts_.end())input.lava.push_back(*l);
                }
                if(auto t=trees_.find(key);t!=trees_.end())input.trees.push_back(*t);
            }
        }
        if(auto it=wet_.find(tile.pos);it!=wet_.end()){
            tile.water.reserve(it->second.size());
            for(auto key:it->second)if(nearby(key))tile.water.emplace_back(key,liquid_.at(key));
        }
    }
    return input;
}
VoxelWorld VoxelWorld::SceneryInput::Materialize() const{
    // Workers rebuild the traversal indices from the immutable snapshot.
    VoxelWorld copy(recipe,true,terrain);
    copy.resident_[0]=tiles[4].pos;copy.beacon=beacon;
    for(const auto& tile:tiles){
        if(tile.explored)copy.explored_.insert(tile.pos);
        if(!tile.extras.empty())copy.extras_[tile.pos].insert(tile.extras.begin(),tile.extras.end());
        if(tile.water.empty())continue;
        auto& wet=copy.wet_[tile.pos];
        for(auto [key,amount]:tile.water){
            wet.emplace_hint(wet.end(),key);
            copy.liquid_.emplace(key,amount);
            copy.TrackColumnTop(Decode(key));
        }
    }
    copy.edits_.insert(edits.begin(),edits.end());
    for(const auto& entry:edits)copy.TrackColumnTop(Decode(entry.first));
    copy.lavaAmounts_.insert(lava.begin(),lava.end());
    copy.trees_.insert(trees.begin(),trees.end());
    return copy;
}
VoxelWorld VoxelWorld::ScenerySnapshot(ChunkPos center,bool surveyOnly) const{
    return CaptureScenery(center,surveyOnly).Materialize();
}
VoxelWorld VoxelWorld::HorizonSnapshot(int cx,int cz,int span) const{
    VoxelWorld copy(recipe,true,terrain_);
    copy.beacon=beacon;
    if(!HasTrackedTerrain())return copy;
    const int step=std::max(4,span*Chunk/8);
    std::set<ChunkPos> areas;
    const int sample=step>=8?step/2:step;
    for(int z=-step;z<span*Chunk+step;z+=sample)for(int x=-step;x<span*Chunk+step;x+=sample)
        areas.insert(chunkAt(cx*Chunk+x+sample/2,cz*Chunk+z+sample/2));
    for(auto pos:areas){
        if(explored_.contains(pos))copy.explored_.insert(pos);
        if(auto it=extras_.find(pos);it!=extras_.end()){
            copy.extras_[pos]=it->second;
            for(auto k:it->second){
                if(auto e=edits_.find(k);e!=edits_.end())copy.edits_.insert(*e);
                if(auto t=trees_.find(k);t!=trees_.end())copy.trees_.insert(*t);
            }
        }
        if(auto it=wet_.find(pos);it!=wet_.end()){
            copy.wet_[pos]=it->second;
            for(auto k:it->second)copy.liquid_.emplace(k,liquid_.at(k));
        }
    }
    return copy;
}
namespace {
void reduceLodColumns(const TerrainChunk263& terrain,const Block* raw,int extraTop,LodChunk& out){
    for(int j=0;j<4;++j)for(int i=0;i<4;++i){
        auto& col=out.columns[j*4+i];
        int first=j*64+i*4;
        col.habitat=terrain.columns[first+34].habitat;
        int top=extraTop;
        for(int row=0;row<4;++row)for(int x=0;x<4;++x)
            top=std::max<int>(top,terrain.rainTop[first+row*16+x]);
        top=std::clamp(top,-64,319);
        for(int y=-64;y<=top;++y){
            const auto* slice=raw+(y+64)*256+first;
            std::array<Block,16> palette;
            std::array<int,16> weights{};
            int used=0,occupied=0;
            for(int row=0;row<4;++row)for(int x=0;x<4;++x){
                int at=row*16+x;
                Block b=slice[at];
                if(b==Block::Air||IsPlant(b)||b==StoneFragments)continue;
                ++occupied;
                int p=0;while(p<used&&palette[p]!=b)++p;
                if(p==used)palette[used++]=b;
                weights[p]+=y==319||slice[at+256]==Block::Air?4:1;
            }
            if(occupied<6)continue;
            Block b=palette[std::max_element(weights.begin(),weights.begin()+used)-weights.begin()];
            if(!col.spans.empty()&&col.spans.back().high==y&&col.spans.back().material==b)
                col.spans.back().high=short(y+1);
            else col.spans.push_back({short(y),short(y+1),b});
        }
    }
}
}
std::shared_ptr<LodChunk> VoxelWorld::MakeLodChunk(){
    auto result=std::make_shared<LodChunk>();
    GenerateScenery();
    const Cell origin=ChunkOrigin(0);
    const auto& terrain=NativeChunk(origin.x,origin.z);
    const bool untouched=!terrain.blocks.empty()&&trees_.empty()&&edits_.empty()&&liquid_.empty();
    if(untouched){
        reduceLodColumns(terrain,terrain.blocks.data(),-64,*result);
        return result;
    }
    std::vector<Block> cells=terrain.blocks;
    int extraTop=-64;
    if(cells.empty()){
        cells.resize(384*256,Block::Air);
        for(int y=-64;y<=-61;++y)std::fill_n(cells.begin()+(y+64)*256,256,terrain.At(0,y,0));
        extraTop=-61;
    }
    auto index=[&](KeyType key){
        auto p=Decode(key);
        if(p.x<origin.x||p.x>=origin.x+16||p.z<origin.z||p.z>=origin.z+16||p.y< -64||p.y>319)return -1;
        extraTop=std::max(extraTop,p.y);
        return (p.y+64)*256+(p.z-origin.z)*16+p.x-origin.x;
    };
    for(auto [key,b]:trees_)if(auto n=index(key);n>=0)cells[n]=b;
    for(auto [key,b]:edits_)if(auto n=index(key);n>=0)cells[n]=b;
    for(auto [key,amount]:liquid_)if(auto n=index(key);n>=0){
        if(amount>0)cells[n]=Block::Water;
        else if(cells[n]==Block::Water)cells[n]=Block::Air;
    }
    reduceLodColumns(terrain,cells.data(),extraTop,*result);
    return result;
}
std::shared_ptr<LodChunk> VoxelWorld::MakeCoarseLodChunk(ChunkPos pos) const{
    auto result=std::make_shared<LodChunk>();
    const auto terrain=terrain_->ChunkAt(pos.first,pos.second);
    if(!terrain->blocks.empty()){
        reduceLodColumns(*terrain,terrain->blocks.data(),-64,*result);
        return result;
    }
    std::vector<Block> cells(384*256,Block::Air);
    for(int y=-64;y<=-61;++y)std::fill_n(cells.begin()+(y+64)*256,256,terrain->At(0,y,0));
    reduceLodColumns(*terrain,cells.data(),-61,*result);
    return result;
}
void VoxelWorld::GenerateScenery(){
    auto q=resident_[0];int ox=q.first*Chunk,oz=q.second*Chunk;
    if(!explored_.contains(q)){
        restoringRegions_=true;
        for(int z=oz-TreeReach-SurveyHalo;z<oz+Chunk+TreeReach+SurveyHalo;++z)for(int x=ox-TreeReach-SurveyHalo;x<ox+Chunk+TreeReach+SurveyHalo;++x){
            auto c=At(x,z);
            if(HasTreeSeed(x,z,c)||HasCactusSeed(x,z,c))Populate(x,z,true);
        }
        restoringRegions_=false;
    }
    if(Modern())return;
    for(int z=oz-SurveyHalo;z<oz+Chunk+SurveyHalo;++z)for(int x=ox-SurveyHalo;x<ox+Chunk+SurveyHalo;++x)if(!Explored(x,z)){
        for(int y=At(x,z).height+1;y<=RiverCellY;++y){
            auto k=Key(x,y,z);if(!IsSolid(Get(x,y,z))){liquid_[k]=Full;if(chunkAt(x,z)==q)wet_[q].insert(k);}
        }
    }
}
void VoxelWorld::GenerateRows(int count){
    if(Ready())return;
    for(int end=std::min(Side,rows_+count);rows_<end;++rows_)for(int x=0;x<Side;++x)columns_[rows_*Side+x]=SampleColumn(x,rows_);
    if(Ready())Decorate();
}
bool VoxelWorld::HasCactusSeed(int x,int z,const Column& c)const{
    if(c.habitat!=Habitat::Desert||recipe.terrain==TerrainPreset::Superflat)return false;
    const int gx=int(std::floor(x/7.)),gz=int(std::floor(z/7.));
    uint32_t pick=Hash(gx,gz,uint32_t(recipe.seed)+1187);
    if(x!=gx*7+2+int((pick>>8)%3)||z!=gz*7+2+int((pick>>16)%3)||pick%6>unsigned(recipe.plants))return false;
    return Get(x,c.height,z)==Block::Sand&&!Water(x,c.height+1,z);
}
bool VoxelWorld::HasTreeSeed(int x,int z,const Column& c)const{
    if(recipe.terrain==TerrainPreset::Superflat||c.habitat==Habitat::Desert||c.habitat==Habitat::Barren||
       c.habitat==Habitat::Beach||c.habitat==Habitat::Ocean||c.habitat==Habitat::River)return false;
    if(recipe.landscape>=2&&Modern()&&c.biomeName){
        const std::string_view biome=c.biomeName;
        if((biome=="Mistwood isles"||biome=="Sky pine groves"||biome=="Hanging gardens")&&c.height<TopY()-16){
            // Stable spacing across chunk borders lets an island tree grow through a seam.
            const int gx=int(std::floor(x/9.)),gz=int(std::floor(z/9.));
            const unsigned tree=Hash(gx,gz,uint32_t(recipe.seed)^0x16fdab79u);
            return x==gx*9+2+int((tree>>8)%5)&&z==gz*9+2+int((tree>>16)%5)&&
                   tree%4<=unsigned(recipe.plants)&&Get(x,c.height,z)==Block::Grass&&!Water(x,c.height+1,z);
        }
    }
    bool initial=x>=0&&x<Side&&z>=0&&z<Side;
    if((initial&&(x<3||x>=Side-3||z<3||z>=Side-3))||c.region==Region::Alpine||c.region==Region::Shore||
       std::hypot(x-80.f,z-104.f)<11||(z>70&&z<104&&std::abs(x-(72.f+(z-72)*.25f))<4.5f)||
       std::hypot(x-float(beacon.x),z-float(beacon.z))<5)return false;
    unsigned odds=c.region==Region::Woodland?95:c.region==Region::Highland?155:280;
    unsigned roll=c.decoration%odds;
    bool forest=c.habitat==Habitat::Forest||c.habitat==Habitat::Taiga||c.habitat==Habitat::Meadow||
                c.habitat==Habitat::Jungle||c.habitat==Habitat::Plains||c.habitat==Habitat::Rocky;
    if(roll>unsigned(recipe.plants)&&!(forest&&roll>=4&&roll<=4+unsigned(recipe.plants)))return false;
    const bool wooded=c.habitat==Habitat::Forest||c.habitat==Habitat::Taiga||c.habitat==Habitat::Jungle;
    const unsigned keepPercent=wooded?29:15;
    if(Hash(x,z,uint32_t(recipe.seed)^0x6d597a13u)%100>=keepPercent||Water(x,c.height+1,z))return false;
    const Block base=Get(x,c.height,z);
    return (base==Block::Soil||base==Block::Grass||(base==Block::Mud&&c.habitat==Habitat::Marsh))&&!CaveAir(x,c.height,z);
}
void VoxelWorld::Populate(int x,int z,bool original,std::set<ChunkPos>* changedSurveys){
    auto put=[&](Cell p,Block b){
        if(!Inside(p.x,p.y,p.z)||p.y>TopY()||p.y<=At(p.x,p.z).height)return false;
        if(Water(p.x,p.y,p.z))return false;
        auto rank=[](Block v){return v==Block::Shrine?4:IsTrunk(v)?3:TreePart(v)?2:1;};
        const auto key=Key(p.x,p.y,p.z),owner=Key(x,0,z);
        auto [it,inserted]=trees_.try_emplace(key,b);
        if(!inserted){
            if(it->second==b){
                if(!scenery_&&treeOwners_.contains(key))treeOwners_[key]=std::min(treeOwners_[key],owner);
                return true;
            }
            if(std::pair{rank(it->second),int(it->second)}>std::pair{rank(b),int(b)})
                return TreePart(b)||IsTrunk(b)||IsCanopy(b);
            it->second=b;
        }
        TrackColumnTop(p);
        if(!scenery_&&(IsTrunk(b)||IsCanopy(b)||TreePart(b)))treeOwners_[key]=owner;
        if(scenery_){
            if(chunkAt(p.x,p.z)==resident_[0])extras_[resident_[0]].insert(Key(p.x,p.y,p.z));
        }else PutExtra(p);
        if(!original&&!restoringRegions_){
            Dirty(p,dirty);
            const auto q=chunkAt(p.x,p.z);
            if(changedSurveys)changedSurveys->insert(q);else TouchSurvey(q);
        }
        return true;
    };
        auto c=At(x,z);int h=c.height;uint32_t n=c.decoration;
        if(!Modern()&&!restoringRegions_&&h<RiverCellY){for(int y=h+1;y<=RiverCellY;++y)SetWater({x,y,z},Full);}
        if(HasCactusSeed(x,z,c)){
            const int tall=2+int((n>>6)%4);
            for(int j=1;j<=tall;++j)if(!put({x,h+j,z},CactusStem))return;
            auto tip=[&](Cell position,unsigned salt){
                unsigned stage=Hash(position.x+salt,position.z,n)%10;
                put(position,stage<3?FruitingCrown:stage<8?FloweringCrown:CactusCrown);
            };
            tip({x,h+tall+1,z},11);
            int dir=(n>>9)%4;
            for(int side=0;side<(tall>=4?2:1);++side){
                int face=(dir+side*2)%4;
                Block arm=Block(int(CactusArm)+face);
                Cell d=CactusSupport(arm);
                Cell p{x-d.x,h+tall-1-side,z-d.z};
                if(put(p,arm))tip({p.x,p.y+1,p.z},side+23);
            }
            return;
        }
        if(!HasTreeSeed(x,z,c))return;
        // Keep species local to their habitat. The roll selects a silhouette within that habitat.
        const bool pine=c.habitat==Habitat::Taiga||c.habitat==Habitat::Rocky;
        const bool blossom=c.habitat==Habitat::Meadow||std::string_view(c.biomeName)=="Cherry grove";
        const TreeSpecies species=pine?TreeSpecies::Fir:blossom?TreeSpecies::Cherry:TreeSpecies::Elder;
        const bool special=blossom||c.habitat==Habitat::Jungle||
            ((pine||c.habitat==Habitat::Forest||c.habitat==Habitat::Marsh)&&(n>>12)%3==0);
        if(((n>>22)&3)!=0&&(special||(n>>13)%3!=0)){
            const int kind=special?2+int(species):int(pine);
            const auto pattern=forestPatterns[kind];
            const int turn=(n>>25)&3;
            const auto axis=Cardinal[turn];
            auto position=[&](ForestVoxel v){
                return Cell{x+axis.x*v.x-axis.z*v.z,h+1+v.y,z+axis.z*v.x+axis.x*v.z};
            };
            if(h+1+pattern.back().y>TopY())return;
            for(const auto v:pattern){
                if(v.y>0)break;
                if(v.shape!=-1)continue;
                const auto p=position(v);
                const int bed=At(p.x,p.z).height;
                if(std::abs(bed-h)>1||Water(p.x,bed+1,p.z))return;
            }
            for(const auto v:pattern){
                auto p=position(v);
                const Block block=patternBlock(kind,v.shape,(v.dir+turn)&3);
                if(v.y==0){
                    const int bed=At(p.x,p.z).height;
                    if(v.shape==-1)for(int y=bed+1;y<p.y;++y)put({p.x,y,p.z},block);
                    if(IsRoot(block)){
                        if(std::abs(bed-h)>1)continue;
                        p.y=bed+1;
                    }
                }
                put(p,block);
            }
            return;
        }
        if(special){
            const bool fir=species==TreeSpecies::Fir,elder=species==TreeSpecies::Elder;
            const int height=(fir?15:elder?12:8)+int((n>>8)%(fir?6:elder?5:3));
            if(h+height+3>TopY())return;
            if(elder)for(int a=0;a<2;++a)for(int b=0;b<2;++b){
                const int ground=At(x+a,z+b).height;
                Block soil=Get(x+a,ground,z+b);
                if(std::abs(ground-h)>1||(soil!=Block::Grass&&soil!=Block::Soil))return;
            }
            Block trunk=ForestPiece(species,0),leaf=ForestPiece(species,1);
            int heading=int(n>>16)&3,hand=(n&(1u<<23))?1:-1;
            std::array<Cell,24> spine{};
            int cx=x,cz=z;
            for(int y=1;y<=height;++y){
                if(!fir&&(y==height/2||(species==TreeSpecies::Cherry&&y==height-2))){
                    put({cx,h+y,cz},trunk);
                    Cell bend=Cardinal[y==height/2?heading:(heading+hand+4)%4];
                    cx+=bend.x;cz+=bend.z;
                }
                spine[y]={cx,h+y,cz};
                put(spine[y],trunk);
                if(elder&&y<height/2){
                    for(int a=0;a<2;++a)for(int b=0;b<2;++b){
                        if(y==1)for(int bed=At(cx+a,cz+b).height+1;bed<h+1;++bed)put({cx+a,bed,cz+b},trunk);
                        if(a+b<2||y<height/3)put({cx+a,h+y,cz+b},trunk);
                    }
                }
            }
            auto foliage=[&](Cell center,int width,int length,int depth){
                for(int dy=-1;dy<=depth;++dy)for(int dz=-length;dz<=length;++dz)for(int dx=-width;dx<=width;++dx){
                    float radius=float(dx*dx)/(width*width)+float(dz*dz)/(length*length);
                    float edge=.90f+.11f*float(Hash(center.x+dx,center.z+dz,n)&3);
                    if(dy==-1)edge*=fir?.35f:.48f;
                    if(dy==depth&&dy>0)edge*=.56f;
                    if(radius<=edge)put({center.x+dx,center.y+dy,center.z+dz},leaf);
                }
            };
            auto stepTo=[](Cell p,int dir,int rise){
                return Cell{p.x+Cardinal[dir].x,p.y+rise,p.z+Cardinal[dir].z};
            };
            auto limb=[&](Cell p,int style,int dir){put(p,ForestPiece(species,style+dir));};
            if(fir){
                for(int y=3,whorl=0;y<height;y+=3,++whorl){
                    const int reach=1+(height-y)/5;
                    for(int d=0;d<4;++d){
                        Cell tip=spine[y];int dir=(heading+d+whorl)%4;
                        int len=std::max(1,reach-int(((n>>(d+whorl))&3)==0));
                        int rise=0;
                        for(int k=0;k<len;++k){
                            tip=stepTo(tip,dir,rise);
                            int stage=std::max(0,3-len)+k;
                            limb(tip,stage==0?2:stage==1?54:stage==2?30:38,dir);
                            rise=stage==2?-1:0;
                            if(k+1<len)for(int side:{-1,1})put(stepTo(tip,(dir+side+4)%4,0),leaf);
                            put({tip.x,tip.y+1,tip.z},leaf);
                        }
                        put(stepTo(tip,dir,rise),leaf);
                    }
                    foliage(spine[y+1],std::min(2,reach),std::min(2,reach),0);
                }
                const float skirt=3.8f+.35f*float((n>>18)&3);
                for(int y=2;y<=height;++y){
                    const float taper=1.f-float(y-2)/(height-1);
                    const float radius=.72f+skirt*taper*(y%3==0?1.f:y%3==1?.84f:.64f);
                    int width=int(std::ceil(radius));
                    for(int a=-width;a<=width;++a)for(int b=-width;b<=width;++b){
                        float diagonal=float(std::min(std::abs(a),std::abs(b)));
                        float edge=radius+.14f*float(Hash(x+a,z+b,n^unsigned(y/3))%3);
                        if(a*a+b*b+.42f*diagonal*diagonal<=edge*edge)
                            put({x+a,h+y,z+b},leaf);
                    }
                }
                foliage(spine[height-1],1,1,1);
                put({cx,h+height+1,cz},leaf);
            }else{
                for(int d=0;d<4;++d){
                    int dir=(heading+d)%4,turn=((d&1)?-hand:hand),side=(dir+turn+4)%4;
                    Cell p=spine[height-(elder?6:4)+(d%3)];
                    if(elder&&p.y-h<height/2){p.x+=Cardinal[dir].x>0;p.z+=Cardinal[dir].z>0;}
                    p=stepTo(p,dir,0);limb(p,34,dir);
                    p=stepTo(p,dir,1);limb(p,turn<0?18:22,dir);
                    for(int twig:{dir,side}){
                        Cell tip=stepTo(p,twig,0);
                        if(elder&&twig==dir){
                            int fork=-turn,outer=(twig+fork+4)%4;
                            limb(tip,fork<0?42:46,twig);
                            auto spur=stepTo(tip,outer,0);limb(spur,38,outer);
                            foliage({spur.x,spur.y+1,spur.z},2,2,1);
                            tip=stepTo(tip,twig,0);
                        }else{
                            limb(tip,26,twig);
                            tip=stepTo(tip,twig,1);
                        }
                        limb(tip,38,twig);
                        foliage({tip.x,tip.y+1,tip.z},twig%2?2:3,twig%2?3:2,elder?2:1);
                    }
                    if(elder||d%2==0){
                        int bx=x+int(elder&&Cardinal[dir].x>0),bz=z+int(elder&&Cardinal[dir].z>0);
                        Cell root=stepTo({bx,h+1,bz},dir,0);
                        if(std::abs(At(root.x,root.z).height-h)<=1){
                            root.y=At(root.x,root.z).height+1;limb(root,14,dir);
                        }
                    }
                }
                foliage(spine[height],elder?3:2,2,1);
            }
            return;
        }
        bool ancient=!pine&&((n>>13)%3==0);
    int tall=(pine?7:4)+int((n>>10)%3)+(ancient?4:0);
    bool wide=ancient&&((n>>20)%3==0);
    if(wide)for(int zz=0;zz<2;++zz)for(int xx=0;xx<2;++xx){
        const int y=At(x+xx,z+zz).height;Block soil=Get(x+xx,y,z+zz);
        if((soil!=Block::Grass&&soil!=Block::Soil&&!(soil==Block::Mud&&c.habitat==Habitat::Marsh))||
           Water(x+xx,y+1,z+zz)||std::abs(y-h)>1)wide=false;
    }
    if(wide){
        for(int zz=0;zz<2;++zz)for(int xx=0;xx<2;++xx)
            for(int j=At(x+xx,z+zz).height+1;j<=h+tall-(xx+zz);++j)put({x+xx,j,z+zz},Block::Wood);
    }
    if(ancient){
        constexpr int dx[]={1,0,-1,0},dz[]={0,-1,0,1};
        for(int side=0;side<4;++side){
            int xx=dx[side],zz=dz[side],fork=h+tall-3+(side%2);
            int bx=x+(wide&&xx>0),bz=z+(wide&&zz>0);
            auto grow=[&](bool root){
                int dir=side,px=bx+xx,pz=bz+zz,py=root?std::max(h,int(At(px,pz).height))+1:fork;
                if(root&&std::abs(py-h-1)>1)return Cell{bx,h,bz};
                for(int stage=0;stage<3;++stage){
                    unsigned shape=Hash(side*7+stage,root?pz:px,n);
                    int turn=stage==1?int(shape%3)-1:0;
                    int out=(dir+turn+4)%4;
                    int nx=px+dx[out],nz=pz+dz[out];
                    int rise=root?std::clamp(int(At(nx,nz).height)+1-py,-1,1):int((shape>>8)%3!=0);
                    if(root&&py<=At(px,pz).height)break;
                    bool forked=!root&&stage==1&&(side==int(n%4)||(shape&1u));
                    if(forked){
                        turn=shape&256?1:-1;out=dir;nx=px+dx[out];nz=pz+dz[out];rise=0;
                        if(!put({px,py,pz},ForkLink(turn,dir)))break;
                        int twig=(dir+turn+4)%4,tx=px+dx[twig],tz=pz+dz[twig];
                        int lift=int((shape>>10)&1);
                        if((shape&4u)&&put({tx,py,tz},TwigFork(-turn,twig))){
                            for(int d:{twig,dir}){
                                const int ux=tx+dx[d],uz=tz+dz[d];
                                if(put({ux,py,uz},TwigTip(d))){
                                    put({ux+dx[d],py,uz+dz[d]},Block::Leaves);
                                    put({ux,py+1,uz},Block::Leaves);
                                }
                            }
                        }else if(put({tx,py,tz},TreeLink(false,2,0,lift,twig))){
                            put({tx+dx[twig],py+lift,tz+dz[twig]},Block::Leaves);
                            put({tx+dx[twig],py+lift+1,tz+dz[twig]},Block::Leaves);
                        }
                    }else if(!put({px,py,pz},TreeLink(root,stage,turn,rise,dir)))break;
                    px=nx;pz=nz;py+=rise;dir=out;
                }
                return Cell{px,py,pz};
            };
            Cell end=grow(false);if(wide||((n>>17)&1))grow(true);
            int cx=end.x,cz=end.z;
            for(int a=-1;a<=1;++a)for(int b=-1;b<=1;++b){
                put({cx+a,end.y,cz+b},Block::Leaves);
                if(!a||!b)put({cx+a,end.y+1,cz+b},Block::Leaves);
            }
        }
    }
        for(int j=1;j<=tall;++j)put({x,h+j,z},Block::Wood);
        if(pine){
            for(int y=2;y<=tall+1;++y){
                const int ring=y>=tall?0:std::min(3,1+(tall-y)/3)-(y%3==1?1:0);
                for(int a=-ring;a<=ring;++a)for(int b=-ring;b<=ring;++b)
                    if(a*a+b*b<=ring*ring+1)put({x+a,h+y,z+b},Block::Pine);
                if(y%3==2&&ring>0)for(int d=0;d<4;++d){
                    Cell v=Cardinal[d];put({x+v.x,h+y,z+v.z},TreeLink(false,2,0,0,d));
                    put({x+(ring+1)*v.x,h+y-1,z+(ring+1)*v.z},Block::Pine);
                }
            }
        }else{
            for(int d=0;d<4;++d){
                Cell v=Cardinal[d];int reach=1+int((n>>(d+16))&1),cy=h+tall-(d%2);
                for(int k=1;k<=reach;++k)put({x+k*v.x,cy-1,z+k*v.z},TreeLink(false,k==1?1:2,0,0,d));
                int cx=x+reach*v.x,cz=z+reach*v.z;
                for(int dy=-1;dy<=1;++dy)for(int a=-2;a<=2;++a)for(int b=-2;b<=2;++b)
                    if(a*a+b*b<=(dy==0?4:2))put({cx+a,cy+dy,cz+b},Block::Leaves);
            }
            for(int a=-1;a<=1;++a)for(int b=-1;b<=1;++b)put({x+a,h+tall+1,z+b},Block::Leaves);
        }

}
void VoxelWorld::Decorate(){
    auto put=[&](Cell p,Block b){if(Inside(p.x,p.y,p.z)&&p.y>At(p.x,p.z).height){auto k=Key(p.x,p.y,p.z);if(b==Block::Wood||b==Block::Shrine||!trees_.contains(k))trees_[k]=b;
        if(b==Block::Shrine&&Water(p.x,p.y,p.z))SetWater(p,0);TrackColumnTop(p);PutExtra(p);}};
    for(auto chunk:resident_)explored_.insert(chunk);
    for(int z=0;z<Side;++z)for(int x=0;x<Side;++x)Populate(x,z,true);
    beacon.y=std::max(SeaCell()+1,int(At(beacon.x,beacon.z).height)+1);
    for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
        for(int y=std::min<int>(At(beacon.x+x,beacon.z+z).height+1,beacon.y);y<=beacon.y;++y)
            put({beacon.x+x,y,beacon.z+z},Block::Shrine);
    }
    for(int y=1;y<=3;++y)put({beacon.x,beacon.y+y,beacon.z},Block::Shrine);
    spawn={80,At(80,104).height+1,104};
    if(Modern()&&Water(spawn.x,spawn.y,spawn.z)){
        int best=Side*Side*2;
        spawn={beacon.x-1,beacon.y+1,beacon.z};
        for(int z=0;z<Side;++z)for(int x=0;x<Side;++x){
            int y=At(x,z).height+1,dist=(x-80)*(x-80)+(z-104)*(z-104);
            if(dist<best&&IsSolid(Get(x,y-1,z))&&!Water(x,y,z)&&Get(x,y,z)==Block::Air&&Get(x,y+1,z)==Block::Air){
                spawn={x,y,z};best=dist;
            }
        }
    }
    player.x=spawn.x+.5f;player.z=spawn.z+.5f;player.y=spawn.y+.02f+(IsSlab(Get(spawn.x,spawn.y,spawn.z))?.5f:0.f);
    player.yaw=-.34f;player.pitch=.045f;
    int sx=63,sz=98;for(int x=48;x<=86;++x)if(At(x,sz).height<At(sx,sz).height)sx=x;
    if(!Modern())AddWater({sx,std::max(5,int(At(sx,sz).height)+3),sz},Full);
    for(int i=0;i<Grid*Grid;++i){dirty.insert(i);waterDirty.insert(i);}
}
Block VoxelWorld::BodyMaterial(int x,int y,int z) const {
    const Block block=Get(x,y,z);
    if(!IsCanopy(block))return block;
    for(const auto side:std::array<Cell,6>{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}})
        if(!IsCanopy(Get(x+side.x,y+side.y,z+side.z)))return Block::Air;
    return block;
}
Block VoxelWorld::Get(int x,int y,int z) const {
    auto result=BaseBlock(x,y,z);
    if(result!=Block::Air||y<=FloorY()||y>TopY()||!Inside(x,y,z))return result;
    if(Hash(x,z,uint32_t(recipe.seed)^uint32_t(y)*0x96325du)%89!=0)return result;
    const int ground=At(x,z).height;
    if(y>ground+1||Hash(x,z,uint32_t(recipe.seed)^uint32_t(y)*0x41c64e6du^0xa501u)%(y>ground?4:2)!=0)return result;
    if(edits_.contains(Key(x,y,z))||Water(x,y,z)||Lava({x,y,z}))return result;
    Block floor=BaseBlock(x,y-1,z);
    if((floor>=Block::Grass&&floor<=Block::Bedrock)||floor==Block::Gravel||floor==Block::Mud||
       IsGroundMaterial(floor)||IsIce(floor)||MineralIndex(floor)>=0)return StoneFragments;
    return result;
}
Block VoxelWorld::BaseBlock(int x,int y,int z) const {
    if(!Inside(x,y,z)||y<FloorY()||y>TopY())return Block::Air;
    auto k=Key(x,y,z);auto e=edits_.find(k);if(e!=edits_.end())return e->second;
    int depth=At(x,z).height-y;
    if(Modern()){
        auto base=NativeChunk(x,z).At(x,y,z);
        if(base!=Block::Air&&base!=Block::Water)return base;
        if(depth>=0)return Block::Air;
    }
    if(depth<0){auto t=trees_.find(k);return t==trees_.end()?PlantAt(x,y,z):t->second;}
    if(y==Bottom)return Block::Bedrock;
    if(y<=Bottom+2)return Block::Deep;
    if(y>Bottom+2&&CaveAir(x,y,z))return Block::Air;
    if(depth>23)return VeinMaterial(x,y,z,depth,uint32_t(recipe.seed),Block::Deep);
    auto r=At(x,z).region;
    if(!depth && x==81 && z==101)return Block::Flagstone;
    if(!depth && r==Region::Shore){unsigned bank=Hash(x/5,z/5,uint32_t(recipe.seed))%8;return bank==0?Block::Mud:bank==1?Block::Gravel:Block::Sand;}
    if(!depth)return r==Region::Alpine?Block::Snow:r==Region::Shore?Block::Sand:Block::Grass;
    if(r==Region::Shore&&depth<=8){
        if(depth>=3)return (Hash(x/48,z/48,uint32_t(recipe.seed))&3)==0?RedSandstone:Sandstone;
        if((Hash(x/9,z/9,uint32_t(recipe.seed))&3)==0)return RiverClay;
    }
    if(depth<4)return r==Region::Shore?Block::Sand:Block::Soil;
    return VeinMaterial(x,y,z,depth,uint32_t(recipe.seed),Block::Stone);
}
void VoxelWorld::TouchSurvey(ChunkPos pos)const{
    if(!charted.contains(pos))return;
    uint64_t version=++mapRevision;
    for(auto& level:surveyVersions_){
        level[pos]=version;
        pos.first=int(std::floor(pos.first*.5));pos.second=int(std::floor(pos.second*.5));
    }
}
void VoxelWorld::ExpandChart(ChunkPos pos)const{
    chartPages.insert(ChartPage(pos));
    if(charted.size()==1)chartBounds={pos.first,pos.second,pos.first,pos.second};
    else{
        chartBounds[0]=std::min(chartBounds[0],pos.first);chartBounds[1]=std::min(chartBounds[1],pos.second);
        chartBounds[2]=std::max(chartBounds[2],pos.first);chartBounds[3]=std::max(chartBounds[3],pos.second);
    }
}
void VoxelWorld::ChartChunk(ChunkPos pos)const{
    if(!charted.insert(pos).second)return;
    ExpandChart(pos);unpainted.insert(pos);TouchSurvey(pos);
    // Discovery changes the feathered border of neighboring paintings too.
    for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
        if(!x&&!z)continue;
        const auto page=ChartPage({pos.first+x,pos.second+z});
    }
}
uint64_t VoxelWorld::SurveyStamp(int lod,ChunkPos pos)const{
    const auto& level=surveyVersions_[lod];auto found=level.find(pos);
    return found==level.end()?0:found->second;
}
bool VoxelWorld::Charted(int x,int z)const{return charted.contains(chunkAt(x,z));}
bool VoxelWorld::Explored(int x,int z)const{return explored_.contains(chunkAt(x,z));}
Block VoxelWorld::MapSurface(int x,int z,int& height) const{
    const auto& c=At(x,z);
    if(!Modern()&&!scenery_&&!Explored(x,z)&&c.height<RiverCellY){height=RiverCellY;return Block::Water;}
    int top=std::max(int(c.height)+16,SeaCell()+2);
    if(Modern())top=std::max<int>(top,NativeChunk(x,z).rainTop[(z&15)*16+(x&15)]);
    auto it=editTops_.find({x,z});if(it!=editTops_.end())top=std::max(top,it->second);
    for(int y=top;y>=FloorY();--y){
        Block block=Get(x,y,z);
        if(Water(x,y,z)&&!IsSolid(block)){height=y;return Block::Water;}
        if(IsSolid(block)||block==Block::Flower||block==Block::Reed){height=y;return block;}
    }
    height=FloorY();return recipe.terrain==TerrainPreset::FloatingIslands?Block::Air:Block::Bedrock;
}
bool VoxelWorld::SceneryHasSkyIslands()const{
    const auto origin=ChunkOrigin(0);
    return Modern()&&NativeChunk(origin.x,origin.z).floating;
}
int VoxelWorld::MainlandHeight(int x,int z)const{
    if(Modern()&&recipe.terrain!=TerrainPreset::FloatingIslands){
        const auto& chunk=NativeChunk(x,z);
        if(chunk.floating)return chunk.mainland[(z&15)*16+(x&15)];
    }
    return At(x,z).height;
}
std::array<SurveyColumn,81> VoxelWorld::Horizon(int x,int z,int step)const{
    if(Modern())return terrain_->Horizon(x,z,step);
    std::array<SurveyColumn,81> result{};
    for(int j=0;j<9;++j)for(int i=0;i<9;++i){
        auto c=SampleColumn(x+i*step,z+j*step);
        const bool water=c.height<SeaCell();
        result[j*9+i]={short(std::max(int(c.height),SeaCell())),c.height,water?Block::Water:c.region==Region::Alpine?Block::Snow:Block::Grass,c.region,c.habitat};
    }
    return result;
}
SurfaceSheet VoxelWorld::SurveySurface(ChunkPos q) const{
    SurfaceSheet data{};
    const int west=q.first*Chunk-SurveyHalo,north=q.second*Chunk-SurveyHalo;
    for(int z=0;z<SurveyWidth;++z)for(int x=0;x<SurveyWidth;++x){
        int xx=west+x,zz=north+z;const auto c=At(xx,zz);int h=c.height;
        Block top=Get(xx,h,zz);
        while(!IsSolid(top)&&h>FloorY())top=Get(xx,--h,zz);
        const int waterTop=Modern()?NativeChunk(xx,zz).rainTop[(zz&15)*16+(xx&15)]:SeaCell();
        if(Modern()&&h<waterTop){
            for(int y=waterTop;y>h;--y)if(Water(xx,y,zz)){top=Block::Water;h=y;break;}
        }
        auto plant=Get(xx,c.height+1,zz);
        if(c.height+1>=h&&(plant==Block::Flower||plant==Block::Reed||IsSlab(plant))){top=plant;h=c.height+1;}
        data[z*SurveyWidth+x]={short(h),c.height,top,c.region,c.habitat};
    }
    auto consider=[&](KeyType k,Block b){
        auto p=Decode(k);int x=p.x-west,z=p.z-north;
        if(x<0||z<0||x>=SurveyWidth||z>=SurveyWidth)return;
        auto& col=data[z*SurveyWidth+x];
        if(p.y<col.surface||(p.y==col.surface&&IsSolid(col.block)))return;
        if(IsSolid(b)||b==Block::Flower||b==Block::Reed||b==Block::Water){
            col.block=b;col.surface=short(p.y);
        }
    };
    for(auto [k,b]:trees_)if(!edits_.contains(k))consider(k,b);
    for(auto [k,b]:edits_)consider(k,b);
    for(auto [k,units]:liquid_)if(units)consider(k,Block::Water);
    return data;
}

Block VoxelWorld::PlantAt(int x,int y,int z) const{
    if(recipe.terrain==TerrainPreset::Superflat)return Block::Air;
    const auto& c=At(x,z);if(y!=c.height+1)return Block::Air;
    const Block base=Get(x,y-1,z);
    const bool wet=Water(x,y,z)>0;
    const Block slab=SlabFor(base);
    if(!wet&&base!=CrystalIce&&slab!=Block::Air){
        constexpr Cell neighbors[]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
        for(auto d:neighbors){
            int nx=x+d.x,nz=z+d.z;
            if(At(nx,nz).height==y&&SlabFor(Get(nx,y,nz))!=Block::Air)return slab;
        }
    }
    const auto hash=c.decoration;
    if(c.habitat==Habitat::Desert&&(hash>>24)%4!=0)return Block::Air;
    const unsigned density=(recipe.plants+1)*(c.region==Region::Woodland?13:21);
    if(hash%100>=density)return Block::Air;
    const uint32_t patch=Hash(int(std::floor(x/6.f)),int(std::floor(z/6.f)),uint32_t(recipe.seed)+157);
    Block plant=Block::Air;
    if(wet){
        if(y<SeaCell()-16||Water(x,y+1,z)&&hash%3!=0)return Block::Air;
        plant=!Water(x,y+1,z)&&c.habitat!=Habitat::Ocean&&(hash>>11)%3==0?Block::Reed:Block::Pondweed;
    }else if(base==Block::Mud&&c.habitat==Habitat::Marsh&&(hash>>11)%3==0){
        plant=Block::Reed;
    }else{
        if(c.habitat==Habitat::Rocky&&base!=Block::Snow&&hash%4)return Block::Air;
        plant=base==Block::Snow?PlantBlock(hash%5==0?15:13):HabitatPlant(c.habitat,(hash>>15)%3?patch:hash>>19,hash>>9);
    }
    if(plant==Block::Air||!PlantSubstrate(plant,base,wet))return Block::Air;
    if(TallGrass(plant)){
        auto head=Key(x,y+1,z);auto edit=edits_.find(head);
        if(y>=Ceiling||(edit!=edits_.end()?edit->second!=Block::Air:trees_.contains(head)))return Block::Air;
    }
    return plant;
}
std::array<float,3> VoxelWorld::Current(int x,int y,int z) const{
    auto it=currents_.find(Key(x,y,z));
    if(it!=currents_.end())return it->second;
    if(Modern()&&Water(x,y,z)){
        const auto& streams=NativeChunk(x,z).streams;
        const int col=(z&15)*16+(x&15);
        auto span=std::lower_bound(streams.begin(),streams.end(),col,[](const auto& stream,int i){return stream.column<i;});
        for(;span!=streams.end()&&span->column==col;++span)
            if(y>=span->low&&y<=span->high)return span->velocity;
    }
    if(Modern()||y>RiverCellY||!Water(x,y,z))return {};
    float center=riverCenter(float(z),uint32_t(recipe.seed)),bank=std::abs(x-center);
    if(bank>=8.f||y<=At(x,z).height)return {};
    float ahead=riverCenter(float(z+1),uint32_t(recipe.seed))-center;
    int nextX=x+int(std::round(ahead)),prevX=x-int(std::round(center-riverCenter(float(z-1),uint32_t(recipe.seed))));
    if(!Water(nextX,y,z+1)||!Water(prevX,y,z-1))return {};
    int depth=RiverCellY-At(x,z).height;
    float grade=float(At(prevX,z-1).height-At(nextX,z+1).height);
    float speed=(1.f-bank/8.f)*std::clamp(.22f+.055f*depth+.055f*grade,.1f,.92f)*Water(x,y,z)/Full;
    float forward=speed/std::hypot(1.f,ahead);
    return {ahead*forward,0.f,forward};
}
std::vector<Cell> VoxelWorld::ReflectiveIceCells(int slot)const{
    auto pos=resident_[slot];std::vector<Cell> result;
    if(Modern())for(auto p:NativeChunk(pos.first*Chunk,pos.second*Chunk).reflectiveIce)
        {
            if(!edits_.contains(Key(p.x,p.y,p.z)))result.push_back(p);
            if(p.y==At(p.x,p.z).height&&!edits_.contains(Key(p.x,p.y+1,p.z))&&HasIceReflection(Get(p.x,p.y+1,p.z)))
                result.push_back({p.x,p.y+1,p.z});
        }
    for(auto k:Extras(pos)){
        auto it=edits_.find(k);
        if(it!=edits_.end()&&HasIceReflection(it->second))result.push_back(Decode(k));
    }
    return result;
}
std::vector<Cell> VoxelWorld::FluidFaces(int slot,bool lava)const{
    auto pos=resident_[slot];
    std::vector<Cell> faces;
    if(Modern()){
        const auto& chunk=NativeChunk(pos.first*Chunk,pos.second*Chunk);
        faces=lava?chunk.lavaFaces:chunk.waterFaces;
    }
    if(!Modern()){
        if(!lava)for(auto k:Wet(slot))faces.push_back(Decode(k));
        if(!lava)return faces;
    }
    std::set<KeyType> added;
    auto consider=[&](Cell p){
        if(chunkAt(p.x,p.z)!=pos)return;
        if(lava?Get(p.x,p.y,p.z)==TerrainLava:Water(p.x,p.y,p.z)>0)added.insert(Key(p.x,p.y,p.z));
    };
    auto changed=[&](KeyType k){
        auto p=Decode(k);consider(p);
        for(auto d:steps)consider({p.x+d.x,p.y+d.y,p.z+d.z});
        for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx)
            if(dx||dz){consider({p.x+dx,p.y,p.z+dz});consider({p.x+dx,p.y-1,p.z+dz});}
    };
    for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
        ChunkPos q{pos.first+x,pos.second+z};
        if(!lava)if(auto wet=wet_.find(q);wet!=wet_.end())for(auto k:wet->second)changed(k);
        for(auto k:Extras(q))if(edits_.contains(k))changed(k);
    }
    if(!added.empty()){
        for(auto p:faces)added.erase(Key(p.x,p.y,p.z));
        for(auto k:added)faces.push_back(Decode(k));
    }
    return faces;
}
int VoxelWorld::Water(int x,int y,int z) const {
    if(!Inside(x,y,z))return 0;auto it=liquid_.find(Key(x,y,z));if(it!=liquid_.end())return it->second;
    return Modern()&&y>=-64&&y<=319&&NativeChunk(x,z).At(x,y,z)==Block::Water?Full:0;
}
void VoxelWorld::Dirty(Cell p,std::set<int>& chunks) const {
    if(!Inside(p.x,p.y,p.z))return;
    const auto first=chunkAt(p.x-int(Inside(p.x-1,p.y,p.z)),p.z-int(Inside(p.x,p.y,p.z-1)));
    const auto last=chunkAt(p.x+int(Inside(p.x+1,p.y,p.z)),p.z+int(Inside(p.x,p.y,p.z+1)));
    for(int z=first.second;z<=last.second;++z)for(int x=first.first;x<=last.first;++x){
        const ChunkPos pos{x,z};
        const int slot=slotOf(pos);
        if(resident_[slot]==pos)chunks.insert(slot);
    }
}
uint64_t VoxelWorld::LightVersion(ChunkPos pos) const {
    auto it=lightVersions_.find(pos);
    return it==lightVersions_.end()?0:it->second;
}
void VoxelWorld::DirtyLighting(Cell p) {
    auto lo=chunkAt(p.x-LightHalo,p.z-LightHalo);
    auto hi=chunkAt(p.x+LightHalo,p.z+LightHalo);
    ++lightRevision_;
    for(int z=lo.second;z<=hi.second;++z)for(int x=lo.first;x<=hi.first;++x){
        const ChunkPos pos{x,z};
        lightVersions_[pos]=lightRevision_;
        const int slot=slotOf(pos);
        if(resident_[slot]!=pos)continue;
        dirty.insert(slot);
        lightingDirty.insert(slot);
    }
}
void VoxelWorld::TrackColumnTop(Cell p){
    auto [entry,inserted]=editTops_.try_emplace({p.x,p.z},p.y);
    if(!inserted&&entry->second<p.y)entry->second=p.y;
}
void VoxelWorld::PutExtra(Cell p) {
    for(auto d:steps){int x=p.x+d.x,y=p.y+d.y,z=p.z+d.z;if(Inside(x,y,z))extras_[chunkAt(x,z)].insert(Key(x,y,z));}
    extras_[chunkAt(p.x,p.z)].insert(Key(p.x,p.y,p.z));
}
void VoxelWorld::Wake(Cell p) {
    if(Inside(p.x,p.y,p.z))active_.insert(Key(p.x,p.y,p.z));
    for(auto d:steps){
        Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
        if(Water(q.x,q.y,q.z))active_.insert(Key(q.x,q.y,q.z));
        if(Lava(q))lavaActive_.insert(Key(q.x,q.y,q.z));
    }
    for(int dz=-1;dz<=1;dz+=2)for(int dx=-1;dx<=1;dx+=2){
        Cell q{p.x+dx,p.y,p.z+dz};
        if(Water(q.x,q.y,q.z))active_.insert(Key(q.x,q.y,q.z));
    }
}
bool VoxelWorld::Supported(Cell p,const Attachment& attachment) const {
    auto d=attachment.towardSupport;
    Cell support{p.x+d.x,p.y+d.y,p.z+d.z};
    return Inside(support.x,support.y,support.z)&&IsSolid(Get(support.x,support.y,support.z));
}
void VoxelWorld::Detach(Cell p,const Attachment& attachment) {
    if(Set(p,Block::Air))Drop(p,attachment.item);
}
int FacingDirection(float yaw){
    return (1-int(std::lround(std::remainder(yaw,6.283185307f)/1.570796327f))+4)%4;
}
Block VoxelWorld::JoinedStair(Cell p,Block b)const{
    int d=StairDirection(b);bool top=StairInverted(b);
    auto neighbor=[&](int side){auto v=Cardinal[side];return Get(p.x+v.x,p.y,p.z+v.z);};
    auto same=[&](Block n){return IsStair(n)&&StairInverted(n)==top;};
    for(int pass=0;pass<2;++pass){
        Block other=neighbor((d+2*pass)%4);
        if(!same(other))continue;
        int facing=StairDirection(other);
        if((facing%2)==(d%2))continue;
        Block guard=neighbor((facing+(pass?0:2))%4);
        if(same(guard)&&StairDirection(guard)==d)continue;
        bool left=facing==(d+1)%4;
        auto corner=pass?(left?StairShape::InnerLeft:StairShape::InnerRight):(left?StairShape::OuterLeft:StairShape::OuterRight);
        return StairState(b,d,top,corner);
    }
    return StairState(b,d,top);
}
std::optional<SlabPlacement> VoxelWorld::PlanSlab(Block item,Cell hit,Cell adjacent,Cell destination,float u,float v,float w) const{
    if(!IsSlab(item))return {};
    const Cell normal{adjacent.x-hit.x,adjacent.y-hit.y,adjacent.z-hit.z};
    auto compatible=[item](Block half){
        return IsSlab(half)&&SlabKind(half)==SlabKind(item)&&VerticalSlab(half)==VerticalSlab(item);
    };
    auto pair=[item](Cell c,Block half){
        return SlabPlacement{c,SlabState(item,VerticalSlab(item)?SlabForm::VerticalPair:SlabForm::HorizontalPair),half};
    };
    // Clicking the exposed middle plane fills that cell. Outer faces build next to it.
    constexpr Cell open[]={{0,1,0},{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
    const Block target=Get(hit.x,hit.y,hit.z);
    if(compatible(target)&&open[int(FormOf(target))]==normal)return pair(hit,target);
    SlabForm form;
    if(!VerticalSlab(item))form=(normal.y<0||(normal.y==0&&v>=.5f))?SlabForm::Top:SlabForm::Bottom;
    else if(normal.x)form=normal.x>0?SlabForm::West:SlabForm::East;
    else if(normal.z)form=normal.z>0?SlabForm::North:SlabForm::South;
    else if(std::abs(u-.5f)>=std::abs(w-.5f))form=u<.5f?SlabForm::West:SlabForm::East;
    else form=w<.5f?SlabForm::North:SlabForm::South;
    const Block there=Get(destination.x,destination.y,destination.z);
    if(compatible(there)&&(int(FormOf(there))^1)==int(form))return pair(destination,there);
    if(IsSolid(there))return {};
    return SlabPlacement{destination,SlabState(item,form),there};
}
bool VoxelWorld::PlaceTimber(Cell p,Cell support,Block item,int fallback){
    bool root=IsRoot(item);
    Block parent=Get(support.x,support.y,support.z);
    int dir=fallback;
    for(int i=0;i<4;++i)if(p.x-support.x==Cardinal[i].x&&p.z-support.z==Cardinal[i].z)dir=i;
    if(ForestBranch(item)){
        int stage=root?3:0;
        if(!root&&ForestBranch(parent)&&SpeciesOf(parent)==SpeciesOf(item)&&!IsRoot(parent))
            stage=std::min(2,1+(ForestPart(parent)-2)/4);
        return Set(p,ForestPiece(SpeciesOf(item),2+stage*4+dir));
    }
    bool linked=TreePart(parent)&&!ForestBranch(parent)&&IsRoot(parent)==root;
    int stage=0;Block replacement=parent;
    int side=p.y>support.y?4:p.y<support.y?5:dir;
    Block placed=TreeLink(root,0,0,0,dir);
    if(side>=4)placed=TimberJoint(root,(1<<(side^1))|(1<<dir));
    if(linked){
        unsigned sockets=0;
        for(int i=0;i<6;++i){
            Cell d=i<4?Cardinal[i]:Cell{0,i==4?1:-1,0};
            Block n=Get(support.x+d.x,support.y+d.y,support.z+d.z);
            if(IsTrunk(n)||(TreePart(n)&&IsRoot(n)==root))sockets|=1u<<i;
        }
        bool joint=IsTimberJoint(parent);
        int incoming=joint?dir:(int(parent)-int(Block::BranchE))%4;
        int shape=!joint&&int(parent)>=FirstTreeLink?(int(parent)-FirstTreeLink)/4:-1;
        int parentStage=shape<0?0:shape<54?(shape/9)%3:shape<56?1:2;
        stage=std::min(2,parentStage+1);
        if(side<4)placed=TreeLink(root,stage,0,0,dir);
        sockets|=1u<<side;
        int delta=(dir-incoming+4)%4;
        if(side>=4||joint||std::popcount(sockets)>2||delta==2){
            if(joint)sockets|=TimberMask(parent);
            else sockets|=1u<<((incoming+2)%4);
            replacement=TimberJoint(root,sockets);
        }else replacement=TreeLink(root,parentStage,delta==3?-1:delta,0,incoming);
    }
    if(!Set(p,placed))return false;
    if(replacement!=parent)Set(support,replacement);
    return true;
}
bool VoxelWorld::Set(Cell p,Block b) {
    if(StationPart(b))return b==StationItem(b)&&PlaceBench(p,0,b);
    Block previous=Get(p.x,p.y,p.z);
    if(StationPart(previous)){
        if(b!=Block::Air)return false;
        Cell a=BenchAnchor(p,previous);
        auto at=benches_.find(Key(a.x,a.y,a.z));
        if(at!=benches_.end()){
            auto& grid=*at->second;
            auto spill=[&](Stack s){if(s.amount){Drop(a,s.type);drops.back().amount=s.amount;drops.back().wear=s.wear;}};
            for(int i=0;i<36;++i)spill(grid.slots[i]);
            if(grid.remaining<=0)spill(grid.slots[36]);
            if(grid.remaining>0||grid.pattern>=0)for(auto s:grid.consumed)spill(s);
            if(player.station==at->second)player.station.reset();
            if(player.forging==at->second)player.forging.reset();
            benches_.erase(at);
        }
        if(AnvilPart(previous)){
            int odd=StationFacing(previous)%2;
            SetCell(a,Block::Air);SetCell({a.x+1-odd,a.y,a.z+odd},Block::Air);return true;
        }
        if(KilnPart(previous)){SetCell(a,Block::Air);SetCell({a.x,a.y+1,a.z},Block::Air);return true;}
        for(int n=0;n<8;++n){
            Cell c{a.x+(n&1),a.y+(n>>2),a.z+((n>>1)&1)};
            if(BenchPart(Get(c.x,c.y,c.z)))SetCell(c,Block::Air);
        }
        return true;
    }
    if(!SetCell(p,b))return false;
    if(SolidHeight(previous)>=1.f&&SolidHeight(b)<1.f){
        Cell above{p.x,p.y+1,p.z};Block top=Get(above.x,above.y,above.z);
        if((AnvilPart(top)||(BenchPart(top)&&BenchIndex(top)<4)||(KilnPart(top)&&StationIndex(top)==0))&&Set(above,Block::Air))Drop(above,StationItem(top));
    }
    return true;
}
std::optional<float> VoxelWorld::FootSupport(float x,float feetY,float z)const{
    float lower=feetY-.65f,upper=feetY+.52f;
    std::optional<float> best;
    auto sample=[&](float y){if(y>=lower&&y<=upper&&(!best||y>*best))best=y;};
    // Branches and roots can cross the edge of the cell that owns their mesh.
    for(int bx=int(std::floor(x-.25f));bx<=int(std::floor(x+.25f));++bx)
        for(int bz=int(std::floor(z-.25f));bz<=int(std::floor(z+.25f));++bz){
            float u=x-bx,v=z-bz;
            bool inside=u>=0&&u<1&&v>=0&&v<1;
            for(int by=int(std::floor(upper+1.0625f));by>=int(std::floor(lower-.6875f))-1;--by){
                auto b=BodyMaterial(bx,by,bz);
                if(!IsSolid(b))continue;
                if(ModelCollider(b)){
                    for(const auto& box:ModelBoxes(b,b==StoneFragments?FragmentForm(recipe.seed,{bx,by,bz}):-1))
                        if(u>=box.x0&&u<box.x1&&v>=box.z0&&v<box.z1)sample(by+box.y1);
                }else if(inside){
                    float height=BlockSurface(b,u,v);
                    if(height>0)sample(by+height);
                }
            }
        }
    return best;
}
bool VoxelWorld::CanPlaceBench(Cell a,Block station,int facing)const{
    const int width=StationWidth(station,facing);
    const int depth=StationDepth(station,facing);
    const int height=AnvilPart(station)?1:2;
    if(a.y<=FloorY()||a.y+height-1>TopY())return false;
    for(int n=0;n<width*depth;++n){
        int x=a.x+n%width,z=a.z+n/width;
        if(!Inside(x,a.y,z))return false;
        auto floor=Get(x,a.y-1,z);
        if(SolidHeight(floor)<1||IsStair(floor)||(IsSlab(floor)&&FormOf(floor)!=SlabForm::Top)||TreePart(floor)||IsCanopy(floor))return false;
        for(int y=a.y;y<a.y+height;++y)
            if(Get(x,y,z)!=Block::Air||Water(x,y,z)||Lava({x,y,z}))return false;
    }
    auto overlaps=[&](float x,float y,float z,float r,float h){
        return x+r>a.x&&x-r<a.x+width&&z+r>a.z&&z-r<a.z+depth&&y+h>a.y&&y<a.y+height;
    };
    if(overlaps(player.x,player.y,player.z,.3f,player.Height()))return false;
    for(auto& g:goblins)if(g.health>0&&overlaps(g.x,g.y,g.z,Goblin::Radius,Goblin::Height))return false;
    for(auto& d:dragons)if(d.health>0&&overlaps(d.x,d.y,d.z,d.BodyRadius(),d.BodyHeight()))return false;
    for(auto& [id,animal]:animals)if(animal.health>0&&overlaps(animal.x,animal.y,animal.z,.4f,1.f))return false;
    return true;
}
bool VoxelWorld::PlaceBench(Cell a,int facing,Block station){
    if(!CanPlaceBench(a,station,facing))return false;
    if(AnvilPart(station)){
        int odd=facing&1,id=int(StoneAnvil)+(facing&3)*2;
        SetCell(a,Block(id));SetCell({a.x+1-odd,a.y,a.z+odd},Block(id+1));return true;
    }
    if(KilnPart(station)){
        int id=int(station)+2*(facing&3);
        SetCell(a,Block(id));SetCell({a.x,a.y+1,a.z},Block(id+1));
        if(SteelPart(station)){
            auto grid=std::make_shared<WorkbenchGrid>();
            grid->anchor=a;grid->kiln=grid->steel=true;grid->facing=facing&3;
            benches_[Key(a.x,a.y,a.z)]=grid;
        }
        return true;
    }
    for(int n=0;n<8;++n){
        Cell c{a.x+(n&1),a.y+(n>>2),a.z+((n>>1)&1)};
        SetCell(c,Block(int(WoodBench)+(facing&3)*8+n));
    }
    return true;
}
bool VoxelWorld::OpenBench(Cell p){
    Block b=Get(p.x,p.y,p.z);if(!StationPart(b))return false;
    player.forging.reset();auto a=BenchAnchor(p,b);auto& grid=benches_[Key(a.x,a.y,a.z)];
    if(!grid)grid=std::make_shared<WorkbenchGrid>();
    grid->anvil=AnvilPart(b);grid->anchor=a;grid->kiln=KilnPart(b);grid->steel=SteelPart(b);grid->facing=StationFacing(b);player.station=grid;return true;
}
void VoxelWorld::RollWorkshopExperience(const WorkbenchGrid& grid){
    if(!grid.slots.back().amount)return;
    auto serial=++workshopRolls_;
    auto roll=Hash(grid.anchor.x,grid.anchor.z,uint32_t(recipe.seed)^serial*0x9e3779b9u);
    if(roll%100>=(grid.anvil?50u:35u))return;
    auto at=grid.Contact();at[1]+=.2f;
    if(grid.kiln){
        constexpr int frontX[]={0,-1,0,1},frontZ[]={-1,0,1,0};
        at={grid.anchor.x+.5f+.78f*frontX[grid.facing],grid.anchor.y+.88f,grid.anchor.z+.5f+.78f*frontZ[grid.facing]};
        if(IsSolid(Get(int(std::floor(at[0])),int(std::floor(at[1])),int(std::floor(at[2])))))
            at={grid.anchor.x+.5f,grid.anchor.y+2.15f,grid.anchor.z+.5f};
    }
    const int xp=grid.anvil?2+int((roll/100)%4):1+int((roll/100)%3);
    experienceOrbs.push_back({at[0],at[1],at[2],1.8f,0,xp});
}
void VoxelWorld::StepCraft(float dt){
    dt=std::clamp(dt,0.f,.15f);
    player.craftRemaining=std::max(0.f,player.craftRemaining-dt);
    for(auto& [anchor,grid]:benches_){
        if(grid->anvil){
            grid->sparkAge+=dt;
            if(grid->stroke>0){
                grid->stroke=std::max(0.f,grid->stroke-dt);
                if(grid->pendingHit&&grid->stroke<=.24f){
                    grid->pendingHit=false;
                    if(player.forging==grid&&player.ForgeInReach()){
                        ++grid->hits;grid->perfect+=int(grid->onMark);grid->sparkAge=0;
                        player.belt[player.selected].Wear();
                        if(grid->hits>=grid->Blows()){
                            int grade=grid->perfect*5>=grid->hits*4?2:grid->perfect*2>=grid->hits?1:0;
                            auto item=ForgedItem(grid->pattern,grade);
                            if(grid->perfect>0){
                                grid->slots.back()={item,1,grade==0?Durability(item)/3:0};
                                RollWorkshopExperience(*grid);
                            }
                            grid->consumed.clear();grid->pattern=-1;
                        }
                    }
                }
            }
            if(player.forging==grid){
                if(!player.health||player.station||mountedDragon||!player.ForgeInReach()||
                   (grid->pattern<0&&grid->sparkAge>=.85f))player.forging.reset();
                else grid->phase=std::fmod(grid->phase+dt*(.86f+.21f*std::max(0,grid->pattern)+.28f*grid->hits/grid->Blows()),2.f);
            }
        }
        if(grid->steel)grid->door=std::clamp(grid->door+(player.station==grid?1.f:-1.f)*dt*2.f,0.f,1.f);
        if(grid->kiln){
            float target=grid->remaining>0?810.f:20.f;
            grid->temperature=std::lerp(grid->temperature,target,1.f-std::exp(-dt*(grid->remaining>0?.48f:.075f)));
        }
        if(grid->remaining<=0)continue;
        grid->remaining=std::max(0.f,grid->remaining-dt);
        if(grid->remaining==0){
            if(grid->kiln)RollWorkshopExperience(*grid);
            grid->consumed.clear();
        }
    }
}
bool VoxelWorld::SetCell(Cell p,Block b) {
    if(!KnownBlock(int(b))||IsDesertIngredient(b)||b==TerrainLava||b==Block::Water || !Inside(p.x,p.y,p.z)||p.y<=FloorY()||p.y>TopY())return false;
    const Block previous=Get(p.x,p.y,p.z);
    const Cell below{p.x,p.y-1,p.z};
    if(Modern()&&previous==Block::Bedrock)return false;
    const bool upperOfGrass=previous==Block::Air&&TallGrass(Get(below.x,below.y,below.z));
    if(upperOfGrass&&b==Block::Air)return Set(below,CutGrass(Get(below.x,below.y,below.z)));
    if(previous==b||previous==Block::Shrine)return false;
    if(IsCactus(b)){
        Cell d=CactusSupport(b);Block support=Get(p.x+d.x,p.y+d.y,p.z+d.z);
        if(Water(p.x,p.y,p.z)||!(IsCactus(support)||(!IsCactusArm(b)&&support==Block::Sand)))return false;
        if(IsCactusArm(b)&&support!=CactusStem)return false;
    }
    if(IsPlant(b)&&!PlantSubstrate(b,Get(below.x,below.y,below.z),Water(p.x,p.y,p.z)>0))return false;
    if(TallGrass(b)&&(p.y==TopY()||Get(p.x,p.y+1,p.z)!=Block::Air))return false;
    if(const auto* mount=AttachmentFor(b);mount&&!Supported(p,*mount))return false;
    if(IsTorch(b)&&Water(p.x,p.y,p.z)>0)return false;
    if(previous==TerrainLava&&b!=Block::Air&&!IsSolid(b))return false;
    const bool lightChanged=previous==TerrainLava||IsTorch(previous)||IsTorch(b)||MineralRadiance(previous)!=MineralRadiance(b)||BlocksLight(previous)!=BlocksLight(b);
    const bool movingLava=previous==TerrainLava;
    int displaced=IsSolid(b)?(movingLava?Lava(p):Water(p.x,p.y,p.z)):0;
    if(displaced){
        std::vector<Cell> queue{p};std::set<KeyType> visited{Key(p.x,p.y,p.z)};
        std::vector<std::pair<Cell,int>> transfers;
        for(size_t i=0;i<queue.size()&&displaced;++i)for(Cell d:steps){
            Cell q{queue[i].x+d.x,queue[i].y+d.y,queue[i].z+d.z};
            if(!Inside(q.x,q.y,q.z)||q.y<=FloorY()||q.y>TopY()||!visited.insert(Key(q.x,q.y,q.z)).second||IsSolid(Get(q.x,q.y,q.z)))continue;
            if(movingLava?Water(q.x,q.y,q.z):Lava(q))continue;
            int n=movingLava?Lava(q):Water(q.x,q.y,q.z),move=std::min(displaced,Full-n);
            if(move){transfers.emplace_back(q,n+move);displaced-=move;if(!displaced)break;}
            if(n)queue.push_back(q);
        }
        if(displaced)return false;
        if(movingLava){
            SetLava(p,0);
            for(auto [q,n]:transfers)SetLava(q,n);
        }else{
            SetWater(p,0);
            for(auto [q,n]:transfers){SetWater(q,n);Wake(q);}
        }
    }
    auto key=Key(p.x,p.y,p.z);
    if(upperOfGrass)Set(below,Block::Air);
    if(IsTrunk(previous))stumpCells_.erase(key);
    if(IsSolid(previous)){
        const Cell above{p.x,p.y+1,p.z};
        const Block plant=Get(above.x,above.y,above.z);
        if(IsPlant(plant)&&!PlantSubstrate(plant,b,Water(above.x,above.y,above.z)>0)&&Set(above,Block::Air))
            DropMined(above,plant,Block::Air);
        else if(plant==StoneFragments&&!IsSolid(b)&&Set(above,Block::Air))Drop(above,plant);
    }
    if(previous==TerrainLava)lavaAmounts_.erase(key);
    if(IsTorch(previous))torches_.erase(key);
    if(IsTorch(b))torches_.insert(key);
    TouchSurvey(chunkAt(p.x,p.z));TrackColumnTop(p);edits_[key]=b;PutExtra(p);Dirty(p,dirty);Dirty(p,waterDirty);if(lightChanged)DirtyLighting(p);Wake(p);
    CheckGrass(p);CheckGrass(below);
    if(IsCactus(previous)||previous==Block::Sand){
        for(Cell d:steps){
            Cell q{p.x-d.x,p.y-d.y,p.z-d.z};
            if(!Inside(q.x,q.y,q.z))continue;
            const Block child=Get(q.x,q.y,q.z);
            if(!IsCactus(child)||CactusSupport(child)!=d)continue;
            const bool supported=IsCactusArm(child)?b==CactusStem:IsCactus(b)||b==Block::Sand;
            if(!supported&&Set(q,Block::Air))Drop(q,child);
        }
    }
    if((TreePart(previous)||IsTrunk(previous))&&b==Block::Air){
        for(int i=0;i<6;++i){
            auto d=i<4?Cardinal[i]:Cell{0,i==4?1:-1,0};Cell q{p.x-d.x,p.y-d.y,p.z-d.z};
            auto neighbor=edits_.find(Key(q.x,q.y,q.z));
            if(neighbor==edits_.end()||!IsTimberJoint(neighbor->second))continue;
            int mask=TimberMask(neighbor->second)&~(1<<i);
            if(mask){neighbor->second=TimberJoint(IsRoot(neighbor->second),mask);Dirty(q,dirty);TouchSurvey(chunkAt(q.x,q.z));}
        }
    }
    if(IsStair(previous)||IsStair(b)){
        auto refresh=[&](Cell q){
            auto it=edits_.find(Key(q.x,q.y,q.z));
            if(it==edits_.end()||!IsStair(it->second))return;
            Block joined=JoinedStair(q,it->second);
            if(joined!=it->second){it->second=joined;Dirty(q,dirty);Dirty(q,waterDirty);TouchSurvey(chunkAt(q.x,q.z));}
        };
        refresh(p);
        for(auto d:Cardinal)refresh({p.x+d.x,p.y,p.z+d.z});
    }
    if(IsSolid(previous)&&!IsSolid(b)){
        for(Cell d:steps){
            Cell neighbor{p.x-d.x,p.y-d.y,p.z-d.z};
            if(!Inside(neighbor.x,neighbor.y,neighbor.z))continue;
            auto* mount=AttachmentFor(Get(neighbor.x,neighbor.y,neighbor.z));
            if(mount&&mount->towardSupport==d)Detach(neighbor,*mount);
        }
    }
    return true;
}
void VoxelWorld::CheckGrass(Cell p){
    if(!Inside(p.x,p.y,p.z))return;
    auto key=Key(p.x,p.y,p.z);
    if(SlabBase(Get(p.x,p.y,p.z))==Block::Grass&&CoversGrass(Get(p.x,p.y+1,p.z)))
        coveredGrass_.try_emplace(key,tick_);
    else coveredGrass_.erase(key);
}
void VoxelWorld::DecayGrass(){
    const int cx=int(std::floor(player.x)),cz=int(std::floor(player.z));
    for(unsigned i=0;i<16;++i){
        unsigned col=((tick_*16+i)*4051u)%4096;
        int x=cx+int(col%64)-32,z=cz+int(col/64)-32;
        CheckGrass({x,At(x,z).height,z});
    }
    if(tick_%4)return;
    std::vector<KeyType> due;
    for(auto [k,start]:coveredGrass_)if(tick_-start>=80){due.push_back(k);if(due.size()==32)break;}
    for(auto k:due){
        Cell p=Decode(k);coveredGrass_.erase(k);
        Block grass=Get(p.x,p.y,p.z),cover=Get(p.x,p.y+1,p.z);
        if(SlabBase(grass)!=Block::Grass||!CoversGrass(cover))continue;
        Set(p,(IsSlab(grass)||PairedSlab(grass))?SlabState(SlabFor(Block::Soil),FormOf(grass)):Block::Soil);
    }
}
const std::vector<Cell>& VoxelWorld::NativeLavaFaces(ChunkPos pos) const{
    static const std::vector<Cell> empty;
    return Modern()?NativeChunk(pos.first*Chunk,pos.second*Chunk).lavaFaces:empty;
}
const std::vector<Cell>& VoxelWorld::NativeGlowOres(ChunkPos pos) const{
    static const std::vector<Cell> empty;
    return Modern()?NativeChunk(pos.first*Chunk,pos.second*Chunk).glowOres:empty;
}
int VoxelWorld::Lava(Cell p)const{
    if(!Inside(p.x,p.y,p.z)||p.y<FloorY()||p.y>TopY())return 0;
    auto k=Key(p.x,p.y,p.z);
    if(auto edit=edits_.find(k);edit!=edits_.end()){
        if(edit->second!=TerrainLava)return 0;
        auto amount=lavaAmounts_.find(k);
        return amount==lavaAmounts_.end()?Full:amount->second;
    }
    return Modern()&&NativeChunk(p.x,p.z).At(p.x,p.y,p.z)==TerrainLava?Full:0;
}
float VoxelWorld::LavaHeight(Cell p)const{
    int n=Lava(p);
    return !n?0.f:Lava({p.x,p.y+1,p.z})?1.f:n*FullSurface/Full;
}
void VoxelWorld::TrackLavaCeiling(Cell p){
    auto [entry,inserted]=lavaCeilings_.try_emplace(chunkAt(p.x,p.z),p.y);
    if(!inserted&&entry->second<p.y)entry->second=p.y;
}
void VoxelWorld::SetLava(Cell p,int units){
    auto key=Key(p.x,p.y,p.z);
    int old=Lava(p);
    if(old==units)return;
    if(units&&IsTorch(Get(p.x,p.y,p.z)))Detach(p,*AttachmentFor(Get(p.x,p.y,p.z)));
    edits_[key]=units?TerrainLava:Block::Air;
    if(units)TrackLavaCeiling(p);
    if(units&&units<Full)lavaAmounts_[key]=units;else lavaAmounts_.erase(key);
    TrackColumnTop(p);
    if(!old||!units){PutExtra(p);TouchSurvey(chunkAt(p.x,p.z));}
    if(LavaLightLevel(old)!=LavaLightLevel(units))DirtyLighting(p);
    Dirty(p,dirty);Wake(p);
    if(units)lavaActive_.insert(key);
}
int VoxelWorld::AddLava(Cell p,int units){
    if(!Inside(p.x,p.y,p.z)||p.y<=FloorY()||p.y>TopY()||units<=0||IsSolid(Get(p.x,p.y,p.z))||Water(p.x,p.y,p.z))return 0;
    int old=Lava(p),added=std::min(units,Full-old);
    SetLava(p,old+added);return added;
}
void VoxelWorld::FlowLava(){
    const auto region=resident_[(tick_/4)%(Grid*Grid)];
    if(Modern()&&lavaSeeded_.insert(region).second){
        for(auto p:NativeLavaFaces(region)){
            int n=Lava(p);if(!n)continue;
            for(int i=0;i<5;++i){
                auto d=steps[i];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
                if(q.y>FloorY()&&!IsSolid(Get(q.x,q.y,q.z))&&Lava(q)<(i?n-1:Full)){
                    lavaActive_.insert(Key(p.x,p.y,p.z));break;
                }
            }
        }
    }
    std::vector<KeyType> work;
    for(size_t i=0,count=std::min<size_t>(128,lavaActive_.size());i<count;++i){
        auto it=lavaActive_.upper_bound(lastLava_);
        if(it==lavaActive_.end())it=lavaActive_.begin();
        lastLava_=*it;work.push_back(*it);lavaActive_.erase(it);
    }
    for(auto key:work){
        Cell p=Decode(key);int left=Lava(p);
        for(int i=0;i<5&&left;++i){
            Cell d=i?steps[1+((i-1+tick_/4)%4)]:steps[0];
            Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            if(!Inside(q.x,q.y,q.z)||q.y<=FloorY()||q.y>TopY()||IsSolid(Get(q.x,q.y,q.z)))continue;
            if(Water(q.x,q.y,q.z)){SetLava(p,0);Set(p,Block::Stone);break;}
            int prior=Lava(q);
            int move=i?std::clamp((left-prior)/2,0,2):std::min({left,Full-prior,8});
            if(move){left-=move;SetLava(q,prior+move);SetLava(p,left);}
        }
    }
}
void VoxelWorld::SetWater(Cell p,int n) {
    auto k=Key(p.x,p.y,p.z);auto& wet=wet_[chunkAt(p.x,p.z)];
    const bool surfaceChanged=(n!=0)!=(Water(p.x,p.y,p.z)>0);
    // Water can change generated plants and exposed stone fragments. Rebuild
    // opaque terrain only when one of the affected block types actually changes.
    const Block previous=surfaceChanged?Get(p.x,p.y,p.z):Block::Air;
    const bool checkBelow=surfaceChanged&&p.y==At(p.x,p.z).height+2;
    const Block below=checkBelow?Get(p.x,p.y-1,p.z):Block::Air;
    if(n&&torches_.contains(k)&&Set(p,Block::Air))Drop(p,TorchItem);
    if(n||(Modern()&&NativeChunk(p.x,p.z).At(p.x,p.y,p.z)==Block::Water)){liquid_[k]=n;wet.insert(k);if(n&&p.y>At(p.x,p.z).height)TrackColumnTop(p);}else{liquid_.erase(k);wet.erase(k);}
    if(surfaceChanged){
        TouchSurvey(chunkAt(p.x,p.z));
        if(previous!=Get(p.x,p.y,p.z)||(checkBelow&&below!=Get(p.x,p.y-1,p.z)))Dirty(p,dirty);
        auto changed=edits_.find(k);
        if(changed!=edits_.end()&&IsPlant(changed->second)&&!PlantSubstrate(changed->second,Get(p.x,p.y-1,p.z),n>0)){
            Block plant=changed->second;if(Set(p,Block::Air))Drop(p,plant);
        }
    }
    Dirty(p,waterDirty);
}
int VoxelWorld::AddWater(Cell p,int units){
    if(!Inside(p.x,p.y,p.z)||p.y<FloorY()||p.y>TopY()||IsSolid(Get(p.x,p.y,p.z))||Lava(p))return 0;
    int old=Water(p.x,p.y,p.z),n=std::clamp(units,0,Full-old);
    if(n){SetWater(p,old+n);Wake(p);}return n;
}
bool VoxelWorld::UseWoodBucket(Cell hit,Cell adjacent){
    auto& stack=player.belt[player.selected];
    if(!IsWoodBucket(stack.type)||stack.amount<=0||Lava(hit))return false;
    int held=int(stack.type)-int(WoodBucket);
    int water=Water(hit.x,hit.y,hit.z);
    bool scoop=water>0&&held<Full;
    Cell p=scoop||(water>0&&water<Full)?hit:adjacent;
    if(!Inside(p.x,p.y,p.z)||p.y<FloorY()||p.y>TopY()||Lava(p)||IsSolid(Get(p.x,p.y,p.z)))return false;
    int before=Water(p.x,p.y,p.z);
    int moved=scoop?std::min(Full-held,before):-std::min(held,Full-before);
    if(!moved)return false;
    Block result=WaterBucket(held+moved);
    int destination=stack.amount==1?player.selected:player.StorageFor(result);
    if(destination<0)return false;
    if(scoop){SetWater(p,before-moved);Wake(p);}
    else if(AddWater(p,-moved)!=-moved)return false;
    int wear=stack.wear;
    if(--stack.amount==0)stack={};
    auto& out=player.Slot(destination);
    out={result,1,wear};
    if(recipe.mode!=Mode::Creative)out.Wear();
    return true;
}
bool VoxelWorld::GatherFragments(Cell p){
    if(Get(p.x,p.y,p.z)!=StoneFragments||!Set(p,Block::Air))return false;
    Drop(p,StoneFragments);
    return true;
}
void VoxelWorld::DropMined(Cell p,Block b,Block tool){
    if(IsCanopy(b)&&Hash(p.x,p.z,uint32_t(recipe.seed)^uint32_t(p.y))%3==0)Drop(p,StickItem);
    if(StationPart(b)){Drop(p,StationItem(b));return;}
    if(TallGrass(b)){Drop(p,GrassFiber);drops.back().amount=2;return;}
    if(b==Block::Stone||b==Block::Deep){
        uint32_t roll=Hash(p.x,p.z,uint32_t(recipe.seed)^uint32_t(p.y)*0x27d4eb2du);
        if(roll%100<70){Drop(p,StoneFragments);drops.back().amount=1+int((roll>>8)%3);return;}
    }
    int i=MineralIndex(b);
    if(i<0){Drop(p,b);return;}
    uint32_t roll=Hash(p.x,p.z,uint32_t(recipe.seed)^uint32_t(p.y)*0x27d4eb2du);
    unsigned recovery=tool==IronPickaxe?99:tool==StonePickaxe?94:tool==WoodPickaxe?81:57;
    if(i==CoalIndex&&toolSpeed(tool,ToolKind::Pickaxe)>1.f)recovery=100;
    Drop(p,roll%100<recovery?RawMineral(i):MineralChip(i));
}
void VoxelWorld::ActivateWater(int slot){
    const auto pos=resident_[slot];
    waterReady_[slot]=true;
    const auto& native=NativeChunk(pos.first*Chunk,pos.second*Chunk);
    for(auto p:native.openWater)active_.insert(Key(p.x,p.y,p.z));
    for(auto p:native.springs)active_.insert(Key(p.x,p.y,p.z));
    // Reconcile both sides when the second half of a seam becomes resident.
    constexpr std::array<Cell,4> dirs{{{-1,0,0},{1,0,0},{0,0,-1},{0,0,1}}};
    auto seam=[&](const auto& faces,Cell d){
        for(auto p:faces){
            Cell q{p.x+d.x,p.y,p.z+d.z};
            int level=Water(p.x,p.y,p.z);
            if(!level)continue;
            const bool openSide=!IsSolid(Get(q.x,q.y,q.z))&&level>Water(q.x,q.y,q.z);
            const bool openDrop=!IsSolid(Get(q.x,q.y,q.z))&&q.y>FloorY()&&!IsSolid(Get(q.x,q.y-1,q.z))&&Water(q.x,q.y-1,q.z)<Full;
            if(openSide||openDrop)active_.insert(Key(p.x,p.y,p.z));
        }
    };
    for(int face=0;face<4;++face){
        auto d=dirs[face];ChunkPos other{pos.first+d.x,pos.second+d.z};
        int n=slotOf(other);
        if(resident_[n]!=other||!waterReady_[n])continue;
        seam(native.edgeWater[face],d);
        seam(NativeChunk(other.first*Chunk,other.second*Chunk).edgeWater[face^1],dirs[face^1]);
    }
    if(auto wet=wet_.find(pos);wet!=wet_.end())for(auto key:wet->second)Wake(Decode(key));
    for(auto key:Extras(pos))if(edits_.contains(key))Wake(Decode(key));
}
void VoxelWorld::Flow() {
    ++tick_;
    if(Modern()){
        const auto center=chunkAt(int(std::floor(player.x)),int(std::floor(player.z)));
        std::array<std::pair<int,int>,Grid*Grid> pending;
        int count=0;
        for(int slot=0;slot<Grid*Grid;++slot)if(!waterReady_[slot]){
            const auto [x,z]=resident_[slot];
            const int64_t dx=x-center.first,dz=z-center.second;
            pending[count++]={int(std::min<int64_t>(INT_MAX,dx*dx+dz*dz)),slot};
        }
        const int limit=std::min(count,16);
        std::partial_sort(pending.begin(),pending.begin()+limit,pending.begin()+count);
        for(int i=0;i<limit;++i)ActivateWater(pending[i].second);
    }
    std::vector<KeyType> work;
    work.reserve(768);
    currents_.clear();
    const int px=int(std::floor(player.x)),pz=int(std::floor(player.z));
    for(auto it=active_.begin();it!=active_.end()&&work.size()<384;){
        Cell c=Decode(*it);
        if(std::abs(c.x-px)<=32&&std::abs(c.z-pz)<=32){
            work.push_back(*it);
            it=active_.erase(it);
        }else ++it;
    }
    for(size_t i=0,count=std::min<size_t>(384,active_.size());i<count;++i){
        auto it=active_.upper_bound(lastWater_);
        if(it==active_.end())it=active_.begin();
        lastWater_=*it;work.push_back(*it);active_.erase(it);
    }
    if(tick_%4==0)FlowLava();
    DecayGrass();
    for(auto key:work){Cell p=Decode(key);int left=Water(p.x,p.y,p.z);
        const bool canHold=Inside(p.x,p.y,p.z)&&p.y>=FloorY()&&p.y<=TopY()&&!IsSolid(Get(p.x,p.y,p.z))&&!Lava(p);
        bool source=false;
        if(Modern()){
            if(recipe.terrain==TerrainPreset::FloatingIslands&&p.y==FloorY()){if(left)SetWater(p,0);continue;}
            const auto& springs=NativeChunk(p.x,p.z).springs;
            source=canHold&&std::find(springs.begin(),springs.end(),p)!=springs.end();
        }
        if(source&&left<Full){SetWater(p,Full);left=Full;Wake(p);}
        if(!left||!canHold)continue;
        const bool pressurized=p.y<TopY()&&Water(p.x,p.y+1,p.z)>0;
        for(int i=0;i<5&&left;++i){Cell d=i?steps[1+((i-1+tick_)%4)]:steps[0];Cell q{p.x+d.x,p.y+d.y,p.z+d.z};
            if(!Inside(q.x,q.y,q.z)||q.y<FloorY()||q.y>TopY()||IsSolid(Get(q.x,q.y,q.z)))continue;
            if(Lava(q)){SetLava(q,0);Set(q,Block::Stone);continue;}
            int prior=Water(q.x,q.y,q.z);
            int moved=0;
            if(i==0)moved=std::min(left,Full-prior);
            else if(left>prior){
                const int diff=left-prior;
                const bool lipDrop=prior==0&&q.y>FloorY()&&!IsSolid(Get(q.x,q.y-1,q.z))&&Water(q.x,q.y-1,q.z)<Full;
                if(diff>=2)moved=diff/2;
                else if(lipDrop||(pressurized&&prior<Full))moved=1;
            }
            if(moved){for(auto id:{key,Key(q.x,q.y,q.z)}){auto& v=currents_[id];float rate=float(moved)/Full*4.f;
                v[0]+=rate*d.x;v[1]+=rate*d.y;v[2]+=rate*d.z;}
                if(!source){left-=moved;SetWater(p,left);}
                SetWater(q,prior+moved);Wake(q);Wake(p);
                for(int k=1;k<=4;++k){
                    Cell n{q.x+steps[k].x,q.y,q.z+steps[k].z};
                    if(!IsSolid(Get(n.x,n.y,n.z))&&Water(n.x,n.y,n.z)<Full)active_.insert(Key(n.x,n.y,n.z));
                }
            }
        }
    }
}
void VoxelWorld::Drop(Cell c,Block b){
    if(b==Block::Air||b==Block::Water||b==TerrainLava||b==Block::Shrine)return;
    if(const auto* mount=AttachmentFor(b))b=mount->item;
    if(b==FloweringCrown||b==FruitingCrown){Drop(c,b==FloweringCrown?CactusFlower:CactusFruit);b=CactusCrown;}
    if(IsCactusArm(b))b=CactusArm;
    float side=float(Hash(c.x,c.z,uint32_t(recipe.seed))%25)*.035f-.42f;
    int amount=PairedSlab(b)?2:1;
    if(ExtraSlabState(b))b=InventoryItem(b);
    drops.push_back({b,c.x+.5f,c.y+.43f,c.z+.5f,side,1.65f,-side*.7f,0,amount});
}
static bool solidAt(Block b,float u,float v,float w,int form){
    return v>=BlockBottom(b,u,w,form)&&v<BlockSurface(b,u,w,form);
}
bool VoxelWorld::DropObstructed(float x,float y,float z) const {
    int ix=int(std::floor(x)),iy=int(std::floor(y)),iz=int(std::floor(z));
    Block b=Get(ix,iy,iz);
    return solidAt(b,x-ix,y-iy,z-iz,b==StoneFragments?FragmentForm(recipe.seed,{ix,iy,iz}):-1);
}
bool VoxelWorld::TossSlot(int slot,int amount){
    if(slot<0 || slot>=player.SlotCount() || amount<=0 || !player.CanRemove(slot))return false;
    return TossStack(player.Slot(slot),amount);
}
bool VoxelWorld::TossStack(Stack& stack,int amount){
    if(amount<=0)return false;
    amount=std::min(amount,stack.amount);
    if(!amount)return false;
    float forward=std::cos(player.pitch);
    float dx=std::sin(player.yaw)*forward,dy=std::sin(player.pitch),dz=-std::cos(player.yaw)*forward;
    float eye=std::max(player.y+player.Eye()-.16f,float(Bottom)+.05f);
    float x=player.x,y=eye,z=player.z;
    for(int i=1;i<=6;++i){
        float step=.08f*i;
        float nx=player.x+step*dx,ny=eye+step*dy,nz=player.z+step*dz;
        if(DropObstructed(nx,ny,nz)||DropObstructed(nx,ny+.23f,nz))break;
        x=nx;y=ny;z=nz;
    }
    const int copies=MaxStackFor(stack.type)==1?amount:1;
    LooseBlock drop{stack.type,x,y,z,dx*4.3f,dy*4.3f+1.1f,dz*4.3f,0,amount/copies,1.6f,stack.wear};
    drops.insert(drops.end(),copies,drop);
    stack.amount-=amount;
    if(!stack.amount)stack={};
    return true;
}
bool VoxelWorld::ClearDropPath(std::array<float,3> from,std::array<float,3> to,std::optional<Cell> ignoredStation) const {
    const float top=float(TopY()+1);
    if(from[1]>=top&&to[1]>=top)return true;
    if(from[1]>top||to[1]>top){
        auto& high=from[1]>top?from:to;
        const auto& low=from[1]>top?to:from;
        const float t=(top-low[1])/(high[1]-low[1]);
        high={std::lerp(low[0],high[0],t),top,std::lerp(low[2],high[2],t)};
    }
    std::array<int,3> cell,end,dir;
    std::array<float,3> next,stride;
    for(int i=0;i<3;++i){
        float start=from[i]*2,finish=to[i]*2;
        cell[i]=int(std::floor(start));
        end[i]=int(std::floor(finish));
        float delta=finish-start;
        dir[i]=delta>0?1:-1;
        stride[i]=delta==0?std::numeric_limits<float>::infinity():1.f/std::abs(delta);
        next[i]=cell[i]==end[i]?std::numeric_limits<float>::infinity():
            (float(cell[i]+(dir[i]>0))-start)/delta;
    }
    while(true){
        Cell c{cell[0]>>1,cell[1]>>1,cell[2]>>1};
        Block b=Get(c.x,c.y,c.z);
        bool ownStation=ignoredStation&&StationPart(b)&&BenchAnchor(c,b)==*ignoredStation;
        if(!ownStation&&solidAt(b,(cell[0]&1)*.5f+.25f,(cell[1]&1)*.5f+.25f,(cell[2]&1)*.5f+.25f,b==StoneFragments?FragmentForm(recipe.seed,{cell[0]>>1,cell[1]>>1,cell[2]>>1}):-1))return false;
        if(cell==end)return true;
        float t=std::min({next[0],next[1],next[2]});
        for(int i=0;i<3;++i)if(next[i]==t){
            cell[i]+=dir[i];
            next[i]=cell[i]==end[i]?std::numeric_limits<float>::infinity():next[i]+stride[i];
        }
    }
}
void VoxelWorld::MergeDrops(){
    std::map<std::array<int,3>,std::vector<LooseBlock*>> nearby;
    for(auto& d:drops){
        const int limit=MaxStackFor(InventoryItem(d.kind));
        if(d.age<d.pickupAt || d.amount>=limit ||
           std::abs(player.x-d.x)+std::abs(player.z-d.z)>116.f)continue;
        Cell cell{int(std::floor(d.x)),int(std::floor(d.y)),int(std::floor(d.z))};
        for(int y=-1;y<=1 && d.amount;++y)for(int z=-1;z<=1 && d.amount;++z)for(int x=-1;x<=1 && d.amount;++x){
            auto bucket=nearby.find({cell.x+x,cell.y+y,cell.z+z});
            if(bucket==nearby.end())continue;
            std::erase_if(bucket->second,[&](LooseBlock* stack){
                if(!d.amount || stack->kind!=d.kind)return false;
                float dx=stack->x-d.x,dy=stack->y-d.y,dz=stack->z-d.z;
                if(dx*dx+dy*dy+dz*dz>4.f ||
                   !ClearDropPath({d.x,d.y+.15f,d.z},{stack->x,stack->y+.15f,stack->z}))return false;
                int moved=std::min(d.amount,limit-stack->amount);
                d.amount-=moved;stack->amount+=moved;stack->age=std::max(stack->age,d.age);
                return stack->amount==limit;
            });
        }
        if(d.amount)nearby[{cell.x,cell.y,cell.z}].push_back(&d);
    }
    std::erase_if(drops,[](const LooseBlock& d){return d.amount==0;});
}
int VoxelWorld::StepDrops(float dt,std::vector<Stack>* collected){
    if(dt<=0 || drops.empty())return 0;
    std::erase_if(drops,[dt](LooseBlock& d){d.age+=dt;return d.age>=DropLifetime;});
    if(drops.size()>1 && (dropMergeClock_-=dt)<=0){
        MergeDrops();
        dropMergeClock_=.20f;
    }
    int picked=0;
    std::erase_if(drops,[&](LooseBlock& d){
        if(std::abs(player.x-d.x)+std::abs(player.z-d.z)>116.f)return false;
        for(float left=dt;left>.00001f;){
            float step=std::min(left,1.f/60);left-=step;
            float dx=player.x-d.x,dz=player.z-d.z,center=d.y+.15f;
            float height=player.Height(),dy=player.y+height*.55f-center;
            float gap=center-std::clamp(center,player.y,player.y+height);
            if(d.age>=d.pickupAt && dx*dx+dz*dz+gap*gap<=4.f && player.StorageFor(InventoryItem(d.kind))>=0 &&
               ClearDropPath({d.x,center,d.z},{player.x,player.y+height*.55f,player.z})){
                float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
                if(distance<=.22f){
                    int take=player.Store(InventoryItem(d.kind),d.amount,d.wear);
                    if(take&&collected)collected->push_back({InventoryItem(d.kind),take,d.wear});
                    d.amount-=take;picked+=take;
                    if(!d.amount)return true;
                    d.vx=d.vy=d.vz=0;
                }else{
                    float gain=std::min(13.f,7.5f/distance);
                    float blend=1.f-std::exp(-10.f*step);
                    d.vx=std::lerp(d.vx,dx*gain,blend);
                    d.vy=std::lerp(d.vy,dy*gain,blend);
                    d.vz=std::lerp(d.vz,dz*gain,blend);
                }
            }else d.vy=std::max(-22.f,d.vy-14.f*atmosphere::gravityFraction(d.y)*step);
            float x=d.x+d.vx*step,z=d.z+d.vz*step,y=d.y+d.vy*step;
            if(!DropObstructed(x,d.y+.12f,d.z))d.x=x;else d.vx=0;
            if(!DropObstructed(d.x,d.y+.12f,z))d.z=z;else d.vz=0;
            if(d.vy<=0&&DropObstructed(d.x,y,d.z)){int k=int(std::floor(y));int ix=int(std::floor(d.x)),iz=int(std::floor(d.z));d.y=k+BlockSurface(Get(ix,k,iz),d.x-ix,d.z-iz,FragmentForm(recipe.seed,{ix,k,iz}));d.vy=d.vx=d.vz=0;}
            else if(d.vy>0&&DropObstructed(d.x,y+.23f,d.z))d.vy=0;
            else d.y=std::max(float(Bottom)+1.f,y);
        }
        return false;
    });
    return picked;
}
int64_t VoxelWorld::Volume() const {int64_t sum=0;if(Modern())for(auto [cx,cz]:explored_)sum+=int64_t(NativeChunk(cx*16,cz*16).waterCount)*Full;
    for(auto [k,n]:liquid_){auto p=Decode(k);sum+=n;
        if(Modern()&&Explored(p.x,p.z)&&NativeChunk(p.x,p.z).At(p.x,p.y,p.z)==Block::Water)sum-=Full;
    }return sum;}
bool VoxelWorld::Save(const std::filesystem::path& file) const {
    if(!Ready())return false;
    std::error_code ec;std::filesystem::create_directories(file.parent_path(),ec);if(ec)return false;
    auto tmp=file;tmp+=".tmp";std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
    out<<"ASHEN_WORLD_"<<(Modern()?5+recipe.landscape:4)<<'\n'<<std::quoted(recipe.name)<<' '<<int(recipe.mode)<<' '<<recipe.seed<<' '<<recipe.relief<<' '<<recipe.plants;
    if(Modern())out<<' '<<int(recipe.terrain);
    if(Modern()&&recipe.landscape)out<<' '<<recipe.landscape;
    out<<'\n';
    out<<std::setprecision(std::numeric_limits<float>::max_digits10)<<player.x<<' '<<player.y<<' '<<player.z<<' '<<player.yaw<<' '<<player.pitch<<' '<<player.Count()<<' '<<player.health<<' '<<player.beacon<<'\n';
    out<<edits_.size()<<' '<<liquid_.size()<<' '<<tick_<<' '<<player.selected;
    for(int i=0;i<TotalSlots;++i){const auto& slot=player.Slot(i);out<<' '<<int(slot.type)<<' '<<slot.amount;}
    out<<' '<<std::setprecision(17)<<dayTime<<' '<<int(player.stance)<<' '<<player.flying<<' '<<player.air;
    out<<'\n';
    for(auto [k,b]:edits_)out<<k<<' '<<int(b)<<'\n';for(auto [k,n]:liquid_)out<<k<<' '<<n<<'\n';
    if(explored_.size()>Grid*Grid){out<<"regions "<<explored_.size()<<'\n';for(auto [cx,cz]:explored_)out<<cx<<' '<<cz<<'\n';}
    if(!player.health)out<<"deathCause "<<int(player.deathCause)<<'\n';
    out<<"thermal "<<player.bodyTemperature<<' '<<player.thermalDamage<<'\n';
    if(!lavaAmounts_.empty()){
        out<<"lavaAmounts "<<lavaAmounts_.size()<<'\n';
        for(auto [key,amount]:lavaAmounts_)out<<key<<' '<<amount<<'\n';
    }
    if(!coveredGrass_.empty()){
        out<<"grassDecay "<<coveredGrass_.size()<<'\n';
        for(auto [key,start]:coveredGrass_)out<<key<<' '<<std::min(80u,tick_-start)<<'\n';
    }
    out<<"vitals "<<player.mana<<' '<<player.hunger<<' '<<player.stamina<<' '<<player.experience<<'\n';
    out<<"weatherTime "<<weatherTime<<'\n';
    if(atmosphere::spaceFraction(player.y)>0){
        const auto& v=player.driftVelocity;
        out<<"orbitalDrift "<<v[0]<<' '<<v[1]<<' '<<v[2]<<'\n';
    }
    if(calendarYear)out<<"calendarYear "<<calendarYear<<'\n';
    out<<"calendarDay "<<calendarDay<<'\n';
    if(clockDuration>0)out<<"clockAdvance "<<clockDistance<<' '<<clockDuration<<' '<<clockElapsed<<'\n';
    SaveFish(out);
    if(!stumpCells_.empty()){
        out<<"stumpCells "<<stumpCells_.size()<<'\n';
        for(auto key:stumpCells_)out<<key<<'\n';
    }
    if(!fallingTrees.empty()){
        out<<"fallingTrees3 "<<fallingTrees.size()<<'\n';
        for(const auto& tree:fallingTrees){
            out<<tree.pivot.x<<' '<<tree.pivot.y<<' '<<tree.pivot.z<<' '<<tree.dx<<' '<<tree.dz<<' '<<tree.angle<<' '<<tree.spin<<' '
               <<tree.lift<<' '<<tree.verticalSpeed<<' '<<tree.release<<' '<<tree.lever<<' '<<tree.landed<<' '<<tree.hit<<' '
               <<tree.heavy<<' '<<tree.first<<' '<<tree.cells.size()<<' '<<tree.slide<<' '<<tree.slideSpeed<<' '<<tree.dropsOnly<<'\n';
            for(auto [p,b]:tree.cells)out<<p.x<<' '<<p.y<<' '<<p.z<<' '<<int(b)<<'\n';
        }
    }
    if(!pastWeather_.empty()){
        out<<"weatherBlend "<<weatherBlendAge_<<' '<<pastWeather_.size()<<'\n';
        for(auto e:pastWeather_)out<<e.offset<<' '<<e.weight<<'\n';
    }
    if(stripRadius_>0||!debris.empty()||!scourColumns_.empty()){
        out<<"vortexTrack "<<stormSerial_<<' '<<stripX_<<' '<<stripZ_<<' '<<stripRadius_<<' '<<scourColumns_.size()<<' '<<debris.size()<<'\n';
        for(auto c:scourColumns_)out<<c.x<<' '<<c.y<<' '<<c.z<<'\n';
        for(auto b:debris)out<<int(b.type)<<' '<<b.x<<' '<<b.y<<' '<<b.z<<' '<<b.vx<<' '<<b.vy<<' '<<b.vz<<' '<<b.age<<' '<<b.release<<' '<<b.shatter<<'\n';
    }
    if(workshopRolls_)out<<"workshopRolls "<<workshopRolls_<<'\n';
    SaveGoblins(out);
    SaveDragons(out);
    if(!tumbleweedSites_.empty()||fruitClock_>0){
        out<<"desertLife "<<tumbleweedSites_.size()<<' '<<tumbleweeds_.size()<<' '<<fruitClock_<<'\n';
        for(auto home:tumbleweedSites_)out<<home<<'\n';
        for(const auto& t:tumbleweeds_)out<<t.home<<' '<<t.x<<' '<<t.y<<' '<<t.z<<' '<<t.roll<<' '<<t.fall<<'\n';
    }
    if(!charted.empty()){out<<"charted "<<charted.size()<<'\n';for(auto [x,z]:charted)out<<x<<' '<<z<<'\n';}
    if(!chartTiles.empty()){
        out<<"chartPixels1 "<<chartTiles.size()<<'\n';
        for(const auto& [pos,tile]:chartTiles){
            constexpr char hex[]="0123456789abcdef";
            std::array<char,Chunk*Chunk*6> encoded;
            for(size_t i=0;i<tile.rgb.size();++i){encoded[i*2]=hex[tile.rgb[i]>>4];encoded[i*2+1]=hex[tile.rgb[i]&15];}
            out<<pos.first<<' '<<pos.second<<' '<<tile.day<<' '<<(tile.revision==SurveyStamp(0,pos))<<' ';
            out.write(encoded.data(),encoded.size());out.put('\n');
        }
    }
    if(player.fieldPackAwarded)out<<"shrinePack\n";
    for(const auto& [key,grid]:benches_){
        if(grid->pattern<0&&!grid->steel&&(!grid->kiln||grid->temperature<20.1f)&&std::none_of(grid->slots.begin(),grid->slots.end(),[](Stack s){return s.amount!=0;}))continue;
        if(grid->anvil)out<<"anvil1 "<<grid->pattern<<' '<<grid->hits<<' '<<grid->perfect<<' ';
        else if(grid->kiln)out<<"kiln1 "<<grid->temperature<<' ';else out<<"workbench2 ";
        out<<key<<' '<<grid->duration<<' '<<grid->remaining<<' '<<grid->consumed.size();
        for(auto s:grid->slots)out<<' '<<int(s.type)<<' '<<s.amount<<' '<<s.wear;
        for(auto s:grid->consumed)out<<' '<<int(s.type)<<' '<<s.amount;
        out<<'\n';
    }
    if(std::any_of(player.fittings.begin(),player.fittings.begin()+(OffhandSlot-TotalSlots),[](Stack s){return s.amount>0;})){
        out<<"equipment "<<player.craftRemaining;
        for(int i=TotalSlots;i<OffhandSlot;++i)out<<' '<<int(player.Slot(i).type)<<' '<<player.Slot(i).amount;
        out<<'\n';
    }
    if(player.Offhand().amount)out<<"offhand "<<int(player.Offhand().type)<<' '<<player.Offhand().amount<<'\n';
    int wornSlots=0;
    for(int i=0;i<AllSlots;++i)if(player.Slot(i).wear)++wornSlots;
    if(wornSlots){
        out<<"itemWear "<<wornSlots<<'\n';
        for(int i=0;i<AllSlots;++i)if(player.Slot(i).wear)out<<i<<' '<<player.Slot(i).wear<<'\n';
    }
    if(!drops.empty()){
        bool worn=std::any_of(drops.begin(),drops.end(),[](const LooseBlock& d){return d.wear>0;});
        bool extended=worn||std::any_of(drops.begin(),drops.end(),[](const LooseBlock& d){return d.amount!=1 || d.pickupAt!=.7f;});
        out<<(worn?"wornDrops ":extended?"stackDrops ":"drops ")<<drops.size()<<'\n';
        for(const auto& d:drops){
            out<<int(d.kind)<<' '<<d.x<<' '<<d.y<<' '<<d.z<<' '<<d.vx<<' '<<d.vy<<' '<<d.vz<<' '<<d.age;
            if(extended)out<<' '<<d.amount<<' '<<d.pickupAt;
            if(worn)out<<' '<<d.wear;
            out<<'\n';
        }
    }
    out.close();if(!out)return false;std::filesystem::rename(tmp,file,ec);return !ec;
}
bool VoxelWorld::Restore(const std::filesystem::path& file) {
    auto savedItem=[](int id){return KnownItem(id)||RetiredDragonEgg(id);};
    std::ifstream in(file,std::ios::binary);Recipe read;Traveler t;int version=0;int64_t inventory=0;
    if(!header(in,read,&version)||!(in>>t.x>>t.y>>t.z>>t.yaw>>t.pitch>>inventory>>t.health>>t.beacon))return false;
    if(!(std::abs(t.x)<8388607&&std::abs(t.z)<8388607&&t.y>=(version>=5?-64:Bottom)&&atmosphere::validAltitude(t.y)&&std::isfinite(t.yaw)&&std::abs(t.pitch)<=1.56f&&inventory>=0&&t.health>=0&&t.health<=100))return false;
    int edits,wet;unsigned tick;if(!(in>>edits>>wet>>tick)||edits<0||wet<0||edits>Side*Side*(Ceiling-Bottom+1)||wet>Side*Side*(Ceiling-Bottom+1))return false;
    double clock=100.;
    if(version==1){if(inventory>std::numeric_limits<int>::max())return false;if(inventory)t.belt[0]={Block::Stone,int(inventory)};}
    else{
        if(!(in>>t.selected)||t.selected<0||t.selected>=int(t.belt.size()))return false;
        int64_t total=0;
        for(int i=0;i<(version>=3?TotalSlots:BeltSlots);++i){
            auto& slot=t.Slot(i);
            int type,count;
            if(!(in>>type>>count)||!savedItem(type)||type==int(Block::Shrine)||count<0||(type==0)!=(count==0))return false;
            if(!RetiredDragonEgg(type))slot={Block(type),count};
            total+=count;
        }
        if(total!=inventory)return false;
    }
    if(version>=3){
        int stance;if(!(in>>clock>>stance>>t.flying>>t.air)||!(clock>=0&&clock<DaySeconds)||stance<0||stance>2||!(t.air>=0&&t.air<=15))return false;
        t.stance=Stance(stance);if(t.flying&&read.mode!=Mode::Creative)return false;
    }
    VoxelWorld next(read);next.GenerateRows(Side);next.dayTime=clock;next.weatherTime=clock;
    if(version<3&&read.mode==Mode::Creative)t.flying=true;
    next.player=t;next.liquid_.clear();for(auto& cells:next.wet_)cells.second.clear();next.active_.clear();
    for(int i=0;i<edits+wet;++i){KeyType k;int n;if(!(in>>k>>n)||k<0)return false;
        auto cell=Decode(k);if(!Inside(cell.x,cell.y,cell.z)||cell.y<next.FloorY()||cell.y>next.TopY()||Key(cell.x,cell.y,cell.z)!=k)return false;
        auto p=Decode(k);if(i<edits){if(n<0||(n==int(Block::Shrine)||n==int(Block::Water)||!KnownBlock(n))||p.y==next.FloorY())return false;next.edits_[k]=Block(n);if(IsTorch(Block(n)))next.torches_.insert(k);if(Block(n)==TerrainLava)next.TrackLavaCeiling(p);next.TrackColumnTop(p);next.PutExtra(p);}
        else{
            if(n<(next.Modern()?0:1)||n>Full||p.y<next.FloorY()||p.y>next.TopY()||p.y==Bottom)return false;
            if(n&&IsSolid(next.Get(p.x,p.y,p.z))){
                if(next.edits_.contains(k))return false;
                next.edits_[k]=Block::Air;
                next.PutExtra(p);next.Dirty(p,next.dirty);
            }
            next.SetWater(p,n);next.Wake(p);
        }
    }
    std::string tag;
    bool hadChat=false;
    while(in>>tag){
        size_t count;
        if(tag=="shrinePack"){next.player.fieldPackAwarded=true;continue;}
        if(tag=="workbench"||tag=="workbench2"||tag=="kiln1"||tag=="anvil1"){
            KeyType k;auto grid=std::make_shared<WorkbenchGrid>();int consumed;
            if(tag=="anvil1"&&(!(in>>grid->pattern>>grid->hits>>grid->perfect)||grid->pattern< -1||grid->pattern>2||
                grid->hits<0||grid->hits>9||grid->perfect<0||grid->perfect>grid->hits))return false;
            if(tag=="kiln1"&&(!(in>>grid->temperature)||!(grid->temperature>=20&&grid->temperature<=811)))return false;
            if(!(in>>k))return false;
            if(tag!="workbench"&&(!(in>>grid->duration)||!std::isfinite(grid->duration)||grid->duration<0))return false;
            if(!(in>>grid->remaining>>consumed)||k<0||consumed<0||consumed>36||
               !std::isfinite(grid->remaining)||grid->remaining<0||next.benches_.contains(k))return false;
            Cell a=Decode(k);Block b=next.Get(a.x,a.y,a.z);
            if(!StationPart(b)||StationIndex(b)!=0||(tag=="kiln1")!=KilnPart(b)||(tag=="anvil1")!=AnvilPart(b))return false;
            for(auto& s:grid->slots){
                int id;if(!(in>>id>>s.amount>>s.wear)||!savedItem(id)||s.amount<0||(id==0)!=(s.amount==0)||
                    s.amount>MaxStackFor(Block(id))||s.wear<0||(s.wear&&s.wear>=Durability(Block(id))))return false;
                if(RetiredDragonEgg(id))s={};else s.type=Block(id);
            }
            if(KilnPart(b)){
                grid->steel=SteelPart(b);int inputs=grid->InputCount();
                for(int i=0;i<36;++i){
                    const auto& slot=grid->slots[i];
                    if(slot.amount&&(i<inputs?!KilnRecipeFor(slot.type):i>=inputs+2||!kilnFuel(slot.type)))return false;
                }
            }
            if(grid->remaining>0&&!grid->slots.back().amount)return false;
            for(int i=0;i<consumed;++i){int id,n;if(!(in>>id>>n)||id<=0||!savedItem(id)||n<1||n>StackLimit)return false;
                if(!RetiredDragonEgg(id))grid->consumed.push_back({Block(id),n});}
            if(AnvilPart(b)){
                if((grid->slots[0].amount&&(grid->slots[0].type!=ForgePlan||grid->slots[0].amount!=1))||
                   (grid->pattern>=0&&(grid->hits>=grid->Blows()||!consumed||grid->slots.back().amount)))return false;
                for(int i=10;i<36;++i)if(grid->slots[i].amount)return false;
            }
            grid->anvil=AnvilPart(b);grid->anchor=a;grid->kiln=KilnPart(b);grid->steel=SteelPart(b);grid->facing=StationFacing(b);grid->duration=std::max(grid->duration,grid->remaining);
            next.benches_.emplace(k,std::move(grid));continue;
        }
        if(tag=="orbitalDrift"){
            for(auto& v:next.player.driftVelocity)if(!(in>>v)||!std::isfinite(v)||std::abs(v)>1000.f)return false;
            continue;
        }
        if(tag=="chat"){
            if(!(in>>count)||count>ChatLimit||hadChat)return false;
            hadChat=true;
            for(size_t i=0;i<count;++i){
                ChatEntry e;
                if(!(in>>std::quoted(e.author)>>std::quoted(e.input)>>std::quoted(e.reply)>>std::quoted(e.detail))||
                   e.author.size()>128||e.input.empty()||e.input.size()>1024||e.reply.size()>256||e.detail.size()>1024)return false;
            }
            continue;
        }
        if(tag=="deathCause"){int cause;if(!(in>>cause)||cause<0||cause>int(Traveler::Cause::TreeImpact))return false;next.player.deathCause=Traveler::Cause(cause);continue;}
        if(tag=="thermal"){
            if(!(in>>next.player.bodyTemperature>>next.player.thermalDamage)||
               !(next.player.bodyTemperature>=24&&next.player.bodyTemperature<=48)||
               !(next.player.thermalDamage>=0&&next.player.thermalDamage<1))return false;
            continue;
        }
        if(tag=="lavaAmounts"||tag=="grassDecay"){
            if(!(in>>count)||count>16000000)return false;
            for(size_t i=0;i<count;++i){
                KeyType k;int n;if(!(in>>k>>n))return false;
                auto p=Decode(k);if(!Inside(p.x,p.y,p.z)||Key(p.x,p.y,p.z)!=k)return false;
                if(tag=="lavaAmounts"){
                    if(n<=0||n>=Full||next.Get(p.x,p.y,p.z)!=TerrainLava)return false;
                    next.lavaAmounts_[k]=n;
                }else{
                    if(n<0||n>80)return false;
                    next.coveredGrass_[k]=tick-unsigned(n);
                }
            }
            continue;
        }
        if(tag=="calendarYear"){if(!(in>>next.calendarYear))return false;continue;}
        if(tag=="fishLife"||tag=="fishLife2"||tag=="fishLife3"){
            if(!next.ReadFish(in,tag=="fishLife"?1:tag.back()-'0'))return false;
            continue;
        }
        if(tag=="clockAdvance"){
            if(!(in>>next.clockDistance>>next.clockDuration>>next.clockElapsed)||
               !(next.clockDistance>=next.clockDuration&&next.clockDistance<=DaySeconds&&next.clockDuration>0&&
                 next.clockDuration<=4&&next.clockElapsed>=0&&next.clockElapsed<next.clockDuration))return false;
            continue;
        }
        if(tag=="calendarDay"){if(!(in>>next.calendarDay)||next.calendarDay>=4*DaysPerSeason)return false;continue;}
        if(tag=="weatherTime"){if(!(in>>next.weatherTime)||!std::isfinite(next.weatherTime)||next.weatherTime<0||next.weatherTime>1.e10)return false;continue;}
        if(tag=="vitals"){
            auto& p=next.player;
            if(!(in>>p.mana>>p.hunger>>p.stamina>>p.experience)||!(p.mana>=0&&p.mana<=Traveler::MeterMax)||
               !(p.hunger>=0&&p.hunger<=Traveler::MeterMax)||!(p.stamina>=0&&p.stamina<=Traveler::MeterMax)||p.experience<0)return false;
            continue;
        }
        if(tag=="weatherBlend"){
            if(!(in>>next.weatherBlendAge_>>count)||!(next.weatherBlendAge_>=0&&next.weatherBlendAge_<WeatherBlendSeconds)||!count||count>6||!next.pastWeather_.empty())return false;
            float sum=0;
            for(size_t i=0;i<count;++i){
                WeatherEpoch e;if(!(in>>e.offset>>e.weight)||!std::isfinite(e.offset)||std::abs(e.offset)>1.e10||!(e.weight>0&&e.weight<=1.001f))return false;
                next.pastWeather_.push_back(e);sum+=e.weight;
            }
            if(std::abs(sum-1.f)>.001f)return false;
            continue;
        }
        if(tag=="stumpCells"){
            if(!(in>>count)||count>10000000)return false;
            for(size_t i=0;i<count;++i){
                KeyType key;
                if(!(in>>key)||key<0)return false;
                const auto p=Decode(key);
                if(!Inside(p.x,p.y,p.z)||Key(p.x,p.y,p.z)!=key||!next.stumpCells_.insert(key).second)return false;
            }
            continue;
        }
        if(tag=="fallingTrees"||tag=="fallingTrees2"||tag=="fallingTrees3"){
            const bool moving=tag!="fallingTrees";
            size_t trees;
            if(!(in>>trees)||trees>100000||!next.fallingTrees.empty())return false;
            for(size_t i=0;i<trees;++i){
                FallingTree t;size_t pieces;
                if(!(in>>t.pivot.x>>t.pivot.y>>t.pivot.z>>t.dx>>t.dz>>t.angle>>t.spin>>t.lift>>t.verticalSpeed>>t.release>>t.lever
                     >>t.landed>>t.hit>>t.heavy>>t.first>>pieces)||!Inside(t.pivot.x,t.pivot.y,t.pivot.z)||
                   !std::isfinite(t.spin+t.lift+t.verticalSpeed+t.release)||!(std::abs(std::hypot(t.dx,t.dz)-1)<.001f)||
                   !(t.angle>=0&&t.angle<=(moving?3.13f:2.21f))||!(t.lever>=1&&t.lever<=65)||pieces>4096||t.first>=pieces)return false;
                if(moving&&(!(in>>t.slide>>t.slideSpeed)||!std::isfinite(t.slide+t.slideSpeed)))return false;
                if(tag=="fallingTrees3"&&!(in>>t.dropsOnly))return false;
                for(size_t j=0;j<pieces;++j){
                    Cell p;int id;
                    if(!(in>>p.x>>p.y>>p.z>>id)||!Inside(p.x,p.y,p.z)||!KnownBlock(id)||
                       !(IsTrunk(Block(id))||TreePart(Block(id))||IsCanopy(Block(id))))return false;
                    t.cells.push_back({p,Block(id)});
                }
                if(!moving){
                    std::reverse(t.cells.begin()+t.first,t.cells.end());
                    auto group=[](TreeCell n){return IsTrunk(n.type)||IsRoot(n.type)?0:IsCanopy(n.type)?2:1;};
                    std::stable_sort(t.cells.begin()+t.first,t.cells.end(),[&](auto a,auto b){return group(a)<group(b);});
                    if(t.landed&&!t.first&&t.angle<.85f){t.landed=false;t.release=0;}
                }
                next.fallingTrees.push_back(std::move(t));
            }
            continue;
        }
        if(tag=="vortexTrack"){
            size_t pieces;
            if(!(in>>next.stormSerial_>>next.stripX_>>next.stripZ_>>next.stripRadius_>>count>>pieces)||
               !std::isfinite(next.stripX_+next.stripZ_)||!(next.stripRadius_>=0&&next.stripRadius_<=9)||count>8192||pieces>192||
               !next.scourColumns_.empty()||!next.debris.empty())return false;
            for(size_t i=0;i<count;++i){
                Cell c;if(!(in>>c.x>>c.y>>c.z)||!Inside(c.x,c.y,c.z)||c.y<next.FloorY()||c.y>next.TopY())return false;
                next.scourColumns_.push_back(c);
            }
            for(size_t i=0;i<pieces;++i){
                int type;WindborneBlock b;
                if(!(in>>type>>b.x>>b.y>>b.z>>b.vx>>b.vy>>b.vz>>b.age>>b.release>>b.shatter)||
                   type<=0||!KnownBlock(type)||IsDesertIngredient(Block(type))||type==int(TerrainLava)||
                   !std::isfinite(b.x+b.y+b.z+b.vx+b.vy+b.vz)||std::max(std::abs(b.x),std::abs(b.z))>=8388608||
                   !(b.age>=0&&b.age<=26)||!(b.release>=0&&b.release<=8))return false;
                b.type=Block(type);next.debris.push_back(b);
            }
            continue;
        }
        if(tag=="offhand"){
            int id,amount;
            if(!(in>>id>>amount)||id<=0||!savedItem(id)||id==int(Block::Shrine)||amount<1||amount>MaxStackFor(Block(id)))return false;
            if(!RetiredDragonEgg(id))next.player.Slot(OffhandSlot)={Block(id),amount};
            continue;
        }
        if(tag=="equipment"){
            auto& owner=next.player;
            if(!(in>>owner.craftRemaining)||!std::isfinite(owner.craftRemaining)||owner.craftRemaining<0)return false;
            for(int i=TotalSlots;i<OffhandSlot;++i){
                int id,amount;
                if(!(in>>id>>amount)||!savedItem(id)||id==int(Block::Shrine)||(id==0)!=(amount==0)||amount<0)return false;
                if(i<CraftStart&&amount&&(amount!=1||Block(id)!=GearItem(WornKinds[i-TotalSlots])))return false;
                if(!RetiredDragonEgg(id))owner.Slot(i)={Block(id),amount};
            }
            if(owner.craftRemaining>0&&!owner.Slot(CraftOutput).amount)return false;
            continue;
        }
        if(tag=="campfires"){
            if(!(in>>count)||count>100000)return false;
            for(size_t i=0;i<count;++i){
                KeyType k;if(!(in>>k)||k<0)return false;auto c=Decode(k);
                if(!Inside(c.x,c.y,c.z)||Key(c.x,c.y,c.z)!=k||!next.litCampfires.insert(k).second)return false;
            }
            continue;
        }
        if(tag=="workshopRolls"){if(!(in>>next.workshopRolls_))return false;continue;}
        if(tag=="combatRolls"){if(!(in>>next.combatRolls_))return false;continue;}
        if(tag=="dragonsV1"||tag=="dragonsV2"||tag=="dragonsV3"||tag=="dragonsV4"||tag=="dragonsV5"||tag=="dragonsV6"||tag=="dragonsV7"||tag=="dragonsV8"){if(!next.ReadDragons(in,tag.back()-'0'))return false;continue;}
        if(tag=="goblinPacks"){if(!next.ReadGoblins(in))return false;continue;}
        if(tag=="desertLife"){
            size_t live;
            if(!(in>>count>>live>>next.fruitClock_)||count>4000000||live>count||!(next.fruitClock_>=0&&next.fruitClock_<45))return false;
            for(size_t i=0;i<count;++i){KeyType k;if(!(in>>k)||k<0||!next.tumbleweedSites_.insert(k).second)return false;}
            std::set<KeyType> seen;
            for(size_t i=0;i<live;++i){
                Tumbleweed t{};
                if(!(in>>t.home>>t.x>>t.y>>t.z>>t.roll>>t.fall)||!next.tumbleweedSites_.contains(t.home)||!seen.insert(t.home).second||
                   !std::isfinite(t.x+t.y+t.z+t.roll+t.fall)||std::abs(t.x)>=8388607||std::abs(t.z)>=8388607||t.y<Bottom||t.y>Ceiling+2)return false;
                next.tumbleweeds_.push_back(t);
            }
            continue;
        }
        if(tag=="charted"){
            if(!(in>>count)||count>4000000)return false;
            for(size_t i=0;i<count;++i){int x,z;if(!(in>>x>>z)||std::abs(int64_t(x))>524288||std::abs(int64_t(z))>524288)return false;next.charted.insert(next.charted.end(),{x,z});next.ExpandChart({x,z});next.unpainted.insert({x,z});}
            ++next.mapRevision;continue;
        }
        if(tag=="chartPixels1"){
            if(!(in>>count)||count>next.charted.size())return false;
            for(size_t i=0;i<count;++i){
                ChunkPos pos;ChartTile tile;bool valid;
                if(!(in>>pos.first>>pos.second>>tile.day>>valid)||!next.charted.contains(pos)||tile.day>=4*DaysPerSeason||in.get()!=' ')return false;
                std::array<char,Chunk*Chunk*6> encoded;
                if(!in.read(encoded.data(),encoded.size()))return false;
                auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
                for(size_t n=0;n<tile.rgb.size();++n){
                    const int hi=digit(encoded[n*2]),lo=digit(encoded[n*2+1]);
                    if(hi<0||lo<0)return false;
                    tile.rgb[n]=static_cast<unsigned char>((hi<<4)|lo);
                }
                tile.revision=valid?next.SurveyStamp(0,pos):UINT64_MAX;
                if(!next.chartTiles.emplace(pos,std::move(tile)).second)return false;
                next.unpainted.erase(pos);
            }
            continue;
        }
        if(tag=="itemWear"){
            if(!(in>>count)||count>AllSlots)return false;
            for(size_t i=0;i<count;++i){
                int slot,n;if(!(in>>slot>>n)||slot<0||slot>=AllSlots)return false;
                auto& s=next.player.Slot(slot);
                if(s.wear||s.amount!=1||n<=0||n>=Durability(s.type))return false;
                s.wear=n;
            }
            continue;
        }
        if(tag=="drops" || tag=="stackDrops" || tag=="wornDrops"){
            if(!(in>>count)||count>1000000)return false;
            for(size_t i=0;i<count;++i){
                int type;LooseBlock d{};
                if(!(in>>type>>d.x>>d.y>>d.z>>d.vx>>d.vy>>d.vz>>d.age)||type<=0||!savedItem(type)||type==int(Block::Shrine)||
                   !std::isfinite(d.x+d.y+d.z+d.vx+d.vy+d.vz+d.age)||std::abs(d.x)>8388608||std::abs(d.z)>8388608||d.y<Bottom||!atmosphere::validAltitude(d.y))return false;
                if(tag!="drops" && (!(in>>d.amount>>d.pickupAt)||d.amount<1||!std::isfinite(d.pickupAt)||d.pickupAt<0))return false;
                d.kind=Block(type);
                if(tag=="wornDrops"&&(!(in>>d.wear)||d.wear<0||(d.wear&&(d.amount!=1||d.wear>=Durability(d.kind)))))return false;
                if(d.age>=DropLifetime||RetiredDragonEgg(type))continue;
                int copies=MaxStackFor(InventoryItem(d.kind))==1?d.amount:1;
                if(next.drops.size()+size_t(copies)>1000000)return false;
                if(copies>1)d.amount=1;
                next.drops.insert(next.drops.end(),copies,d);
            }continue;
        }
        next.restoringRegions_=true;if(tag!="regions"||!(in>>count)||count>4000000)return false;
        for(size_t i=0;i<count;++i){int cx,cz;if(!(in>>cx>>cz)||std::abs(int64_t(cx))>=524288||std::abs(int64_t(cz))>=524288)return false;
            if(next.explored_.insert({cx,cz}).second)for(int zz=0;zz<Chunk;++zz)for(int xx=0;xx<Chunk;++xx)next.Populate(cx*Chunk+xx,cz*Chunk+zz,false);}
    }
    for(int i=0;i<AllSlots;++i){
        auto& slot=next.player.Slot(i);
        slot.type=InventoryItem(slot.type);
        if(slot.amount<=1||MaxStackFor(slot.type)!=1)continue;
        const int extra=slot.amount-1;
        slot.amount=1;
        const int spill=extra-next.player.Store(slot.type,extra);
        if(next.drops.size()+size_t(spill)>1000000)return false;
        LooseBlock single{slot.type,t.x,t.y+.25f,t.z,0,.5f,0,0};
        next.drops.insert(next.drops.end(),spill,single);
    }
    next.restoringRegions_=false;next.tick_=tick;
    std::vector<std::pair<Cell,const Attachment*>> unsupported;
    for(auto [key,block]:next.edits_){
        Cell p=Decode(key);
        next.CheckGrass(p);next.CheckGrass({p.x,p.y-1,p.z});
        if(block==TerrainLava)next.lavaActive_.insert(key);
        for(auto d:steps){Cell q{p.x+d.x,p.y+d.y,p.z+d.z};if(next.Lava(q))next.lavaActive_.insert(Key(q.x,q.y,q.z));}
        if(const auto* mount=AttachmentFor(block);mount&&!next.Supported(Decode(key),*mount))
            unsupported.emplace_back(Decode(key),mount);
    }
    for(auto [cell,mount]:unsupported)
        if(next.Get(cell.x,cell.y,cell.z)==mount->placed)next.Detach(cell,*mount);
    if(std::abs(t.x-80.f)>65||std::abs(t.z-80.f)>65)next.StreamAround(t.x,t.z);
    const int feetY=int(std::floor(t.y));
    int feetX=int(std::floor(t.x)),feetZ=int(std::floor(t.z));
    Block floor=next.Get(feetX,feetY,feetZ);
    if(IsSlab(floor)&&solidAt(floor,t.x-feetX,t.y-feetY,t.z-feetZ,-1))
        next.player.y=feetY+BlockSurface(floor,t.x-feetX,t.z-feetZ)+.0001f;
    next.tick_=tick;*this=std::move(next);return true;
}
std::vector<Entry> VoxelWorld::List(const std::filesystem::path& dir){
    std::vector<Entry> result;std::error_code ec;
    for(std::filesystem::directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec)){
        if(it->path().extension()!=".realm")continue;Recipe r;std::ifstream in(it->path(),std::ios::binary);
        if(header(in,r))result.push_back({it->path(),r});
    }
    std::sort(result.begin(),result.end(),[](const Entry& a,const Entry& b){return a.path>b.path;});return result;
}
}
