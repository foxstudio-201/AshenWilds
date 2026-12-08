#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <optional>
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
// Old saves use the original IDs for bottom slabs. Other halves and pairs have
// their own world states, including which type of slab a pair should drop.
enum class SlabForm { Bottom,Top,West,East,North,South,HorizontalPair,VerticalPair };
constexpr int SlabKinds=1+std::size(SlabMaterials)+std::size(GroundMaterials)+4;
constexpr Block FirstSlabState=Block(1700),LastSlabState=Block(int(FirstSlabState)+7*SlabKinds-1);
constexpr bool ExtraSlabState(Block b){return b>=FirstSlabState&&b<=LastSlabState;}
constexpr SlabForm FormOf(Block b){return ExtraSlabState(b)?SlabForm(1+(int(b)-int(FirstSlabState))/SlabKinds):SlabForm::Bottom;}
constexpr bool PairedSlab(Block b){return FormOf(b)>=SlabForm::HorizontalPair;}
constexpr bool VerticalSlab(Block b){auto f=FormOf(b);return (f>=SlabForm::West&&f<=SlabForm::South)||f==SlabForm::VerticalPair;}
constexpr bool IsSlab(Block b){return IsGroundSlab(b)||IsIceSlab(b)||b==SandSlab||(b>=FirstTerrainSlab&&b<=LastTerrainSlab)||(ExtraSlabState(b)&&!PairedSlab(b));}
constexpr int SlabKind(Block b){
    if(ExtraSlabState(b))return (int(b)-int(FirstSlabState))%SlabKinds;
    if(IsIceSlab(b))return SlabKinds-4+int(b)-int(FirstIceSlab);
    if(IsGroundSlab(b))return 1+int(std::size(SlabMaterials))+int(b)-int(FirstGroundSlab);
    return b==SandSlab?0:1+int(b)-int(FirstTerrainSlab);
}
constexpr Block BottomSlab(int kind){
    if(kind==0)return SandSlab;
    if(kind>=SlabKinds-4)return Block(int(FirstIceSlab)+kind-(SlabKinds-4));
    if(kind>int(std::size(SlabMaterials)))return Block(int(FirstGroundSlab)+kind-1-int(std::size(SlabMaterials)));
    return Block(int(FirstTerrainSlab)+kind-1);
}
constexpr Block SlabState(Block b,SlabForm form){
    int kind=SlabKind(b);
    return form==SlabForm::Bottom?BottomSlab(kind):Block(int(FirstSlabState)+(int(form)-1)*SlabKinds+kind);
}
constexpr bool SlabCoversFace(Block b,int face){
    // Face order: up, down, north, south, west, east.
    constexpr int covered[]={1,0,4,5,2,3};
    return PairedSlab(b)||covered[int(FormOf(b))]==face;
}
constexpr Block SlabBase(Block b){
    if(ExtraSlabState(b))b=BottomSlab(SlabKind(b));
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
constexpr Block WoodShovel=Block(1284),StoneShovel=Block(1285),IronShovel=Block(1286),WoodenClub=Block(1287);
enum class DragonTemper { Neutral, Wary, Territorial };
inline constexpr const char* DragonTemperName(DragonTemper temper){
    return temper==DragonTemper::Wary?"Wary neutral":temper==DragonTemper::Territorial?"Territorial neutral":"Neutral creature";
}
struct DragonSpeeds {float walk=0,run=0,flight=0;};
struct DragonBreed { const char *id,*name,*spawnName,*eggName,*eggTexture; bool flies; DragonTemper temper=DragonTemper::Neutral; };
inline constexpr DragonBreed DragonBreeds[]={
    {"deadly_nadder","Deadly Nadder","Deadly Nadder spawn egg","Deadly Nadder egg","deadly_nadder/egg_nadder",true},
    {"gronckle","Gronckle","Gronckle spawn egg","Gronckle egg","gronkle/egg_gronk",true},
    {"light_fury","Light Fury","Light Fury spawn egg","Light Fury egg","light_fury/light_fury_egg",true,DragonTemper::Wary},
    {"night_fury","Night Fury","Night Fury spawn egg","Night Fury egg","nightfury/egg_night_fury",true},
    {"night_light","Night Light","Night Light spawn egg","Night Light egg","night_light/egg_night_light",true,DragonTemper::Wary},
    {"nightmare","Monstrous Nightmare","Monstrous Nightmare spawn egg","Monstrous Nightmare egg","monstrous_nightmare/egg_nightmare",true,DragonTemper::Territorial},
    {"skrill","Skrill","Skrill spawn egg","Skrill egg","skrill/egg_skrill",true,DragonTemper::Territorial},
    {"speed_stinger","Speed Stinger","Speed Stinger spawn egg","Speed Stinger egg","speedstinger/egg_speed_stinger_0",false},
    {"speed_stinger_leader","Speed Stinger Leader","Speed Stinger Leader spawn egg","Speed Stinger Leader egg","speedstinger/egg_speed_stinger_0",false,DragonTemper::Territorial},
    {"stinger","Stinger","Stinger spawn egg","Stinger egg","stinger/wildroar_1",false},
    {"terrible_terror","Terrible Terror","Terrible Terror spawn egg","Terrible Terror egg","terrible_terror/terrible_terror_egg",true},
    {"terrible_terror_titan_wing","Titan Wing Terrible Terror","Titan Wing Terrible Terror spawn egg","Titan Wing Terrible Terror egg","terrible_terror/terrible_terror_egg",true},
    {"triple_stryke","Triple Stryke","Triple Stryke spawn egg","Triple Stryke egg","triplestryke/triple_stryke_egg",true,DragonTemper::Territorial},
    {"zippleback","Hideous Zippleback","Hideous Zippleback spawn egg","Hideous Zippleback egg","zippleback/egg_zippleback",true},
};
constexpr int DragonCount=std::size(DragonBreeds);
constexpr int HatchCount=DragonCount+3;
// Breed and egg IDs from the four withdrawn species remain reserved in old saves.
constexpr bool RetiredDragonBreed(int breed){return breed>=14&&breed<=17;}
constexpr bool RetiredDragonNest(int kind){return kind>=17&&kind<=20;}
constexpr bool RetiredDragonEgg(int id){return id>=1293&&id<=1300;}
constexpr int FirstStingerHatch=14;
constexpr int BreedHatchKind(int breed){return breed;}
constexpr Block DragonSpawnItem(int breed){return Block(2048+breed);}
constexpr Block DragonHatchItem(int kind){return Block(2064+kind);}
constexpr Block DragonTreat=Block(2081),DragonStaff=Block(2082);
// Eight occupied cells per orientation. The lowest x/z corner owns the bench.
constexpr Block WoodBench=Block(2083),LastBenchPart=Block(2114),StoneFragments=Block(2115);
constexpr Block GrassFiber=Block(2116),GrassCord=Block(2117),StrippedLog=Block(2118),
                BoundStick=Block(2119),StoneNail=Block(2120),KnappingHammer=Block(2121),CutStick=Block(2122),EarthenKiln=Block(2123),LastKilnPart=Block(2130),
                CopperIngot=Block(2131),IronIngot=Block(2132),SteelFurnace=Block(2133),LastSteelPart=Block(2140),
                SteelPlate=Block(2141),SmithingHammer=Block(2142),Cobblestone=Block(2143),IronPlate=Block(2144),StoneAnvil=Block(2145),LastAnvilPart=Block(2152),ForgePlan=Block(2153),
                FirstForged=Block(2154),LastForged=Block(2162),IronShortSword=Block(2163),LastItem=IronShortSword;
constexpr bool BenchPart(Block b){return b>=WoodBench&&b<=LastBenchPart;}
constexpr int BenchIndex(Block b){return (int(b)-int(WoodBench))%8;}
constexpr int BenchFacing(Block b){return (int(b)-int(WoodBench))/8;}
constexpr bool SteelPart(Block b){return b>=SteelFurnace&&b<=LastSteelPart;}
constexpr bool KilnPart(Block b){return (b>=EarthenKiln&&b<=LastKilnPart)||SteelPart(b);}
constexpr bool AnvilPart(Block b){return b>=StoneAnvil&&b<=LastAnvilPart;}
constexpr int StationWidth(Block b,int facing){return AnvilPart(b)?2-(facing&1):KilnPart(b)?1:2;}
constexpr int StationDepth(Block b,int facing){return AnvilPart(b)?1+(facing&1):StationWidth(b,facing);}
constexpr bool StationPart(Block b){return BenchPart(b)||KilnPart(b)||AnvilPart(b);}
constexpr Block ForgeProducts[]={IronPlate,SteelPlate,SmithingHammer};
constexpr bool Forged(Block b){return b>=FirstForged&&b<=LastForged;}
constexpr int ForgeGrade(Block b){return Forged(b)?(int(b)-int(FirstForged))%3:-1;}
constexpr Block ForgeBase(Block b){return Forged(b)?ForgeProducts[(int(b)-int(FirstForged))/3]:b;}
constexpr Block ForgedItem(int pattern,int grade){return Block(int(FirstForged)+pattern*3+grade);}
constexpr Block StationItem(Block b){return AnvilPart(b)?StoneAnvil:SteelPart(b)?SteelFurnace:KilnPart(b)?EarthenKiln:BenchPart(b)?WoodBench:b;}
constexpr int StationIndex(Block b){return (KilnPart(b)||AnvilPart(b))?(int(b)-int(StationItem(b)))%2:BenchIndex(b);}
constexpr int StationFacing(Block b){return (KilnPart(b)||AnvilPart(b))?(int(b)-int(StationItem(b)))/2:BenchFacing(b);}
struct WorkshopAsset {Block item; const char *model,*name; int tile;};
inline constexpr WorkshopAsset WorkshopAssets[]={
    {WoodBench,"woodbench","Artisan workbench",105},{StoneFragments,"stone_fragments","Stone fragments",106},
    {GrassFiber,"grass_fiber","Long grass fiber",107},{GrassCord,"grass_cord","Grass cord",108},
    {StrippedLog,"stripped_log","Stripped log",109},{BoundStick,"bound_stick","Cord-bound stick",110},
    {StoneNail,"stone_nail","Stone nail",111},{KnappingHammer,"knapping_hammer","Knapping hammer",112},
    {CutStick,"cut_stick","Cut wooden stick",113},{EarthenKiln,"earthenware_kiln","Earthenware kiln",114},
    {CopperIngot,"copper_ingot","Copper ingot",115},{IronIngot,"iron_ingot","Iron ingot",116},
    {SteelFurnace,"steel_furnace","Steel furnace",117},{SteelPlate,"steel_plate","Steel plate",118},
    {SmithingHammer,"smithing_hammer","Iron smithing hammer",119},{Cobblestone,"cobblestone","Cobblestone",120},
    {IronPlate,"iron_plate","Iron plate",122},
    {StoneAnvil,"stone_forging_anvil","Stone forging anvil",123}
};
static_assert(LastBlock<DragonSpawnItem(0));
static_assert(LastBlock<FirstSlabState&&LastSlabState<DragonSpawnItem(0));
constexpr int DragonSpawnIndex(Block b){
    return b>=DragonSpawnItem(0)&&b<=DragonSpawnItem(DragonCount-1)?int(b)-2048:-1;
}
constexpr int DragonHatchIndex(Block b){
    return b>=DragonHatchItem(0)&&b<=DragonHatchItem(HatchCount-1)?int(b)-2064:-1;
}
constexpr bool IsDragonEgg(Block b){return DragonSpawnIndex(b)>=0||DragonHatchIndex(b)>=0;}
inline constexpr const char* StingerEggTextures[]={"speedstinger/egg_floutscout_1","speedstinger/egg_ice_breaker_2","speedstinger/egg_sweet_sting_3"};
inline constexpr const char* StingerEggNames[]={"Floutscout egg","Ice Breaker egg","Sweet Sting egg"};
constexpr bool StingerVariantEgg(int kind){return kind>=FirstStingerHatch&&kind<HatchCount;}
constexpr int HatchBreed(int kind){return StingerVariantEgg(kind)?7:kind;}
constexpr const char* HatchTexture(int kind){return StingerVariantEgg(kind)?StingerEggTextures[kind-FirstStingerHatch]:DragonBreeds[HatchBreed(kind)].eggTexture;}
enum class DragonMotion : uint8_t { Idle,Walk,Flap,Glide,Dive,Takeoff,Land,Climb,Hover,Run,Sit,Sleep,Count };
constexpr size_t DragonMotionCount=size_t(DragonMotion::Count);
enum class DragonGesture { None,Bite,Call,Curious,Breath };
inline constexpr int NightFury=3,Zippleback=13;
enum class DragonTravel : uint8_t { Ground,Climbing,Cruising,Approaching };
enum class DragonFocus { None, Goblin, Dragon, Player, Animal };
struct MobView {
    std::array<float,3> eye,forward;
    bool InView(float x,float y,float z) const{
        float dx=x-eye[0],dy=y-eye[1],dz=z-eye[2],sq=dx*dx+dy*dy+dz*dz;
        return sq<=4.f||dx*forward[0]+dy*forward[1]+dz*forward[2]>=-.31f*std::sqrt(sq);
    }
};
struct DragonSight { DragonFocus kind=DragonFocus::None;uint32_t id=0;float x=0,y=0,z=0;bool enemy=false; };
struct DragonSpring {
    float angle=0,velocity=0;
    void Track(float goal,float frequency,float dt){
        float offset=angle-goal,k=velocity+frequency*offset,decay=std::exp(-frequency*dt);
        angle=goal+(offset+k*dt)*decay;velocity=(velocity-frequency*k*dt)*decay;
    }
};
struct DragonWingRoll {
    float lag=0,angularSpeed=0;
    DragonSpring shoulder,elbow,tip;
    // Absolute angular deflection from the torso, at three stations on each wing.
    std::array<std::array<DragonSpring,3>,2> bend{};
    float Deflection(bool right,float span) const {
        const auto& wing=bend[right];
        return span<.5f?std::lerp(wing[0].angle,wing[1].angle,2.f*span):
                        std::lerp(wing[1].angle,wing[2].angle,2.f*span-1.f);
    }
    void Step(float axialTravel,float dt,float bank,float pitch);
    float At(float span) const {
        return span<.5f?std::lerp(shoulder.angle,elbow.angle,2.f*span):
                        std::lerp(elbow.angle,tip.angle,2.f*span-1.f);
    }
    float Extent() const {return std::max({std::abs(shoulder.angle),std::abs(elbow.angle),std::abs(tip.angle)});}
};
struct DragonGaze {
    DragonSpring lookYaw,lookPitch,neckYaw,neckPitch;
    float attention=0,sense=0,glanceIn=3;
    uint32_t subject=0,scan=0;
    DragonFocus focus=DragonFocus::None;
};
enum class DragonOrder : uint8_t { Follow, Attack, Guard, Sleep, Sit, Stay, Roam };
inline constexpr const char* DragonOrders[]{"Follow owner","Attack target","Defend owner","Sleep","Sit","Stay here","Roam freely"};
struct SummonEffect {float x,y,z,age=0;};
struct RiderInput {
    float forward=0,side=0;
    bool ascend=false,descend=false,fast=false,launch=false,brake=false,abilityHeld=false,menuOpen=false;
};
struct Dragon {
    bool tamed=false,returningToOwner=false;
    DragonOrder order=DragonOrder::Follow;
    DragonFocus quarry=DragonFocus::None;
    uint32_t quarryId=0;
    float hunger=100;
    DragonSpeeds Speeds(int64_t worldSeed) const;
    float BodyRadius() const;
    float BodyHeight() const;
    unsigned trust=0;
    float feedCooldown=0;
    unsigned TreatsNeeded(int64_t seed) const;
    float riderRoll=0,riderRollRate=0,holdAltitude=0;
    DragonWingRoll wingRoll;
    bool Rolling() const {return std::abs(riderRoll)>.18f||std::abs(riderRollRate)>.32f||wingRoll.Extent()>.16f;}
    bool holdingAltitude=false,recoverStroke=false;
    DragonSpring flare;
    float brakePosture=0;
    float recentDive=0,pullUpTime=0,contactTime=0;
    bool liftingStroke=false,shiftHeld=false,shiftConsumed=false,runningLaunch=false;
    unsigned beatsQueued=0,flightBursts=0;
    float strokeRemaining=0,glideElapsed=1; // radians in the current stroke, seconds since recovery
    bool CanCarry() const {return age>=300&&breed!=7&&breed!=8&&breed!=10&&breed!=11;}
    uint32_t id=0;
    static constexpr int MaxHealth=64;
    int breed=0,coat=0,health=MaxHealth;
    float x=0,y=0,z=0,vx=0,vy=0,vz=0,yaw=0,bank=0,pitch=0;
    float homeX=0,homeZ=0,phase=0,wing=0,flex=0,flexVelocity=0;
    float groundY=0,survey=0,callIn=4,wingClock=0,strideClock=0;
    float waypointX=0,waypointZ=0,cruiseHeight=0,legTime=0,settle=0,groundPause=0;
    uint32_t routeStep=0;
    float hoverTime=0,hoverHeight=0,nextHover=14,breedCooldown=0;
    float breathCooldown=0,chargeTime=0,crestAfterglow=0;
    static constexpr float MaxPlasmaHold=15.f,PlasmaWindup=3.2f,CrestFadeSeconds=2.4f;
    bool heavyBlast=false,chargingStaff=false;
    float heldCharge=0,plannedCharge=0;
    std::array<float,3> breathTarget{};
    float gestureTime=0;
    DragonGesture gesture=DragonGesture::None;
    DragonMotion motion=DragonMotion::Idle,resting=DragonMotion::Idle;
    std::array<float,DragonMotionCount> weights{1},fadeFrom{1};
    float fade=1;
    void Animate(DragonMotion next,float dt);
    DragonSpring steering,roll,lookRoll,legDrag,wingLoad,finSpread,diveTuck;
    DragonGaze gaze,rightGaze;
    DragonSpring flightBoost;
    float wingPower=1,bite=0,provoked=0;
    double age=300;
    bool female=false;
    DragonTravel travel=DragonTravel::Ground;
    float travelTime=6,landingX=0,landingY=0,landingZ=0;
    float Size() const {return .32f+.68f*float(std::min(age/300.,1.));}
    float BeatPeriod() const {return (breed==1?.36f:breed==10||breed==11?.90f:1.2f)*std::sqrt(Size());}
    static constexpr float ClimbTime=2.5f;
    bool PreparingLaunch() const {return travel==DragonTravel::Climbing&&travelTime>ClimbTime;}
    float PlasmaCharge() const {
        if(chargeTime<=0)return 0;
        float duration=plannedCharge>0?plannedCharge:PlasmaWindup;
        return std::clamp((chargingStaff?heldCharge:duration-chargeTime)/duration,0.f,1.f);
    }
    float PlasmaJaw() const {
        if(chargeTime>0){
            float elapsed=chargingStaff?heldCharge:(plannedCharge>0?plannedCharge:PlasmaWindup)-chargeTime;
            return std::clamp(.16f+elapsed/.18f,0.f,1.f);
        }
        return std::clamp(1-(1-crestAfterglow)*CrestFadeSeconds/.42f,0.f,1.f);
    }
    float CrestCharge() const {return breed==NightFury?std::max(PlasmaCharge(),crestAfterglow):0.f;}
    const char* LifeStage() const {return age<12?"Hatchling":age<300?"Juvenile":"Adult";}
};
struct DragonCorpse { Dragon pose; float age=0,restTime=0; };
struct DragonNest { int kind; int x,y,z; float remaining; };
struct PlasmaBolt {
    std::array<float,3> position,velocity,origin;
    float life;
    bool heavy;
    uint32_t caster;
    float power=0;
};
struct PlasmaBurst {
    float x,y,z,radius,age;
    PlasmaBolt incoming;
    std::array<float,3> normal;
    uint32_t seed;
    static constexpr float SmokeLifetime=2.35f;
};
struct PlasmaFragment {
    Block material;
    std::array<float,3> position,velocity;
    float size,spin,age,lifetime;
};
struct DragonWake {float x,y,z,radius,strength,age;};
enum class DragonCall { Flap,Growl,Hurt,Death };
struct DragonSound {int breed;DragonCall call;unsigned variant;float x,y,z;};

enum class MobSpecies { Goblin,Carp,TropicalFish,Goby,Clownfish };
struct SpawnEgg {
    MobSpecies species; Block item; const char* name; int tile;
    std::array<unsigned char,3> shell,spots;
};
inline constexpr Block GoblinEgg=Block(1288);
inline constexpr Block CarpEgg=Block(1289),TropicalFishEgg=Block(1290);
inline constexpr Block GobyEgg=Block(1291),ClownfishEgg=Block(1292);
inline constexpr SpawnEgg SpawnEggs[]={
    {MobSpecies::Goblin,GoblinEgg,"Goblin spawn egg",126,{161,179,71},{106,58,43}},
    {MobSpecies::Carp,CarpEgg,"Carp spawn egg",126,{242,219,172},{178,64,37}},
    {MobSpecies::TropicalFish,TropicalFishEgg,"Tropical fish spawn egg",126,{47,156,165},{245,168,64}},
    {MobSpecies::Goby,GobyEgg,"Goby spawn egg",126,{160,171,118},{151,75,95}},
    {MobSpecies::Clownfish,ClownfishEgg,"Clownfish spawn egg",126,{240,117,37},{250,239,210}}
};
constexpr const SpawnEgg* EggFor(Block item){
    for(const auto& egg:SpawnEggs)if(egg.item==item)return &egg;
    return nullptr;
}
enum class ToolKind { Pickaxe,Axe,Shovel,Club,Staff,Hammer,Sword };
struct ToolDefinition { Block id;ToolKind kind;int tier;const char* name;const char* model;int damage;float mass=1.f,attacksPerSecond=1.5f,bladeReach=.7f; };
inline constexpr ToolDefinition Tools[]={
    {IronShortSword,ToolKind::Sword,2,"Iron short sword","iron_short_sword",7,.75f,2.2f,.89f},
    {WoodPickaxe,ToolKind::Pickaxe,0,"Wooden pickaxe","wood_pickaxe",4,1.10f,1.65f,.7f},
    {StonePickaxe,ToolKind::Pickaxe,1,"Stone pickaxe","stone_pickaxe",5,1.80f,1.30f,.7f},
    {IronPickaxe,ToolKind::Pickaxe,2,"Iron pickaxe","iron_pickaxe",7,2.00f,1.25f,.7f},
    {WoodAxe,ToolKind::Axe,0,"Wooden axe","wood_axe",7,1.00f,1.65f,.7f},{StoneAxe,ToolKind::Axe,1,"Stone axe","stone_axe",9,1.60f,1.35f,.7f},
    {IronAxe,ToolKind::Axe,2,"Iron axe","iron_axe",11,1.80f,1.30f,.7f},
    {WoodShovel,ToolKind::Shovel,0,"Wooden shovel","wood_shovel",3,0.85f,1.80f,.7f},{StoneShovel,ToolKind::Shovel,1,"Stone shovel","stone_shovel",4,1.20f,1.55f,.7f},
    {IronShovel,ToolKind::Shovel,2,"Iron shovel","iron_shovel",5,1.40f,1.50f,.7f},
    {WoodenClub,ToolKind::Club,0,"Wooden club","wooden_club",6,1.25f,1.60f,.7f},
    {DragonStaff,ToolKind::Staff,1,"Dragon Spear","dragon_spear",3,1.90f,1.10f,.7f},
    {KnappingHammer,ToolKind::Hammer,1,"Knapping hammer","knapping_hammer",4,1.00f,1.50f,.7f},
    {SmithingHammer,ToolKind::Hammer,2,"Iron smithing hammer","smithing_hammer",6,2.30f,1.05f,.7f}
};
constexpr const ToolDefinition* ToolFor(Block b){
    b=ForgeBase(b);
    for(const auto& tool:Tools)if(tool.id==b)return &tool;
    return nullptr;
}
inline constexpr unsigned CriticalChance=15;
constexpr int MeleeDamage(Block item,bool critical=false){
    const auto* tool=ToolFor(item);
    int base=tool?tool->damage:4;
    return critical?(3*base+1)/2:base;
}
struct DamageNumber {float x,y,z,age,drift;int amount;bool critical;};
constexpr float DamageNumberLifetime=.95f;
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
constexpr bool KnownBlock(int n){return (n>=int(StoneAnvil)&&n<=int(LastAnvilPart))||n==int(Cobblestone)||(n>=int(SteelFurnace)&&n<=int(LastSteelPart))||(n>=int(EarthenKiln)&&n<=int(LastKilnPart))||(n>=int(FirstSlabState)&&n<=int(LastSlabState))||(n>=int(WoodBench)&&n<=int(StoneFragments))||(n>=0&&n<=int(LastTimberJoint))||(n>=int(FirstStair)&&n<=1117)||(n>=1155&&n<=int(LastGroundSlab))||(n>=int(FirstForestLimb)&&n<=int(LastBlock));}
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
constexpr bool KnownItem(int id){return (id>=int(WoodBench)&&id<=int(LastItem))||id==int(DragonTreat)||id==int(DragonStaff)||(id>=0&&id<=int(LastItem)&&IsDragonEgg(Block(id)))||KnownBlock(id)||(id>=0&&id<=int(LastItem)&&EggFor(Block(id)))||(id>=512&&id<=int(LastGear))||(id>=1118&&id<=int(StonePickaxe))||
    (id>=1200&&id<=int(RawMineral(MineralCount-1)))||(id>=1240&&id<=int(MineralChip(MineralCount-1)))||(id>=int(IronPickaxe)&&id<=int(WoodenClub));}
inline constexpr const char* GearNames[]={"Tracker hood","Ranger tunic","Field trousers","Trail boots","Copper circlet","Amber earring","River pendant","Bronze cuff","Ember ring","Utility belt","Trail anklet","Artisan field pack"};
constexpr bool IsGrassVariant(Block b){return b>=FirstGrassVariant&&b<=LastGrassVariant;}
constexpr int PlantIndex(Block b){return IsGrassVariant(b)?OriginalPlants+int(b)-int(FirstGrassVariant):int(b)-int(Block::MeadowGrass);}
constexpr Block PlantBlock(int i){return i<OriginalPlants?Block(int(Block::MeadowGrass)+i):Block(int(FirstGrassVariant)+i-OriginalPlants);}
constexpr bool TallGrass(Block b){return IsGrassVariant(b)&&PlantModels[PlantIndex(b)].authoredHeight>1.f;}
constexpr Block CutGrass(Block b){
    if(b==PlantBlock(6))return PlantBlock(11);
    if(b==PlantBlock(14))return PlantBlock(10);
    if(b==PlantBlock(15))return PlantBlock(13);
    return Block::MeadowGrass;
}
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
    if(ExtraSlabState(b))return SlabState(b,VerticalSlab(b)?SlabForm::West:SlabForm::Bottom);
    if(StationPart(b))return StationItem(b);
    if(ForestBranch(b))return ForestPiece(SpeciesOf(b),IsRoot(b)?14:2);
    if(TreePart(b))return IsRoot(b)?Block::RootE:Block::BranchE;
    return IsStair(b)?StairItem(StairMaterialIndex(b)):b;
}
constexpr bool IsTorch(Block b){return b>=TorchTop&&b<=TorchWest;}
enum class ItemTag { LightSource };
constexpr bool HasItemTag(Block b,ItemTag tag){return tag==ItemTag::LightSource&&IsTorch(b);}
constexpr Block TorchItem=TorchTop;
inline constexpr float DropLifetime=300.f;
struct LooseBlock { Block kind;float x,y,z,vx,vy,vz,age; int amount=1; float pickupAt=.7f; int wear=0; };
constexpr bool IsPlant(Block b){return (b>=Block::MeadowGrass&&b<=Block::Pondweed)||IsGrassVariant(b);}
constexpr bool IsSolid(Block b){return b!=Block::Air&&!IsPlant(b)&&b!=Block::Water&&b!=TerrainLava&&!IsTorch(b);}
constexpr bool HasIceReflection(Block b){auto m=BuildingMaterial(b);return m==PackedIce||m==BlueIce||m==CrystalIce;}
constexpr bool CarryBlock(Block b){return b!=Block::Air&&KnownBlock(int(b))&&!IsTorch(b)&&!IsDesertIngredient(b)&&!ToolFor(b);}
constexpr bool BlocksLight(Block b){return IsSolid(b)&&!StationPart(b)&&b!=StoneFragments&&BuildingMaterial(b)!=CrystalIce;}
constexpr float SolidHeight(Block b){return KilnPart(b)?1.f:b==StoneFragments?.25f:BenchPart(b)?(BenchIndex(b)<4?.92f:0.f):IsSolid(b)?(IsSlab(b)&&FormOf(b)==SlabForm::Bottom?.5f:1.f):0.f;}
constexpr bool ModelCollider(Block b){return b==StoneFragments||TreePart(b)||IsTrunk(b)||IsCactus(b);}
constexpr bool CoversGrass(Block b){
    return IsSolid(b)&&!ModelCollider(b)&&!StationPart(b)&&!IsCanopy(b)&&!IsStair(b)&&(!IsSlab(b)||PairedSlab(b));
}
struct CollisionBox {float x0,y0,z0,x1,y1,z1;};
constexpr int FragmentForms=64;
struct Cell;
int FragmentForm(int64_t seed,Cell cell);
std::span<const CollisionBox> ModelBoxes(Block b,int form=-1);
float ModelSurface(Block b,float x,float z,bool bottom,int form=-1);
constexpr float BlockSurface(Block b,float x,float z,int form=-1){
    if(KilnPart(b)&&StationIndex(b)==1)return x>.06f&&x<.94f&&z>.06f&&z<.94f?1.f:0.f;
    if(ModelCollider(b))return ModelSurface(b,x,z,false,form);
    if(VerticalSlab(b)&&!PairedSlab(b)){
        switch(FormOf(b)){
        case SlabForm::West:return x<.5f;
        case SlabForm::East:return x>=.5f;
        case SlabForm::North:return z<.5f;
        default:return z>=.5f;
        }
    }
    if(BenchPart(b)&&BenchIndex(b)>=4){
        int n=BenchIndex(b);float u=(n&1)+x-1.f,v=((n>>1)&1)+z-1.f;
        float back=BenchFacing(b)==0?v:BenchFacing(b)==1?u:BenchFacing(b)==2?-v:-u;
        return back>.28f&&back<.64f?.76f:0.f;
    }
    if(IsStair(b))return StairInverted(b)||StairRaised(b,x,z)?1.f:.5f;
    return SolidHeight(b);
}
constexpr float BlockBottom(Block b,float x,float z,int form=-1){
    if(ModelCollider(b))return ModelSurface(b,x,z,true,form);
    if(FormOf(b)==SlabForm::Top)return .5f;
    return IsStair(b)&&StairInverted(b)&&!StairRaised(b,x,z)?.5f:0.f;
}
enum class GoblinAct { Idle,Walk,Run,Attack,Detect,Guard,Hop,Jump,Swim,Dance,Rest,Look,Scratch,Fidget,BlockWeapon };
enum class GoblinState { Roam,Notice,Hunt,Strike,Parry,Dodge,Backstep,Roll,Flee,Shelter,Revel };
struct Goblin {
    static constexpr int MaxHealth=32;
    static constexpr float Radius=.36f,Height=1.58f,Eye=1.29f;
    uint32_t id=0,random=1;
    int64_t pack=0;
    float x=0,y=0,z=0,yaw=0;
    float headTurn=0,headPitch=0,gazeWeight=0;
    int health=MaxHealth;
    Block weapon=StoneAxe;
    GoblinState state=GoblinState::Roam;
    GoblinAct clip=GoblinAct::Idle,previous=GoblinAct::Idle;
    float phase=0,previousPhase=0,blend=1,age=0;
    float timer=0,sense=0,memory=0,defense=0,recover=0,decision=0;
    float goalX=0,goalY=0,goalZ=0,side=1,vertical=0,fallSpeed=0;
    int target=-2;
};
struct GoblinCorpse {
    Goblin pose;
    float kickX,kickZ,age=0;
    static constexpr float RestTime=3.5f,SinkTime=1.8f;
};
struct ExperienceOrb {float x,y,z,vy=1.8f,age=0;int value=1;};
struct AnimalTarget {float x,y,z;int health;};

struct Tumbleweed {int64_t home;float x,y,z,roll,fall=0;};
enum class Region { Meadow, Woodland, Highland, Alpine, Shore };
enum class TerrainPreset { Default, Superflat, LargeBiomes, Amplified, FloatingIslands, Legacy };
struct Recipe { std::string name; Mode mode=Mode::Survival; int64_t seed=1; int relief=1, plants=1; TerrainPreset terrain=TerrainPreset::Default; int landscape=5; };
class Overworld263;
struct TerrainChunk263;
enum class Habitat : uint8_t { Plains, Forest, Jungle, Marsh, Taiga, Alpine, Rocky, Desert, Savanna, Beach, Ocean, River, Meadow, Barren };
struct Column { short height=0; Region region=Region::Meadow; uint32_t decoration=0; Habitat habitat=Habitat::Plains; const char* biomeName="Plains"; };
struct Cell { int x,y,z; bool operator==(const Cell&) const=default; };
struct SlabPlacement {Cell cell;Block state;Block previous;};
constexpr Cell BenchAnchor(Cell p,Block part){
    if(AnvilPart(part)){int n=StationIndex(part),odd=StationFacing(part)%2;return {p.x-n*(1-odd),p.y,p.z-n*odd};}
    if(KilnPart(part))return {p.x,p.y-StationIndex(part),p.z};
    int n=BenchIndex(part);return {p.x-(n&1),p.y-(n>>2),p.z-((n>>1)&1)};
}
struct TreeCell {Cell cell;Block type;};
struct FallingTree {
    Cell pivot{};
    float dx=0,dz=1,angle=0,spin=.14f,lift=0,verticalSpeed=0,release=0;
    float slide=0,slideSpeed=0;
    float lever=1;
    bool landed=false,hit=false,heavy=false,dropsOnly=false;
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
enum class HarvestRequirement { None, Axe, StonePickaxe, Gather };
HarvestRequirement HarvestRule(Block block);
bool CanMine(Block block,Block tool);
float MiningSeconds(Block b,Block tool=Block::Air,int depth=0);
Block VeinMaterial(int x,int y,int z,int depth,uint32_t seed,Block host);
constexpr int Durability(Block b){
    if(Forged(b)&&ForgeBase(b)==SmithingHammer)return 160+ForgeGrade(b)*160;
    if(const auto* tool=ToolFor(b))return (tool->tier==0?64:tool->tier==1?144:320)+(tool->kind==ToolKind::Club?24:0);
    if(IsWoodBucket(b))return 80;
    constexpr int gear[]{128,224,192,160,150,96,128,120,144,180,112,256};
    static_assert(std::size(gear)==int(Gear::Count));
    return IsGear(b)?gear[int(b)-int(GearItem(Gear::Hood))]:0;
}
struct Stack {
    Block type=Block::Air;
    int amount=0,wear=0;
    void Wear(int uses=1){
        const int life=Durability(type);
        if(life&&uses>0&&(wear+=uses)>=life)*this={};
    }
};
enum class Stance { Standing, Crouching, Swimming };
constexpr int PackSlots=27, BeltSlots=9, TotalSlots=36, StackLimit=64;
constexpr int MaxStackFor(Block item){
    return ToolFor(item)||IsWoodBucket(item)||IsGear(item)?1:StackLimit;
}
inline constexpr Gear WornKinds[]={Gear::Hood,Gear::Tunic,Gear::Trousers,Gear::Boots,Gear::Circlet,Gear::Earring,Gear::Earring,Gear::Pendant,Gear::Cuff,Gear::Cuff,Gear::Ring,Gear::Ring,Gear::Belt,Gear::Anklet,Gear::FieldPack};
inline constexpr const char* WornNames[]={"Head","Torso","Legs","Feet","Head","Left ear","Right ear","Neck","Left wrist","Right wrist","Left ring","Right ring","Waist","Ankles","Back slot"};
constexpr int WornCount=std::size(WornKinds),CraftStart=TotalSlots+WornCount,CraftOutput=CraftStart+4,OffhandSlot=CraftOutput+1,AllSlots=OffhandSlot+1;
constexpr int BenchStart=AllSlots,BenchOutput=BenchStart+36,BenchEnd=BenchOutput+1;
struct WorkbenchGrid {
    Cell anchor{};
    int facing=0;
    bool kiln=false,steel=false,anvil=false;
    int pattern=-1,hits=0,perfect=0;
    float phase=0,stroke=0,sparkAge=2,contactX=0,contactZ=0;
    bool pendingHit=false,onMark=false;
    int ForgePattern()const;
    int Blows()const{return pattern==2?9:pattern==1?7:5;}
    float Window()const{return .31f-.045f*std::max(0,pattern)-.075f*hits/Blows();}
    float Cursor()const{return 1.f-std::abs(phase-1.f);}
    float Zone()const{return .48f+.18f*std::sin(1.74f*hits+.61f*pattern);}
    std::array<float,3> Contact()const;
    bool WithinHammerReach(float x,float y,float z)const;
    void SetContact(float x,float z);
    float door=0.f;
    int InputCount()const{return steel?6:4;}
    bool Accessible()const{return !steel||door>=1.f;}
    bool Visible(int index)const{return anvil?(index>=0&&index<=9)||index==36:!kiln||index<InputCount()+2||index==36;}
    float temperature=20.f;
    float Heat()const{return temperature;}
    bool CanFire()const;
    bool Fire();
    std::array<Stack,37> slots{};
    float remaining=0, duration=0;
    std::vector<Stack> consumed;
};
struct CraftRecipe {
    Block result;int amount;float seconds;std::array<Block,36> ingredients;
    std::array<int,36> quantities{};bool shaped=false;int width=2;
    int Need(int i)const{return std::max(1,quantities[i]);}
};
const std::vector<CraftRecipe>& CraftRecipes();
constexpr int RiverCellY=3;
constexpr float FullSurface=8.f/9.f,RiverSurface=RiverCellY+FullSurface;
constexpr double DaySeconds=1200.;
struct Traveler {
    std::array<float,3> driftVelocity{};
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
    enum class Cause { Unknown, Fall, Drowning, Lava, Cold, Heat, Goblin, Dragon, Plasma, Crash, Tree, TreeImpact };
    Cause deathCause=Cause::Unknown;
    void Hit(int impact,Cause cause=Cause::Unknown);
    bool beacon=false,fieldPackAwarded=false;
    std::array<Stack,BeltSlots> belt{};
    std::array<Stack,PackSlots> pack{};
    std::array<Stack,AllSlots-TotalSlots> fittings{};
    const Stack& Offhand() const {return Slot(OffhandSlot);}
    float craftRemaining=0;
    std::shared_ptr<WorkbenchGrid> station,forging;
    int HammerSlot()const;
    bool BeginForge();
    bool ForgeInReach()const;
    bool SwingForge();
    int SlotCount()const{return station?BenchEnd:AllSlots;}
    int GridWidth()const{return station?6:2;}
    int GridStart()const{return station?BenchStart:CraftStart;}
    int OutputSlot()const{return station?BenchOutput:CraftOutput;}
    float& CraftTime(){return station?station->remaining:craftRemaining;}
    bool ExpandedBench() const {return fittings[WornCount-1].type==GearItem(Gear::FieldPack);}
    int MatchingRecipe(int preferred=-1) const;
    bool BeginCraft(int preferred=-1);
    bool CanRemove(int slot) const;
    Stance stance=Stance::Standing;
    bool flying=false;
    float air=15.f;
    float Height() const {return stance==Stance::Swimming?.6f:stance==Stance::Crouching?1.5f:1.8f;}
    float Eye() const {return stance==Stance::Swimming?.4f:stance==Stance::Crouching?1.27f:1.62f;}
    Stack& Slot(int i){return i>=BenchStart?station->slots[i-BenchStart]:i<BeltSlots?belt[i]:i<TotalSlots?pack[i-BeltSlots]:fittings[i-TotalSlots];}
    const Stack& Slot(int i)const{return i>=BenchStart?station->slots[i-BenchStart]:i<BeltSlots?belt[i]:i<TotalSlots?pack[i-BeltSlots]:fittings[i-TotalSlots];}
    int SlotLimit(int slot,Block type) const;
    bool TakeSlot(int slot,Stack& carried,bool half);
    bool PlaceSlot(int slot,Stack& carried,int amount,bool allowSwap=false);
    bool Transfer(int source,int destination);
    int64_t Count() const;
    int StorageFor(Block type) const;
    int Store(Block type,int amount,int wear=0);
};
struct LodSpan {short low,high;Block material;};
struct LodColumn {Habitat habitat;std::vector<LodSpan> spans;};
struct LodChunk {std::array<LodColumn,16> columns;};
struct SurveyColumn {short surface,ground;Block block;Region biome; Habitat habitat=Habitat::Plains;};
constexpr int SurveyHalo=4,SurveyWidth=Chunk+2*SurveyHalo;
using SurfaceSheet=std::array<SurveyColumn,SurveyWidth*SurveyWidth>;
struct ChatEntry {std::string author,input,reply,detail;};
inline constexpr int ChatLimit=128;
struct WeatherFront;
struct WeatherEpoch {double offset;float weight;};
struct FishSpecies {
    MobSpecies mob;
    const char* name;
    const char* asset;
    int skins,health,breedingSeason;
    bool laysEggs;
    float cruise,head,tail,halfWidth;
};
// Stable order: the realm format stores the species index.
inline constexpr std::array<FishSpecies,4> FishKinds{{
    {MobSpecies::Carp,"Carp","carp",7,12,0,true,.70f,.20f,.48f,.47f},
    {MobSpecies::TropicalFish,"Tropical fish","tropical",7,7,1,false,.81f,.20f,.23f,.33f},
    {MobSpecies::Goby,"Goby","goby",2,9,0,true,.56f,.21f,.51f,.47f},
    {MobSpecies::Clownfish,"Clownfish","clownfish",15,6,1,true,.75f,.21f,.29f,.32f}
}};
constexpr bool FishEgg(Block b){auto egg=EggFor(b);return egg&&egg->species!=MobSpecies::Goblin;}
struct Fish {
    uint32_t id=0,school=0;
    int species=0,variant=0,health=1;
    bool female=false,stranded=false;
    float x=0,y=0,z=0,yaw=0,phase=0,age=0,speed=0,flee=0;
    float airDamage=0,hop=0,verticalSpeed=0,breedingRest=0,gestation=0;
    float escapeBlend=0,landBlend=0;
    std::array<float,6> heading{},elevation{};
    float pitch=0,goalTime=0,pace=1;
    std::array<float,3> velocity{},goal{};
    uint32_t decision=0;
    int MaxHealth() const {return FishKinds[species].health;}
    float Growth() const {return .38f+.62f*std::clamp(age/180.f,0.f,1.f);}
};
struct FishRoe {float x,y,z,remaining;uint32_t school;int variant,count,species=0;};
struct WindborneBlock {Block type;float x,y,z,vx,vy,vz,age,release;bool shatter;};
struct VortexField {float x=0,y=0,z=0,power=0,radius=0;int grade=0;bool water=false;};
struct Entry {std::filesystem::path path; Recipe recipe;};
float TerrainNoise(float x,float z,uint32_t seed);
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
    int SeaCell() const {return recipe.terrain==TerrainPreset::Superflat||recipe.terrain==TerrainPreset::FloatingIslands?-65:Modern()?62:RiverCellY;}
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
    void Dirty(Cell p,std::set<int>& chunks) const;
    void StreamAround(float x,float z,int budget=Grid*Grid);
    bool SimulationChunksReady() const {return pendingStream_.empty()&&dirty.empty()&&waterDirty.empty();}
    struct SceneryInput {
        struct Tile {
            ChunkPos pos;
            bool explored=false;
            std::vector<KeyType> extras;
            std::vector<std::pair<KeyType,int>> water;
        };
        Recipe recipe;
        std::shared_ptr<Overworld263> terrain;
        Cell beacon;
        std::array<Tile,9> tiles;
        std::vector<std::pair<KeyType,Block>> edits,trees;
        std::vector<std::pair<KeyType,int>> lava;
        VoxelWorld Materialize() const;
    };
    SceneryInput CaptureScenery(ChunkPos pos,bool surveyOnly=false) const;
    VoxelWorld ScenerySnapshot(ChunkPos pos,bool surveyOnly=false) const;
    VoxelWorld HorizonSnapshot(int cx,int cz,int span) const;
    std::shared_ptr<LodChunk> MakeLodChunk();
    std::shared_ptr<LodChunk> MakeCoarseLodChunk(ChunkPos pos) const;
    void GenerateScenery();
    bool HasSceneryEdits() const {return !edits_.empty()||!liquid_.empty();}
    bool HasTrackedTerrain() const {return !explored_.empty()||!extras_.empty()||!wet_.empty();}
    SurfaceSheet SurveySurface(ChunkPos chunk) const;
    std::array<SurveyColumn,81> Horizon(int x,int z,int step) const;
    bool SceneryHasSkyIslands()const;
    int MainlandHeight(int x,int z)const;
    bool Explored(int x,int z) const;
    Block MapSurface(int x,int z,int& height) const;
    bool HasCactusSeed(int x,int z,const Column& column) const;
    bool HasTreeSeed(int x,int z,const Column& column) const;
    Block PlantAt(int x,int y,int z) const;
    std::array<float,3> Current(int x,int y,int z) const;
    mutable uint64_t mapRevision=1;
    struct ChartTile {
        std::array<unsigned char,Chunk*Chunk*3> rgb{};
        uint64_t revision=0;
        unsigned day=0;
    };
    mutable std::map<ChunkPos,ChartTile> chartTiles;
    mutable std::set<ChunkPos> unpainted;
    mutable std::set<ChunkPos> charted;
    static constexpr int ChartPageChunks=8;
    static ChunkPos ChartPage(ChunkPos chunk){
        auto page=[](int i){return i/ChartPageChunks-int(i%ChartPageChunks<0);};
        return {page(chunk.first),page(chunk.second)};
    }
    mutable std::set<ChunkPos> chartPages;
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
    Block BodyMaterial(int x,int y,int z) const;
    int Water(int x,int y,int z) const;
    float WaterHeight(int x,int y,int z) const;
    static constexpr int DaysPerSeason=8;
    unsigned calendarDay=0, calendarYear=0;
    double OrbitalDay() const {return double(calendarYear)*(4*DaysPerSeason)+calendarDay+dayTime/DaySeconds;}
    int SeasonIndex() const {return (calendarDay/DaysPerSeason)%4;}
    float SeasonPhase() const {return SeasonIndex()+float((calendarDay%DaysPerSeason+dayTime/DaySeconds)/DaysPerSeason);}
    void AdvanceClock(double dt);
    void FastForwardTo(double target);
    double dayTime=100.;
    double clockDistance=0,clockDuration=0,clockElapsed=0;
    std::vector<ChatEntry> chat;
    void SubmitChat(std::string author,std::string input);
    double weatherTime=100.;
    WeatherFront WeatherAt(double x,double z)const;
    float GroundRain(double x,double z)const;
    void ChangeWeather(double clock);
    void StepWeather(float dt);
    static constexpr float WeatherBlendSeconds=12.f;
    float WeatherBlend()const;
    struct WeatherStrength { float storm=1, tornado=1, pull=1, eject=1; };
    WeatherStrength weatherStrength;
    VortexField vortex;
    std::vector<WindborneBlock> debris;
    int ColumnRoofBound(int x,int z) const;
    float RainSurface(int x,int z,Block& material) const;
    int AddWater(Cell p,int units);
    bool UseWoodBucket(Cell hit,Cell adjacent);
    bool GatherFragments(Cell p);
    void DropMined(Cell p,Block deposit,Block tool);
    int Lava(Cell p) const;
    int AddLava(Cell p,int units);
    float LavaHeight(Cell p) const;
    static constexpr int LavaLightLevel(int units){return units?7+(units+1)/2:0;}
    const std::vector<Cell>& NativeLavaFaces(ChunkPos pos) const;
    const std::vector<Cell>& NativeGlowOres(ChunkPos pos) const;
    void StepTemperature(float dt);
    bool Set(Cell p,Block block);
    std::optional<float> FootSupport(float x,float feetY,float z)const;
    bool CanPlaceBench(Cell anchor,Block station=WoodBench,int facing=0) const;
    bool PlaceBench(Cell anchor,int facing,Block station=WoodBench);
    bool OpenBench(Cell p);
    const auto& Workbenches()const{return benches_;}
    void StepCraft(float dt);
    bool PlaceTimber(Cell p,Cell support,Block item,int facing);
    std::optional<SlabPlacement> PlanSlab(Block item,Cell hit,Cell adjacent,Cell destination,float u,float v,float w) const;
    Block JoinedStair(Cell p,Block stair) const;
    void Flow();
    void Drop(Cell cell,Block b);
    bool TossSlot(int slot,int amount);
    bool TossStack(Stack& stack,int amount);
    int StepDrops(float dt,std::vector<Stack>* collected=nullptr);
    void StepDesert(float dt);
    using GoblinEyes=std::function<std::optional<MobView>(const Goblin&)>;
    using DragonEyes=std::function<std::optional<MobView>(const Dragon&,bool)>;
    void StepGoblins(float dt,const GoblinEyes& eyes={});
    std::vector<Fish> fish;
    std::vector<FishRoe> fishRoe;
    void StepFish(float dt);
    bool StrikeFish(uint32_t id,Block tool);
    using DragonBodyFits=std::function<bool(const Dragon&,float,float,float)>;
    using DragonRay=std::function<std::optional<float>(const Dragon&,std::array<float,3>,std::array<float,3>)>;
    void StepDragons(float seconds,std::optional<std::array<float,3>> riddenMuzzle=std::nullopt,const DragonBodyFits& bodyFits={},const DragonEyes& eyes={},const DragonRay& raycast={});
    bool UseDragon(uint32_t id);
    bool DismountDragon();
    bool CommandDragon(bool hold=false);
    const Dragon* FindDragon(uint32_t id) const;
    bool SetDragonOrder(uint32_t id,DragonOrder order,DragonFocus target=DragonFocus::None,uint32_t targetId=0);
    bool RecallDragon(uint32_t id);
    void DefendOwner(DragonFocus attacker,uint32_t id);
    void ResolveDragonContacts();
    std::vector<SummonEffect> summonEffects;
    const Dragon* Mount() const;
    uint32_t mountedDragon=0;
    RiderInput riderInput{};
    std::array<float,3> AirVelocity(float x,float y,float z) const;
    bool UseDragonEgg(Block item,Cell space);
    std::vector<Dragon> dragons;
    std::vector<DragonCorpse> dragonCorpses;
    std::vector<DragonNest> nests;
    std::vector<DragonWake> wakes;
    std::vector<PlasmaBolt> plasmaBolts;
    std::vector<PlasmaBurst> plasmaBursts;
    std::vector<PlasmaFragment> plasmaFragments;
    std::vector<DragonSound> dragonSounds;
    void ResolvePlayerContacts();
    bool TouchesGoblin(float x,float y,float z,float radius,float height) const;
    int SpawnGoblinPack(int x,int z);
    bool UseSpawnEgg(Block egg,Cell space);
    bool MeleeCritical();
    int DamageMob(int& health,Block weapon,float x,float y,float z,bool critical);
    std::vector<DamageNumber> damageNumbers;
    bool StrikeDragon(uint32_t id,Block tool);
    bool StrikeGoblin(uint32_t id,Block tool);
    void StepExperience(float dt);
    bool FirePitLit() const;
    void SetCampfireLit(Cell cell,bool lit);
    std::set<KeyType> litCampfires;
    std::vector<Goblin> goblins;
    std::vector<GoblinCorpse> goblinCorpses;
    std::vector<ExperienceOrb> experienceOrbs;
    std::map<int,AnimalTarget> animals;
    bool BreakTumbleweed(int64_t home);
    bool HarvestCactus(Cell cell);
    bool FellTree(Cell cut,float directionX,float directionZ,bool dropsOnly=false);
    void StepFallingTrees(float dt);
    std::vector<FallingTree> fallingTrees;
    std::set<int> felledChunks;
    const auto& Tumbleweeds()const{return tumbleweeds_;}
    static constexpr float WindX=.82906f,WindZ=.55914f;
    bool ClearDropPath(std::array<float,3> from,std::array<float,3> to,std::optional<Cell> ignoredStation={}) const;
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
    std::map<KeyType,std::shared_ptr<WorkbenchGrid>> benches_;
    bool SetCell(Cell p,Block b);
    Block BaseBlock(int x,int y,int z) const;
    std::shared_ptr<Overworld263> terrain_;
    mutable std::vector<std::shared_ptr<const TerrainChunk263>> terrainCache_;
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
    struct PackTurn {uint32_t active=0,last=0;float remaining=0,pause=0;};
    std::map<KeyType,PackTurn> packTurns_;
    void ChoosePackAttackers(float dt);
    uint32_t combatRolls_=0;
    uint32_t workshopRolls_=0;
    void RollWorkshopExperience(const WorkbenchGrid& grid);
    void SeedGoblinPacks();
    void AlertGoblins(int64_t pack,int target,float x,float y,float z);
    uint32_t nextDragon_=1;
    float dragonSearch_=0;
    std::set<ChunkPos> dragonSites_;
    void AddDragon(int breed,float x,float y,float z,int coat=-1,bool hatch=false);
    void PairBreedingDragons();
    void StepPlasma(float dt,const DragonRay& raycast);
    void BurstPlasma(const PlasmaBolt& bolt,std::array<float,3> normal,uint32_t struckDragon);
    void FinishDragonDeath(const Dragon& d);
    void SaveDragons(std::ostream& out) const;
    bool ReadDragons(std::istream& in,int version);
    void FinishGoblinHit(std::vector<Goblin>::iterator hit,float attackerX,float attackerY,float attackerZ);
    DragonSight DragonVision(Dragon& dragon,DragonGaze& gaze,float dt,const DragonEyes& eyes,const DragonSight* other=nullptr);
    void SaveGoblins(std::ostream& out) const;
    void SaveFish(std::ostream& out) const;
    bool ReadFish(std::istream& in,int version);
    bool HatchFishItem(MobSpecies species,Cell space);
    void TickFish(float dt);
    void PopulateFish();
    uint32_t nextFish_=1,fishRoll_=0;
    float fishStep_=0,fishSpawn_=0,fishBreed_=2;
    bool ReadGoblins(std::istream& in);
    std::set<KeyType> goblinSites_;
    uint32_t nextGoblin_=1;
    float goblinSpawnClock_=0;
    float dropMergeClock_=0;
    mutable std::array<std::map<ChunkPos,uint64_t>,SurveyLevels> surveyVersions_;
    void TouchSurvey(ChunkPos pos)const;
    void Decorate();
    bool restoringRegions_=false,scenery_=false;
    ChunkPos streamCenter_{Grid/2,Grid/2};
    std::vector<ChunkPos> pendingStream_;
    void Populate(int x,int z,bool original,std::set<ChunkPos>* changedSurveys=nullptr);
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
    std::array<bool,Grid*Grid> waterReady_{};
    void ActivateWater(int slot);
    KeyType lastWater_=0;
    KeyType lastLava_=0;
    std::map<KeyType,unsigned> coveredGrass_;
    float thermalClock_=0;
    std::vector<Column> columns_;
    std::map<ChunkPos,std::set<KeyType>> extras_,wet_;
    std::map<KeyType,Block> trees_,edits_;
    std::set<KeyType> stumpCells_;
    std::unordered_map<KeyType,KeyType> treeOwners_;
    std::map<std::pair<int,int>,int> editTops_;
    std::map<KeyType,int> liquid_;
    std::set<KeyType> active_;
    unsigned tick_=0;
    int rows_=0;
};
}
