#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <unordered_map>
#include <utility>

namespace wilds {
constexpr int TreeReach=10;
constexpr int Side=160, Bottom=-300, Ceiling=319, Chunk=16, Grid=Side/Chunk, Full=16;
enum class Mode { Survival, Creative, Adventure };
enum class Block : uint16_t { Air, Grass, Soil, Stone, Deep, Sand, Snow, Bedrock, Wood, Leaves, Pine, Shrine, Flagstone, Carved, Ore, Water, Gravel, Mud, MeadowGrass, Flower, Fern, Reed, Pondweed, BranchE, BranchN, BranchW, BranchS, RootE, RootN, RootW, RootS };
constexpr int FirstTreeLink=int(Block::RootS)+1,TreeLinkCount=59;
constexpr Block LastTreePart=Block(FirstTreeLink+TreeLinkCount*4-1);
constexpr Block TorchTop=Block(int(LastTreePart)+1),TorchNorth=Block(int(TorchTop)+1),TorchSouth=Block(int(TorchTop)+2),
                 TorchEast=Block(int(TorchTop)+3),TorchWest=Block(int(TorchTop)+4);
struct PlantDefinition { const char* model; const char* name; int tile; float authoredHeight; };
inline constexpr PlantDefinition PlantModels[]{
    {"meadow_grass","Meadow grass",9,0.62f},
    {"wildflower","Wildflower",10,0.0f},
    {"fern","Fern",11,0.0f},
    {"marsh_reed","Marsh reed",23,0.0f},
    {"pondweed","Pondweed",24,0.0f},
    {"cave_grass","Cave grass",26,0.5f},
    {"dry_grass","Dry grass",27,1.5f},
    {"gnarled_grass","Gnarled grass",28,0.5f},
    {"jungle_grass","Jungle grass",29,0.75f},
    {"lush_grass","Lush grass",30,0.25f},
    {"poisoned_grass","Poisoned grass",31,0.5f},
    {"rocky_grass","Rocky grass",32,0.5f},
    {"wild_sharp_grass","Wild sharp grass",33,2.0f},
    {"snowy_grass","Snowy grass",34,0.75f},
    {"wet_grass","Wet grass",35,1.5f},
    {"winter_grass","Winter grass",36,1.25f},
};
constexpr int PlantCount=sizeof(PlantModels)/sizeof(PlantModels[0]);
constexpr int OriginalPlants=int(Block::Pondweed)-int(Block::MeadowGrass)+1;
constexpr Block FirstGrassVariant=Block(int(TorchWest)+1);
constexpr Block LastGrassVariant=Block(int(FirstGrassVariant)+PlantCount-OriginalPlants-1);
constexpr Block TerrainLava=Block(int(LastGrassVariant)+1);
constexpr Block CactusStem=Block(int(TerrainLava)+1),CactusCrown=Block(int(CactusStem)+1);
constexpr Block CactusArm=Block(int(CactusCrown)+1),LastCactusArm=Block(int(CactusArm)+3);
constexpr Block FloweringCrown=Block(int(LastCactusArm)+1),FruitingCrown=Block(int(FloweringCrown)+1);
constexpr Block SandSlab=Block(int(FruitingCrown)+1),CactusFlower=Block(int(SandSlab)+1),
                CactusFruit=Block(int(CactusFlower)+1),StickItem=Block(int(CactusFruit)+1);
constexpr Block FragileIce=Block(942),PackedIce=Block(943),BlueIce=Block(944),CrystalIce=Block(945);
constexpr Block FirstIceSlab=Block(946),LastIceSlab=Block(949);
constexpr bool IsIce(Block b){return b>=FragileIce&&b<=CrystalIce;}
constexpr bool IsIceSlab(Block b){return b>=FirstIceSlab&&b<=LastIceSlab;}
constexpr Block Sandstone=Block(1162),RedSandstone=Block(1163),Shale=Block(1164),Basalt=Block(1165),
                Marble=Block(1166),Quartzite=Block(1167),RiverClay=Block(1168);
struct GroundMaterial {const char* name;const char* slab;const char* side;const char* cap;};
inline constexpr GroundMaterial GroundMaterials[]={
    {"Sandstone","Sandstone slab","Rock_Sandstone_Side","Rock_Sandstone_Top"},
    {"Red sandstone","Red sandstone slab","Rock_Sandstone_Red","Rock_Sandstone_Red_Top"},
    {"Shale","Shale slab","Rock_Shale",nullptr},{"Basalt","Basalt slab","Rock_Basalt",nullptr},
    {"Marble","Marble slab","Rock_Marble",nullptr},{"Quartzite","Quartzite slab","Rock_Quartzite",nullptr},
    {"River clay","River clay slab","Soil_Clay",nullptr}
};
constexpr bool IsGroundMaterial(Block b){return b>=Sandstone&&b<=RiverClay;}
constexpr Block FirstGroundSlab=Block(1169),LastGroundSlab=Block(int(FirstGroundSlab)+std::size(GroundMaterials)-1);
constexpr bool IsGroundSlab(Block b){return b>=FirstGroundSlab&&b<=LastGroundSlab;}
struct SlabMaterial {Block base;const char* name;};
inline constexpr SlabMaterial SlabMaterials[]={
    {Block::Grass,"Grass slab"},{Block::Soil,"Loam slab"},{Block::Stone,"Stone slab"},
    {Block::Deep,"Slate slab"},{Block::Snow,"Snow slab"},{Block::Gravel,"Gravel slab"},
    {Block::Mud,"Mud slab"},{Block::Bedrock,"Bedrock slab"},{Block::Ore,"Ember ore slab"},
    {Block::Flagstone,"Flagstone slab"},{Block::Carved,"Carved stone slab"}
};
constexpr Block FirstTerrainSlab=Block(int(StickItem)+1),LastTerrainSlab=Block(int(FirstTerrainSlab)+std::size(SlabMaterials)-1);
constexpr bool IsSlab(Block b){return IsGroundSlab(b)||IsIceSlab(b)||b==SandSlab||(b>=FirstTerrainSlab&&b<=LastTerrainSlab);}
constexpr Block SlabBase(Block b){
    if(IsGroundSlab(b))return Block(int(Sandstone)+int(b)-int(FirstGroundSlab));
    if(IsIceSlab(b))return Block(int(FragileIce)+int(b)-int(FirstIceSlab));
    if(b==SandSlab)return Block::Sand;
    return IsSlab(b)?SlabMaterials[int(b)-int(FirstTerrainSlab)].base:b;
}
constexpr Block SlabFor(Block b){
    if(IsGroundMaterial(b))return Block(int(FirstGroundSlab)+int(b)-int(Sandstone));
    if(IsIce(b))return Block(int(FirstIceSlab)+int(b)-int(FragileIce));
    if(b==Block::Sand)return SandSlab;
    for(int i=0;i<int(std::size(SlabMaterials));++i)if(SlabMaterials[i].base==b)return Block(int(FirstTerrainSlab)+i);
    return Block::Air;
}
constexpr bool IsCactusArm(Block b){return b>=CactusArm&&b<=LastCactusArm;}
constexpr bool IsCactus(Block b){return b>=CactusStem&&b<=FruitingCrown;}
constexpr bool IsDesertIngredient(Block b){return b>=CactusFlower&&b<=StickItem;}
constexpr int CactusShape(Block b){return b==CactusStem?0:IsCactusArm(b)?2:1;}
enum class Gear { Hood, Tunic, Trousers, Boots, Circlet, Earring, Pendant, Cuff, Ring, Belt, Anklet, FieldPack, Count };
constexpr Block GearItem(Gear gear){return Block(512+int(gear));}
constexpr Block LastGear=Block(int(GearItem(Gear::Count))-1);
constexpr Block WoodPlanks=Block(int(LastTerrainSlab)+1);
constexpr Block FirstTimberJoint=Block(int(WoodPlanks)+1),LastTimberJoint=Block(int(FirstTimberJoint)+125);
constexpr bool IsTimberJoint(Block b){return b>=FirstTimberJoint&&b<=LastTimberJoint;}
constexpr Block TimberJoint(bool root,int mask){return Block(int(FirstTimberJoint)+int(root)*63+mask-1);}
constexpr int TimberMask(Block b){return (int(b)-int(FirstTimberJoint))%63+1;}
struct StairMaterial {Block base;const char* name;};
inline constexpr StairMaterial StairMaterials[]={
    {Block::Stone,"Stone stairs"},{Block::Deep,"Slate stairs"},{Block::Flagstone,"Flagstone stairs"},
    {Block::Carved,"Carved stone stairs"},{WoodPlanks,"Wooden stairs"},{Block::Grass,"Grass stairs"},
    {Block::Mud,"Mud stairs"},{Block::Ore,"Ember ore stairs"},{Block::Bedrock,"Bedrock stairs"},
    {FragileIce,"Floe ice stairs"},{PackedIce,"Packed ice stairs"},{BlueIce,"Blue ice stairs"},{CrystalIce,"Crystal ice stairs"},
    {Sandstone,"Sandstone stairs"},{RedSandstone,"Red sandstone stairs"},{Shale,"Shale stairs"},
    {Basalt,"Basalt stairs"},{Marble,"Marble stairs"},{Quartzite,"Quartzite stairs"}
};
enum class StairShape {Straight,InnerLeft,InnerRight,OuterLeft,OuterRight};
constexpr Block FirstStair=Block(528);
constexpr int StairStates=40;
constexpr int OriginalStairMaterials=9;
constexpr Block LastStair=Block(int(FirstStair)+StairStates*OriginalStairMaterials-1);
enum class TreeSpecies { Fir, Elder, Cherry };
constexpr int SpeciesStates=18;
constexpr Block FirstForestBlock=Block(int(LastStair)+1),LastForestBlock=Block(int(LastStair)+3*SpeciesStates);
static_assert(int(LastForestBlock)+1==int(FragileIce));
constexpr Block FirstIceStair=Block(int(LastIceSlab)+1),LastIceStair=Block(int(FirstIceStair)+4*StairStates-1);
struct Mineral {
    const char *slug,*deposit,*raw,*chip;
    int minDepth,frequency;
    float hardness;
};
inline constexpr Mineral Minerals[]={
    {"copper","Copper ore","Native copper","Copper-bearing stone",3,22,2.1f},
    {"iron","Iron ore","Raw iron","Ironstone chip",12,18,2.8f},
    {"tin","Cassiterite ore","Cassiterite","Tin-bearing stone",6,16,2.35f},
    {"silver","Silver ore","Native silver","Silver-bearing stone",24,11,3.2f},
    {"cobalt","Cobalt ore","Cobaltite","Cobalt-bearing stone",42,9,4.1f},
    {"sunstone","Sunstone deposit","Sunstone crystal","Sunstone matrix chip",18,8,3.65f},
    {"moonquartz","Moonquartz deposit","Moonquartz crystal","Moonquartz matrix chip",34,7,4.2f},
    {"starveil","Starveil deposit","Starveil prism","Starveil matrix chip",52,4,5.3f},
    {"ember","Ember ore","Ember crystal","Emberstone chip",12,12,2.75f},
    {"malachite","Malachite seam","Malachite nodule","Malachite matrix chip",8,16,2.5f},
    {"pyrite","Pyrite vein","Pyrite cube","Pyrite matrix chip",10,15,2.6f},
    {"garnet","Garnet pocket","Garnet crystal","Garnet matrix chip",24,10,3.7f},
    {"verdantite","Verdantite geode","Verdantite fan","Verdantite matrix chip",32,8,4.4f},
    {"azurglass","Azurglass seam","Azurglass blade","Azurglass matrix chip",45,6,4.8f},
    {"duskrose","Duskrose geode","Duskrose rosette","Duskrose matrix chip",56,4,5.6f},
    {"coal","Coal ore","Coal","Coal-bearing shale",3,23,1.65f}
};
constexpr int MineralCount=int(std::size(Minerals));
constexpr int EmberIndex=8,FirstExtendedMineral=9;
constexpr int CoalIndex=15;
constexpr Block WoodBucket=Block(1136);
constexpr Block WaterBucket(int units){return Block(int(WoodBucket)+units);}
constexpr bool IsWoodBucket(Block b){return b>=WoodBucket&&b<=WaterBucket(Full);}
constexpr Block WoodPickaxe=Block(int(WoodBucket)+Full+1),StonePickaxe=Block(int(WoodPickaxe)+1);
constexpr Block MineralBlock(int i){return i==EmberIndex?Block::Ore:i<EmberIndex?Block(1110+i):Block(1155+i-FirstExtendedMineral);}
constexpr int ExtendedForestStates=40;
constexpr Block FirstForestLimb=Block(1310),LastForestLimb=Block(int(FirstForestLimb)+3*ExtendedForestStates-1);
constexpr int FirstGroundStairMaterial=OriginalStairMaterials+4;
constexpr Block FirstGroundStair=Block(int(LastForestLimb)+1);
constexpr Block LastBlock=Block(int(FirstGroundStair)+(std::size(StairMaterials)-FirstGroundStairMaterial)*StairStates-1);
constexpr Block RawMineral(int i){return i<FirstExtendedMineral?Block(1118+i):Block(1200+i-FirstExtendedMineral);}
constexpr Block MineralChip(int i){return i<FirstExtendedMineral?Block(1127+i):Block(1240+i-FirstExtendedMineral);}
constexpr Block IronPickaxe=Block(1280),WoodAxe=Block(1281),StoneAxe=Block(1282),IronAxe=Block(1283);
constexpr Block WoodShovel=Block(1284),StoneShovel=Block(1285),IronShovel=Block(1286),LastItem=LastBlock;
enum class ToolKind { Pickaxe,Axe,Shovel };
struct ToolDefinition { Block id;ToolKind kind;int tier;const char* name;const char* model; };
inline constexpr ToolDefinition Tools[]={
    {WoodPickaxe,ToolKind::Pickaxe,0,"Wooden pickaxe","wood_pickaxe"},
    {StonePickaxe,ToolKind::Pickaxe,1,"Stone pickaxe","stone_pickaxe"},
    {IronPickaxe,ToolKind::Pickaxe,2,"Iron pickaxe","iron_pickaxe"},
    {WoodAxe,ToolKind::Axe,0,"Wooden axe","wood_axe"},{StoneAxe,ToolKind::Axe,1,"Stone axe","stone_axe"},
    {IronAxe,ToolKind::Axe,2,"Iron axe","iron_axe"},
    {WoodShovel,ToolKind::Shovel,0,"Wooden shovel","wood_shovel"},{StoneShovel,ToolKind::Shovel,1,"Stone shovel","stone_shovel"},
    {IronShovel,ToolKind::Shovel,2,"Iron shovel","iron_shovel"}
};
constexpr const ToolDefinition* ToolFor(Block b){
    for(const auto& tool:Tools)if(tool.id==b)return &tool;
    return nullptr;
}
constexpr int MineralIndex(Block b){return b==Block::Ore?EmberIndex:b>=Block(1110)&&b<=Block(1117)?int(b)-1110:b>=Block(1155)&&b<=MineralBlock(MineralCount-1)?int(b)-1155+FirstExtendedMineral:-1;}
constexpr int RawIndex(Block b){return b>=RawMineral(0)&&b<=RawMineral(8)?int(b)-1118:b>=RawMineral(9)&&b<=RawMineral(MineralCount-1)?int(b)-1200+9:-1;}
constexpr int ChipIndex(Block b){return b>=MineralChip(0)&&b<=MineralChip(8)?int(b)-1127:b>=MineralChip(9)&&b<=MineralChip(MineralCount-1)?int(b)-1240+9:-1;}
constexpr bool GlassMineral(int i){return i==6||i==7||i==13;}
constexpr uint16_t MineralRadiance(Block b){
    switch(MineralIndex(b)){
        case 5:return 0x5ac;
        case 6:return 0xcc6;
        case 7:return 0xc6a;
        case 8:return 0x48c;
        case 12:return 0x7c7;
        case 13:return 0xca5;
        case 14:return 0xa7c;
        default:return 0;
    }
}
constexpr bool IsStair(Block b){return (b>=FirstGroundStair&&b<=LastBlock)||(b>=FirstStair&&b<=LastStair)||(b>=FirstIceStair&&b<=LastIceStair);}
constexpr uint16_t DroppedMineralRadiance(Block b){
    if(int i=RawIndex(b);i>=0)return MineralRadiance(MineralBlock(i));
    if(int i=ChipIndex(b);i>=0)return MineralRadiance(MineralBlock(i));
    return MineralRadiance(b);
}
constexpr bool ForestBlock(Block b){return (b>=FirstForestBlock&&b<=LastForestBlock)||(b>=FirstForestLimb&&b<=LastForestLimb);}
constexpr int ForestPart(Block b){return b>=FirstForestLimb?SpeciesStates+(int(b)-int(FirstForestLimb))%ExtendedForestStates:(int(b)-int(FirstForestBlock))%SpeciesStates;}
constexpr TreeSpecies SpeciesOf(Block b){return b>=FirstForestLimb?TreeSpecies((int(b)-int(FirstForestLimb))/ExtendedForestStates):TreeSpecies((int(b)-int(FirstForestBlock))/SpeciesStates);}
constexpr Block ForestPiece(TreeSpecies species,int part){return part>=SpeciesStates?Block(int(FirstForestLimb)+int(species)*ExtendedForestStates+part-SpeciesStates):Block(int(FirstForestBlock)+int(species)*SpeciesStates+part);}
constexpr bool IsTrunk(Block b){return b==Block::Wood||(ForestBlock(b)&&ForestPart(b)==0);}
constexpr bool IsCanopy(Block b){return b==Block::Leaves||b==Block::Pine||(ForestBlock(b)&&ForestPart(b)==1);}
constexpr bool ForestBranch(Block b){return ForestBlock(b)&&ForestPart(b)>=2;}
constexpr bool KnownBlock(int n){return (n>=0&&n<=int(LastTimberJoint))||(n>=int(FirstStair)&&n<=1117)||(n>=1155&&n<=int(LastGroundSlab))||(n>=int(FirstForestLimb)&&n<=int(LastBlock));}
constexpr Block StairItem(int material){if(material>=FirstGroundStairMaterial)return Block(int(FirstGroundStair)+(material-FirstGroundStairMaterial)*StairStates);
    return material<OriginalStairMaterials?Block(int(FirstStair)+material*StairStates):Block(int(FirstIceStair)+(material-OriginalStairMaterials)*StairStates);}
constexpr int StairOffset(Block b){if(b>=FirstGroundStair)return int(b)-int(FirstGroundStair)+FirstGroundStairMaterial*StairStates;
    return b>=FirstIceStair?int(b)-int(FirstIceStair)+OriginalStairMaterials*StairStates:int(b)-int(FirstStair);}
constexpr int StairMaterialIndex(Block b){return StairOffset(b)/StairStates;}
constexpr int StairDirection(Block b){return StairOffset(b)%4;}
constexpr bool StairInverted(Block b){return (StairOffset(b)/4)%2!=0;}
constexpr StairShape StairCorner(Block b){return StairShape(StairOffset(b)%StairStates/8);}
constexpr Block StairState(Block b,int dir,bool inverted,StairShape shape=StairShape::Straight){
    return Block(int(StairItem(StairMaterialIndex(b)))+int(shape)*8+int(inverted)*4+dir);
}
constexpr Block BuildingMaterial(Block b){return IsStair(b)?StairMaterials[StairMaterialIndex(b)].base:SlabBase(b);}
constexpr bool StairRaised(Block b,float x,float z){
    bool sides[]={x>=.5f,z<.5f,x<.5f,z>=.5f};
    int d=StairDirection(b);auto shape=StairCorner(b);
    bool side=sides[(d+(shape==StairShape::InnerRight||shape==StairShape::OuterRight?3:1))%4];
    if(shape==StairShape::Straight)return sides[d];
    return shape==StairShape::InnerLeft||shape==StairShape::InnerRight?sides[d]||side:sides[d]&&side;
}
constexpr bool IsGear(Block b){return b>=GearItem(Gear::Hood)&&b<=LastGear;}
constexpr bool KnownItem(int id){return KnownBlock(id)||(id>=512&&id<=int(LastGear))||(id>=1118&&id<=int(StonePickaxe))||
    (id>=1200&&id<=int(RawMineral(MineralCount-1)))||(id>=1240&&id<=int(MineralChip(MineralCount-1)))||(id>=int(IronPickaxe)&&id<=int(IronShovel));}
inline constexpr const char* GearNames[]={"Tracker hood","Ranger tunic","Field trousers","Trail boots","Copper circlet","Amber earring","River pendant","Bronze cuff","Ember ring","Utility belt","Trail anklet","Artisan field pack"};
constexpr bool IsGrassVariant(Block b){return b>=FirstGrassVariant&&b<=LastGrassVariant;}
constexpr int PlantIndex(Block b){return IsGrassVariant(b)?OriginalPlants+int(b)-int(FirstGrassVariant):int(b)-int(Block::MeadowGrass);}
constexpr Block PlantBlock(int i){return i<OriginalPlants?Block(int(Block::MeadowGrass)+i):Block(int(FirstGrassVariant)+i-OriginalPlants);}
constexpr bool TallGrass(Block b){return IsGrassVariant(b)&&PlantModels[PlantIndex(b)].authoredHeight>1.f;}
constexpr bool IsRoot(Block b){return (ForestBranch(b)&&ForestPart(b)>=14&&ForestPart(b)<18)||(IsTimberJoint(b)&&b>=TimberJoint(true,1))||(b>=Block::RootE&&b<=Block::RootS)||(int(b)>=FirstTreeLink+27*4&&int(b)<FirstTreeLink+54*4);}
constexpr Block TreeLink(bool root,int stage,int turn,int rise,int direction){
    int shape=((int(root)*3+stage)*3+turn+1)*3+rise+1;
    return Block(FirstTreeLink+shape*4+direction);
}
constexpr Block TwigFork(int turn,int dir){return Block(FirstTreeLink+(turn<0?56:57)*4+dir);}
constexpr Block TwigTip(int dir){return Block(FirstTreeLink+58*4+dir);}
constexpr Block ForkLink(int turn,int direction){return Block(FirstTreeLink+(turn<0?54:55)*4+direction);}
constexpr bool TreePart(Block b){return ForestBranch(b)||IsTimberJoint(b)||(b>=Block::BranchE&&b<=LastTreePart);}
constexpr Block BranchMesh(Block b){
    if(!ForestBranch(b))return b;
    int part=ForestPart(b);
    if(part>=18){
        int style=(part-18)/4,dir=(part-18)%4;
        if(style<=1)return ForkLink(style?1:-1,dir);
        if(style==2||style==3)return TreeLink(false,2,0,style==2?1:-1,dir);
        if(style==4)return TreeLink(false,0,0,1,dir);
        if(style==5)return TwigTip(dir);
        if(style==6||style==7)return TwigFork(style==6?-1:1,dir);
        return TreeLink(false,1,0,style==8?-1:0,dir);
    }
    int index=part-2,stage=index/4;
    return TreeLink(stage==3,stage==3?0:stage,0,stage==1?1:0,index%4);
}
constexpr Block InventoryItem(Block b){
    if(ForestBranch(b))return ForestPiece(SpeciesOf(b),IsRoot(b)?14:2);
    if(TreePart(b))return IsRoot(b)?Block::RootE:Block::BranchE;
    return IsStair(b)?StairItem(StairMaterialIndex(b)):b;
}
constexpr bool IsTorch(Block b){return b>=TorchTop&&b<=TorchWest;}
enum class ItemTag { LightSource };
constexpr bool HasItemTag(Block b,ItemTag tag){return tag==ItemTag::LightSource&&IsTorch(b);}
constexpr Block TorchItem=TorchTop;
inline constexpr float DropLifetime=300.f;
struct LooseBlock { Block kind;float x,y,z,vx,vy,vz,age; int amount=1; float pickupAt=.7f; };
constexpr bool IsPlant(Block b){return (b>=Block::MeadowGrass&&b<=Block::Pondweed)||IsGrassVariant(b);}
constexpr bool IsSolid(Block b){return b!=Block::Air&&!IsPlant(b)&&b!=Block::Water&&b!=TerrainLava&&!IsTorch(b);}
constexpr bool HasIceReflection(Block b){auto m=BuildingMaterial(b);return m==PackedIce||m==BlueIce||m==CrystalIce;}
constexpr bool BlocksLight(Block b){return IsSolid(b)&&BuildingMaterial(b)!=CrystalIce;}
constexpr float SolidHeight(Block b){return IsSolid(b)?(IsSlab(b)?.5f:1.f):0.f;}
constexpr float BlockSurface(Block b,float x,float z){
    if(IsStair(b))return StairInverted(b)||StairRaised(b,x,z)?1.f:.5f;
    return SolidHeight(b);
}
constexpr float BlockBottom(Block b,float x,float z){
    return IsStair(b)&&StairInverted(b)&&!StairRaised(b,x,z)?.5f:0.f;
}
struct Tumbleweed {int64_t home;float x,y,z,roll,fall=0;};
enum class Region { Meadow, Woodland, Highland, Alpine, Shore };
enum class TerrainPreset { Default, Superflat, LargeBiomes, Amplified, Legacy };
struct Recipe { std::string name; Mode mode=Mode::Survival; int64_t seed=1; int relief=1, plants=1; TerrainPreset terrain=TerrainPreset::Default; };
class Overworld263;
struct TerrainChunk263;
enum class Habitat : uint8_t { Plains, Forest, Jungle, Marsh, Taiga, Alpine, Rocky, Desert, Savanna, Beach, Ocean, River, Meadow, Barren };
struct Column { short height=0; Region region=Region::Meadow; uint32_t decoration=0; Habitat habitat=Habitat::Plains; const char* biomeName="Plains"; };
struct Cell { int x,y,z; bool operator==(const Cell&) const=default; };
struct TreeCell {Cell cell;Block type;};
struct FallingTree {
    Cell pivot{};
    float dx=0,dz=1,angle=0,spin=.14f,lift=0,verticalSpeed=0,release=0;
    float slide=0,slideSpeed=0;
    float lever=1;
    bool landed=false,hit=false,heavy=false;
    std::vector<TreeCell> cells;
    size_t first=0;
    std::array<float,3> Center(Cell cell)const;
    float Scale(size_t index)const;
    float Interval()const;
};
inline constexpr Cell Cardinal[]={{1,0,0},{0,0,-1},{-1,0,0},{0,0,1}};
int FacingDirection(float yaw);
struct Attachment { Block placed,item; Cell towardSupport; };
inline constexpr std::array Attachments{
    Attachment{TorchTop,TorchItem,{0,-1,0}}, Attachment{TorchNorth,TorchItem,{0,0,1}},
    Attachment{TorchSouth,TorchItem,{0,0,-1}}, Attachment{TorchEast,TorchItem,{-1,0,0}},
    Attachment{TorchWest,TorchItem,{1,0,0}}
};
constexpr const Attachment* AttachmentFor(Block placed){
    for(const auto& entry:Attachments)if(entry.placed==placed)return &entry;
    return nullptr;
}
constexpr Block MountItem(Block item,Cell towardSupport){
    for(const auto& entry:Attachments)if(entry.item==item&&entry.towardSupport==towardSupport)return entry.placed;
    return Block::Air;
}
const char* BlockName(Block type);
float MiningSeconds(Block b,Block tool=Block::Air,int depth=0);
Block VeinMaterial(int x,int y,int z,int depth,uint32_t seed,Block host);
struct Stack {Block type=Block::Air;int amount=0;};
enum class Stance { Standing, Crouching, Swimming };
constexpr int PackSlots=27, BeltSlots=9, TotalSlots=36, StackLimit=64;
inline constexpr Gear WornKinds[]={Gear::Hood,Gear::Tunic,Gear::Trousers,Gear::Boots,Gear::Circlet,Gear::Earring,Gear::Earring,Gear::Pendant,Gear::Cuff,Gear::Cuff,Gear::Ring,Gear::Ring,Gear::Belt,Gear::Anklet,Gear::FieldPack};
inline constexpr const char* WornNames[]={"Head","Torso","Legs","Feet","Head","Left ear","Right ear","Neck","Left wrist","Right wrist","Left ring","Right ring","Waist","Ankles","Back slot"};
constexpr int WornCount=std::size(WornKinds),CraftStart=TotalSlots+WornCount,CraftOutput=CraftStart+4,AllSlots=CraftOutput+1;
struct CraftRecipe {Block result;int amount;float seconds;std::array<Block,4> ingredients;};
const std::vector<CraftRecipe>& CraftRecipes();
constexpr int RiverCellY=3;
constexpr float FullSurface=8.f/9.f,RiverSurface=RiverCellY+FullSurface;
constexpr double DaySeconds=1200.;
struct Traveler {
    float x=80.5f,y=0,z=104.5f,yaw=0,pitch=0;
    int health=100,selected=0;
    static constexpr int MeterMax=100,ArmorMax=20,XpPerLevel=100;
    float mana=MeterMax,hunger=MeterMax,stamina=MeterMax;
    int experience=0;
    float bodyTemperature=37.f,thermalDamage=0;
    float ThermalStress()const;
    int Level()const{return 1+experience/XpPerLevel;}
    void GainExperience(int amount);
    bool SpendMana(float cost);
    bool EatSelected();
    int Armor()const;
    void Hit(int impact);
    bool beacon=false,fieldPackAwarded=false;
    std::array<Stack,BeltSlots> belt{};
    std::array<Stack,PackSlots> pack{};
    std::array<Stack,AllSlots-TotalSlots> fittings{};
    float craftRemaining=0;
    bool ExpandedBench() const {return fittings[WornCount-1].type==GearItem(Gear::FieldPack);}
    int MatchingRecipe(int preferred=-1) const;
    bool BeginCraft(int preferred=-1);
    bool CanRemove(int slot) const;
    Stance stance=Stance::Standing;
    bool flying=false;
    float air=15.f;
    float Height() const {return stance==Stance::Swimming?.6f:stance==Stance::Crouching?1.5f:1.8f;}
    float Eye() const {return stance==Stance::Swimming?.4f:stance==Stance::Crouching?1.27f:1.62f;}
    Stack& Slot(int i){return i<BeltSlots?belt[i]:i<TotalSlots?pack[i-BeltSlots]:fittings[i-TotalSlots];}
    const Stack& Slot(int i)const{return i<BeltSlots?belt[i]:i<TotalSlots?pack[i-BeltSlots]:fittings[i-TotalSlots];}
    int SlotLimit(int slot,Block type) const;
    bool TakeSlot(int slot,Stack& carried,bool half);
    bool PlaceSlot(int slot,Stack& carried,int amount,bool allowSwap=false);
    bool Transfer(int source,int destination);
    int64_t Count() const;
    int StorageFor(Block type) const;
};
struct SurveyColumn {short surface,ground;Block block;Region biome; Habitat habitat=Habitat::Plains;};
constexpr int SurveyHalo=4,SurveyWidth=Chunk+2*SurveyHalo;
using SurfaceSheet=std::array<SurveyColumn,SurveyWidth*SurveyWidth>;
struct ChatEntry {std::string author,input,reply,detail;};
inline constexpr int ChatLimit=128;
struct WeatherFront;
struct WeatherEpoch {double offset;float weight;};
struct WindborneBlock {Block type;float x,y,z,vx,vy,vz,age,release;bool shatter;};
struct VortexField {float x=0,y=0,z=0,power=0,radius=0;int grade=0;bool water=false;};
struct Entry {std::filesystem::path path; Recipe recipe;};
uint32_t Hash(int x,int z,uint32_t seed);
class VoxelWorld {
public:
    explicit VoxelWorld(Recipe recipe);
    void GenerateRows(int count);
    bool Ready() const { return rows_==Side; }
    int Rows() const {return rows_;}
    static bool Inside(int x,int y,int z);
    bool Modern() const { return recipe.terrain!=TerrainPreset::Legacy; }
    int FloorY() const {return Modern()?-64:Bottom;}
    int TopY() const {return Modern()?319:300;}
    int SeaCell() const {return recipe.terrain==TerrainPreset::Superflat?-65:Modern()?62:RiverCellY;}
    float SeaSurface() const {return SeaCell()+FullSurface;}
    std::vector<Cell> ReflectiveIceCells(int slot) const;
    std::vector<Cell> FluidFaces(int slot,bool lava=false) const;
    using KeyType=int64_t;
    using ChunkPos=std::pair<int,int>;
    static KeyType Key(int x,int y,int z);
    static Cell Decode(KeyType key);
    const char* BiomeNameAt(Cell p) const;
    const Column& At(int x,int z) const;
    Cell ChunkOrigin(int slot) const;
    void StreamAround(float x,float z,int budget=Grid*Grid);
    VoxelWorld ScenerySnapshot(ChunkPos pos,bool surveyOnly=false) const;
    void GenerateScenery();
    SurfaceSheet SurveySurface(ChunkPos chunk) const;
    bool Explored(int x,int z) const;
    Block MapSurface(int x,int z,int& height) const;
    bool HasCactusSeed(int x,int z,const Column& column) const;
    bool HasTreeSeed(int x,int z,const Column& column) const;
    Block PlantAt(int x,int y,int z) const;
    std::array<float,3> Current(int x,int y,int z) const;
    mutable uint64_t mapRevision=1;
    mutable std::set<ChunkPos> charted;
    void Chart(int slot)const{ChartChunk(resident_[slot]);}
    void ChartChunk(ChunkPos pos)const;
    mutable std::array<int,4> chartBounds{};
    void ExpandChart(ChunkPos pos)const;
    uint64_t SurveyStamp(int lod,ChunkPos tile) const;
    static constexpr int SurveyLevels=10;
    bool Charted(int x,int z)const;
    struct CaveSpan {short bottom,top;};
    using CaveColumn=std::vector<CaveSpan>;
    const CaveColumn& CavesAt(int x,int z) const;
    bool CaveAir(int x,int y,int z) const;
    Block Get(int x,int y,int z) const;
    int Water(int x,int y,int z) const;
    float WaterHeight(int x,int y,int z) const;
    static constexpr int DaysPerSeason=8;
    unsigned calendarDay=0;
    int SeasonIndex() const {return (calendarDay/DaysPerSeason)%4;}
    float SeasonPhase() const {return SeasonIndex()+float((calendarDay%DaysPerSeason+dayTime/DaySeconds)/DaysPerSeason);}
    void AdvanceClock(double dt);
    double dayTime=100.;
    std::vector<ChatEntry> chat;
    void SubmitChat(std::string author,std::string input);
    double weatherTime=100.;
    WeatherFront WeatherAt(double x,double z)const;
    float GroundRain(double x,double z)const;
    void ChangeWeather(double clock);
    void StepWeather(float dt);
    static constexpr float WeatherBlendSeconds=12.f;
    float WeatherBlend()const;
    VortexField vortex;
    std::vector<WindborneBlock> debris;
    float RainSurface(int x,int z,Block& material) const;
    int AddWater(Cell p,int units);
    bool UseWoodBucket(Cell hit,Cell adjacent);
    void DropMined(Cell p,Block deposit,Block tool);
    int Lava(Cell p) const;
    int AddLava(Cell p,int units);
    float LavaHeight(Cell p) const;
    static constexpr int LavaLightLevel(int units){return units?7+(units+1)/2:0;}
    const std::vector<Cell>& NativeLavaFaces(ChunkPos pos) const;
    const std::vector<Cell>& NativeGlowOres(ChunkPos pos) const;
    void StepTemperature(float dt);
    bool Set(Cell p,Block block);
    bool PlaceTimber(Cell p,Cell support,Block item,int facing);
    Block JoinedStair(Cell p,Block stair) const;
    void Flow();
    void Drop(Cell cell,Block b);
    bool TossSlot(int slot,int amount);
    bool TossStack(Stack& stack,int amount);
    int StepDrops(float dt);
    void StepDesert(float dt);
    bool BreakTumbleweed(int64_t home);
    bool HarvestCactus(Cell cell);
    bool FellTree(Cell cut,float directionX,float directionZ);
    void StepFallingTrees(float dt);
    std::vector<FallingTree> fallingTrees;
    std::set<int> felledChunks;
    const auto& Tumbleweeds()const{return tumbleweeds_;}
    static constexpr float WindX=.82906f,WindZ=.55914f;
    bool ClearDropPath(std::array<float,3> from,std::array<float,3> to) const;
    static constexpr int LightHalo=16;
    uint64_t LightRevision() const { return lightRevision_; }
    const auto& Torches()const{return torches_;}
    uint64_t LightVersion(ChunkPos pos) const;
    const std::set<KeyType>& Extras(ChunkPos pos) const;
    const auto& ExploredChunks()const{return explored_;}
    std::vector<LooseBlock> drops;
    int64_t Volume() const;
    bool Save(const std::filesystem::path& file) const;
    bool Restore(const std::filesystem::path& file);
    static std::vector<Entry> List(const std::filesystem::path& dir);
    const std::set<KeyType>& Extras(int slot) const;
    const std::set<KeyType>& Wet(int slot) const;
    std::set<int> dirty,waterDirty,lightingDirty;
    Recipe recipe;
    Traveler player;
    Cell beacon{72,0,72};
    Cell spawn{80,0,104};
    Cell FirePit() const {return {81,At(81,101).height,101};}
private:
    bool DropObstructed(float x,float y,float z) const;
    VoxelWorld(Recipe recipe,bool scenery,std::shared_ptr<Overworld263> terrain);
    std::shared_ptr<Overworld263> terrain_;
    mutable std::array<std::shared_ptr<const TerrainChunk263>,16> terrainCache_{};
    const TerrainChunk263& NativeChunk(int x,int z) const;
    std::vector<WeatherEpoch> pastWeather_;
    float weatherBlendAge_=WeatherBlendSeconds;
    float stormTick_=0,stripX_=0,stripZ_=0,stripRadius_=0;
    std::vector<Cell> scourColumns_;
    uint32_t stormSerial_=0;
    void ScourVortex(float dt);
    void SettleDebris(float dt);
    void MergeDrops();
    std::vector<Tumbleweed> tumbleweeds_;
    std::set<KeyType> tumbleweedSites_;
    float desertPulse_=0,fruitClock_=0;
    void SeedTumbleweeds();
    float dropMergeClock_=0;
    mutable std::array<std::map<ChunkPos,uint64_t>,SurveyLevels> surveyVersions_;
    void TouchSurvey(ChunkPos pos)const;
    void Decorate();
    bool restoringRegions_=false,scenery_=false;
    ChunkPos streamCenter_{Grid/2,Grid/2};
    std::vector<ChunkPos> pendingStream_;
    void Populate(int x,int z,bool original);
    Column SampleColumn(int x,int z) const;
    using CaveChunk=std::array<CaveColumn,Chunk*Chunk>;
    CaveChunk BuildCaves(int ox,int oz) const;
    mutable std::map<ChunkPos,CaveChunk> caves_;
    const std::set<KeyType>& cells(const std::map<ChunkPos,std::set<KeyType>>& table,int slot) const;
    std::array<ChunkPos,Grid*Grid> resident_{};
    std::set<ChunkPos> explored_;
    mutable std::unordered_map<int64_t,Column> columnCache_;
    std::unordered_map<KeyType,std::array<float,3>> currents_;
    void PutExtra(Cell p);
    void TrackColumnTop(Cell p);
    bool Supported(Cell p,const Attachment& attachment) const;
    void Detach(Cell p,const Attachment& attachment);
    void Wake(Cell p);
    void DirtyLighting(Cell p);
    uint64_t lightRevision_=0;
    std::set<KeyType> torches_;
    std::map<ChunkPos,uint64_t> lightVersions_;
    void SetWater(Cell p,int n);
    void SetLava(Cell p,int units);
    void TrackLavaCeiling(Cell p);
    void FlowLava();
    void CheckGrass(Cell p);
    void DecayGrass();
    std::map<KeyType,int> lavaAmounts_;
    std::map<ChunkPos,int> lavaCeilings_;
    std::set<KeyType> lavaActive_;
    std::set<ChunkPos> lavaSeeded_;
    KeyType lastLava_=0;
    std::map<KeyType,unsigned> coveredGrass_;
    float thermalClock_=0;
    void Dirty(Cell p,std::set<int>& chunks);
    std::vector<Column> columns_;
    std::map<ChunkPos,std::set<KeyType>> extras_,wet_;
    std::map<KeyType,Block> trees_,edits_;
    std::unordered_map<KeyType,KeyType> treeOwners_;
    std::map<std::pair<int,int>,int> editTops_;
    std::map<KeyType,int> liquid_;
    std::set<KeyType> active_;
    unsigned tick_=0;
    int rows_=0;
};
}
