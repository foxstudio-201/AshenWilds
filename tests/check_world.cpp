#include "world/VoxelWorld.h"
#include "world/Overworld263.h"
#include "world/Ecology.h"
#include "world/ForestLayouts.h"
#include "world/PlayerMotion.h"
#include "world/LunarOrbits.h"
#include "world/Atmosphere.h"
#include "render/FootEffects.h"
#include "render/HeldItemPose.h"
#include "render/WeatherEffects.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace wilds { void CheckSkyIslands(const std::filesystem::path& dir); void CheckDragons(const std::filesystem::path& dir); void CheckGoblins(const std::filesystem::path& dir); }
using namespace wilds;
static void require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
static Cell caveTrials(VoxelWorld& w){
    std::vector<Cell> portals;
    for(int z=3;z<Side-3;++z)for(int x=3;x<Side-3;++x){
        int h=w.At(x,z).height;
        if(h>RiverCellY+2&&w.Get(x,h,z)==Block::Air&&w.CaveAir(x,h-3,z))
            portals.push_back({x,h,z});
    }
    require(!portals.empty(),"natural opening to daylight");
    Cell mouth=portals[portals.size()/2];std::vector<Cell> queue;std::set<VoxelWorld::KeyType> seen;
    auto visit=[&](int x,int z,VoxelWorld::CaveSpan span){
        if(seen.insert(VoxelWorld::Key(x,span.bottom,z)).second)queue.push_back({x,span.bottom,z});
    };
    for(auto span:w.CavesAt(mouth.x,mouth.z))if(span.top>=mouth.y&&span.bottom<=mouth.y)visit(mouth.x,mouth.z,span);
    int lowest=mouth.y,height=0;Cell hall=mouth;
    for(size_t i=0;i<queue.size();++i){auto p=queue[i];int top=p.y;
        for(auto span:w.CavesAt(p.x,p.z))if(span.bottom==p.y)top=span.top;
        top=std::min(top,int(w.At(p.x,p.z).height));lowest=std::min(lowest,p.y);
        if(top-p.y>height&&p.x>4&&p.x<Side-4&&p.z>4&&p.z<Side-4){height=top-p.y;hall=p;}
        for(auto d:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1}}){
            int x=p.x+d.x,z=p.z+d.z;if(x<0||z<0||x>=Side||z>=Side)continue;
            for(auto span:w.CavesAt(x,z))if(std::min({int(span.top),top,int(w.At(x,z).height)})-std::max<int>(span.bottom,p.y)>=1)visit(x,z,span);
        }
    }
    require(lowest<-60&&height>=10,"two-block air path links surface, chambers and deep galleries");
    require(IsSolid(w.Get(hall.x,hall.y-1,hall.z)),"chamber floor");
    std::cout<<"PASS: cave mouth "<<mouth.x<<" "<<mouth.y<<" "<<mouth.z<<", chamber "<<hall.x<<" "<<hall.y<<" "<<hall.z
             <<", height "<<height<<", connected floor "<<lowest<<"."<<std::endl;
    return hall;
}
static void playerTrials(VoxelWorld& world){
    for(int x=60;x<91;++x)for(int z=60;z<64;++z)world.Set({x,200,z},Block::Stone);
    PlayerMotion motion;auto& p=world.player;
    auto spawn=[&](float x,float y,float z){p=Traveler{};p.x=x;p.y=y;p.z=z;p.yaw=1.5707963f;motion={};};
    auto move=[&](MoveInput in,int ticks){for(int i=0;i<ticks;++i)motion.Update(world,in,1.f/60);};
    auto distance=[&](MoveInput in){spawn(61.5f,201,61.5f);move({},4);move(in,120);return p.x-61.5f;};
    MoveInput walk{1},run{1,0,false,false,true},sneak{1,0,false,true};
    const float slow=distance(sneak),normal=distance(walk),fast=distance(run);
    require(slow>2.3f&&slow<2.7f&&normal>8&&normal<8.8f&&fast>10.5f&&fast<11.3f,"crouch/walk/sprint speed");
    spawn(88.5f,201,61.5f);move({},4);move(sneak,240);
    require(p.y>=200.99f&&p.x<91.301f&&p.x>90.9f&&p.stance==Stance::Crouching,"sneak holds ledge");
    spawn(61.5f,201,61.5f);move({},5);int arcs=0;float apex=p.y;bool above=false;
    for(int i=0;i<180;++i){move({0,0,true},1);if(!above&&p.y>201.1f){above=true;++arcs;}if(p.y<201.06f)above=false;apex=std::max(apex,p.y);}
    require(arcs>=4&&apex>202.2f&&apex<202.35f,"repeated held jump and apex");
    for(int x=61;x<=82;++x)for(int z=68;z<=70;++z){
        world.Set({x,190,z},Block::Stone);
        for(int y=191;y<=195;++y)world.AddWater({x,y,z},Full);
    }
    require(std::abs(world.WaterHeight(77,195,69)-8.f/9)<.001f&&world.WaterHeight(77,194,69)==1,"liquid freeboard and covered cells");
    spawn(65,193.2f,69.5f);move({},90);
    require(p.y<192.4f&&p.air<14&&motion.Swimming()==WaterMotion::Tread,"idle treads and sinks");move({0,0,true},100);
    require(p.y>195.1f&&p.air>14,"swim to surface and recover air");
    spawn(65,193.2f,69.5f);move(walk,60);float paddle=p.x;require(motion.Swimming()==WaterMotion::Slow,"slow swimming");
    spawn(65,193.2f,69.5f);move(run,60);require(p.x>paddle+1.8f && p.stance==Stance::Swimming&&motion.Swimming()==WaterMotion::Fast,"fast swim");
    spawn(65,194,69.5f);p.pitch=-.65f;move(run,25);require(motion.Swimming()==WaterMotion::Dive,"pitched dive");
    move(run,35);require(p.y<192.8f,"swim steers down");
    spawn(65,194,69.5f);move({0,0,false,true},40);require(motion.Swimming()==WaterMotion::Dive,"descend key dive");
    for(int x=83;x<89;++x)for(int z=68;z<=70;++z)for(int y=190;y<=196;++y)world.Set({x,y,z},Block::Stone);
    spawn(81.8f,194.4f,69.5f);move({1,0,true},145);
    if(p.x<=83.4f||p.y<196.99f)std::cerr<<"Bank exit ended at "<<p.x<<", "<<p.y<<", "<<p.z<<"\n";
    require(p.x>83.4f&&p.y>=196.99f,"swim out over a full-height bank");
    spawn(80.5f,193.3f,69.5f);move(run,22);
    for(int i=0;i<180&&p.x<84.1f;++i)move({1,0,true,false,true},1);
    if(p.x<=83.4f||p.y<196.99f)std::cerr<<"Fast bank exit ended at "<<p.x<<", "<<p.y<<"\n";
    require(p.x>83.4f && p.y>=196.99f,"exit a sprint swim onto bank");
    for(int z=68;z<=70;++z)for(int y=197;y<=199;++y)world.Set({83,y,z},Block::Stone);
    spawn(81.8f,194.4f,69.5f);move({1,0,true},145);require(p.x<82.72f,"tall bank blocks swimmer");
    for(int x=62;x<=74;++x)for(int z=74;z<=76;++z){
        world.Set({x,190,z},Block::Stone);
        for(int y=191;y<=195;++y)world.AddLava({x,y,z},Full);
    }
    spawn(65,193.2f,75.5f);move(walk,60);
    require(p.x>65.5f&&p.x<65+(paddle-65)*.65f&&motion.Swimming()==WaterMotion::Slow,"lava paddling slower than water");
    spawn(65,193.2f,75.5f);move(run,60);
    require(p.x>66.45f&&p.x<67.4f&&motion.Swimming()==WaterMotion::Fast,"fast lava swimming remains viscous");
    spawn(65,193.2f,75.5f);move({0,0,false,true},45);
    require(p.y<192.5f&&motion.Swimming()==WaterMotion::Dive&&p.health<100,"lava dive and heat damage");
    move({0,0,true},60);require(p.y>193.1f,"ascend through lava");
    for(int x=75;x<=82;++x)for(int z=74;z<=76;++z)for(int y=190;y<=195;++y)
        world.Set({x,y,z},Block::Stone);
    spawn(74.4f,194.8f,75.5f);move({1,0,true},105);
    require(p.x>75.3f&&p.y>=195.99f,"leave lava over a bank");
    spawn(61.5f,201,61.5f);world.recipe.mode=Mode::Creative;
    motion.Update(world,{0,0,true,false,false,true},.02f);move({},5);motion.Update(world,{0,0,true,false,false,true},.02f);
    require(p.flying,"creative double jump toggles flight");move({0,0,true},40);require(p.y>204,"creative ascend");
    world.recipe.mode=Mode::Survival;p=Traveler{};
    std::cout<<"PASS: walking, sprinting, sneak edge, held jumping, sinking, breath, sprint swimming, bank exit, tall wall and creative flight.\n";
}
static void bagTrials(){
    Traveler p;p.belt[1]={Block::Wood,48};p.pack[0]={Block::Wood,25};p.pack[1]={Block::Soil,9};
    require(p.Transfer(9,1)&&p.Slot(1).amount==64&&p.Slot(9).amount==9,"stack cap and remainder");
    require(p.Transfer(10,1)&&p.Slot(1).type==Block::Soil&&p.Slot(10).amount==64,"swap bag to belt");
    require(p.Transfer(1,20)&&!p.Slot(1).amount&&p.Slot(20).amount==9&&p.Count()==82,"empty transfer conserved");
    Traveler split;Stack cursor;
    split.Slot(0)={Block::Stone,9};
    require(split.TakeSlot(0,cursor,true)&&cursor.amount==5&&split.Slot(0).amount==4,"round half up onto cursor");
    require(split.PlaceSlot(1,cursor,1)&&split.PlaceSlot(2,cursor,1)&&cursor.amount==3,"right click takes one per destination");
    split.Slot(1).amount=63;
    require(split.PlaceSlot(1,cursor,3)&&split.Slot(1).amount==64&&cursor.amount==2,"deposit retains overflow");
    require(split.SlotLimit(CraftStart+2,cursor.type)>0&&!split.PlaceSlot(TotalSlots,cursor,1),"personal grid is unlocked and mismatched equipment rejects cursor");
    split.Slot(3)={Block::Wood,8};
    require(!split.PlaceSlot(3,cursor,1)&&split.PlaceSlot(3,cursor,2,true)&&cursor.type==Block::Wood&&cursor.amount==8,"single deposits preserve other items and full clicks swap");
    require(!p.Transfer(20,20)&&!p.Transfer(-1,0)&&p.StorageFor(Block::Wood)==9,"invalid moves and pickup");
}
static void sharedGripTrial(const std::filesystem::path& directory){
    // Run in an isolated game directory so real Blender-authored poses are never touched.
    const auto root=std::filesystem::absolute(directory)/"grip-fixture";
    const auto folder=root/"assets/models/items/held_poses";
    std::filesystem::create_directories(folder);
    std::ofstream(folder/"default.pose")<<"first 0 0 0 0 0 0.70710678 0.70710678\nthird 0 2 0 0 0 0 1\n";
    std::ofstream(folder/"1282.pose")<<"first 1 0 0 0 0 0 1\nthird 0 0 0 0 0 0 1\n";
    std::filesystem::current_path(root);
    const auto axe=ItemGripOffset(1282,true);
    require(axe.active&&Vector3Distance(Vector3Transform({},axe.matrix),{0,1,0})<.0001f,"item adjustment follows shared grip axes");
    const auto future=ItemGripOffset(55000,true);
    require(future.active&&Vector3Distance(Vector3Transform({1,0,0},future.matrix),{0,1,0})<.0001f,"future item inherits shared grip only");
    require(ItemGripOffset(1282,false).matrix.m13==2&&!FirstPersonWristOffset().active,"third-person default independent from first-person wrist");
    std::cout<<"PASS: shared and per-item grip composition, new IDs and independent wrist.\n";
}
static void heldItemTrials(const std::filesystem::path& directory){
    const HeldPoseOffset neutral{MatrixIdentity(),false};
    for(float yaw:{0.f,.8f,PI}){
        const Vector3 across{std::cos(yaw),0,-std::sin(yaw)};
        const Vector3 forward{std::sin(yaw),0,std::cos(yaw)};
        const Vector3 socket{3,2,-4};
        Matrix wrist=MatrixMultiply(MatrixRotateZ(.27f),MatrixRotateY(yaw));
        wrist.m12=socket.x;wrist.m13=socket.y;wrist.m14=socket.z;
        for(auto view:{HeldView::World,HeldView::FirstPerson})for(const auto& tool:Tools){
            Matrix pose=HeldItemPose(tool.id,wrist,yaw,view,neutral);
            const Vector3 handle=tool.id==DragonStaff?Vector3{.476f,.184f,.5f}:Vector3{.5f,.25f,.5f};
            require(Vector3Distance(Vector3Transform(handle,pose),socket)<.0001f,"tool handle passes through palm");
            Matrix adjusted=HeldItemPose(tool.id,wrist,yaw,view,{MatrixRotateX(.55f),true});
            require(Vector3Distance(Vector3Transform(handle,adjusted),socket)<.0001f &&
                    Vector3Distance(Vector3Transform({.5f,1,.5f},adjusted),
                                    Vector3Transform({.5f,1,.5f},pose))>.1f,"authored item rotation pivots at the palm");
            pose.m12=pose.m13=pose.m14=0;
            const bool alongX=tool.kind==ToolKind::Pickaxe||(tool.kind==ToolKind::Axe&&tool.id!=StoneAxe);
            auto edge=Vector3Normalize(Vector3Transform(alongX?Vector3{1,0,0}:Vector3{0,0,1},pose));
            auto shaft=Vector3Normalize(Vector3Transform({0,1,0},pose));
            require(std::abs(Vector3DotProduct(edge,across))<.0001f&&Vector3DotProduct(edge,forward)>.4f,"tool edge faces the swing");
            require(Vector3DotProduct(shaft,forward)>.65f,"handle tilts forward");
        }
        auto bucket=HeldItemPose(WaterBucket(Full),wrist,yaw,HeldView::World,neutral);
        require(Vector3Distance(Vector3Transform({.5f,.90f,.5f},bucket),socket)<.0001f,"pail hangs from top of hoop");
    }
    Traveler inventory;
    for(int id=1;id<=int(LastItem);++id){
        if(!KnownItem(id))continue;
        Block item=Block(id);
        int limit=ToolFor(item)||IsGear(item)||IsWoodBucket(item)?1:64;
        require(inventory.SlotLimit(0,item)==limit&&inventory.SlotLimit(CraftStart,item)==limit&&
                inventory.SlotLimit(OffhandSlot,item)==limit,"catalogue and offhand slot capacity");
        if(limit>1)continue;
        inventory={};
        require(inventory.Store(item,4)==4&&inventory.Slot(3).amount==1,"pickup separates each equipment item");
        require(!inventory.Transfer(0,1)&&inventory.Slot(0).amount==1,"cannot combine occupied equipment slots");
        Stack cursor{item,1};
        require(!inventory.PlaceSlot(1,cursor,1)&&inventory.PlaceSlot(4,cursor,1),"equipment cursor needs free slot");
    }
    VoxelWorld world({"Old equipment",Mode::Creative,81,1,1,TerrainPreset::Superflat});
    world.GenerateRows(Side);
    for(int i=0;i<TotalSlots;++i)world.player.Slot(i)={Block::Stone,64};
    world.player.Slot(0)={StoneAxe,4};
    world.player.Slot(1)={};
    world.drops={{GearItem(Gear::Ring),world.player.x,world.player.y+.3f,world.player.z,0,0,0,.1f,3}};
    auto file=directory/"old-equipment.realm";
    require(world.Save(file)&&world.Restore(file),"old equipment stacks load");
    auto verify=[&](){
        require(world.player.Slot(0).type==StoneAxe&&world.player.Slot(0).amount==1&&
                world.player.Slot(1).type==StoneAxe&&world.player.Slot(1).amount==1,"duplicate fills unused slot");
        int rings=0,axes=0;
        for(const auto& d:world.drops){
            require(d.amount==1,"single item ground entities");
            rings+=d.kind==GearItem(Gear::Ring);axes+=d.kind==StoneAxe;
        }
        require(rings==3&&axes==2,"old ground and backpack quantities conserved");
    };
    verify();
    require(world.Save(file)&&world.Restore(file),"migrated equipment reloads");
    verify();
    world.StepDrops(.9f);
    verify();
    world.player.Slot(0)={};world.player.Slot(1)={};
    world.SubmitChat("test","/give 1282 3");
    verify();
    require(world.player.Transfer(0,OffhandSlot),"equip spare axe in the left hand");
    world.player.Slot(OffhandSlot).wear=7;
    require(world.Save(file)&&world.Restore(file),"offhand and legacy inventory reload together");
    require(world.player.Offhand().type==StoneAxe&&world.player.Offhand().wear==7&&
            world.player.Slot(1).type==StoneAxe,"independent held stacks retain their state");
    std::cout<<"PASS: held tool axes, palm anchors, single equipment slots and save migration.\n";
}
static int chunkSlot(const VoxelWorld& w,int x,int z){
    for(int i=0;i<Grid*Grid;++i){auto o=w.ChunkOrigin(i);if(x>=o.x&&x<o.x+Chunk&&z>=o.z&&z<o.z+Chunk)return i;}
    return -1;
}
static void lightingInvalidationTrials(){
    VoxelWorld w({"Lighting",Mode::Survival,319,1,1,TerrainPreset::Legacy});w.GenerateRows(Side);
    Cell source{76,220,76};int east=chunkSlot(w,80,79),south=chunkSlot(w,79,80);
    require(east>=0&&south>=0,"resident adjacent chunks");
    w.Set({source.x,source.y-1,source.z},Block::Stone);
    for(Block change:{TorchTop,Block::Air}){
        w.dirty.clear();w.waterDirty.clear();w.lightingDirty.clear();
        require(w.Set(source,change),"change torch source");
        require(w.lightingDirty.contains(east)&&w.lightingDirty.contains(south),"torch light invalidates neighbor chunk meshes");
        for(int slot:w.lightingDirty)require(w.dirty.contains(slot),"lighting dirty chunks rebuild their land meshes");
    }
    for(Block kind:{TorchTop,TorchNorth,TorchSouth,TorchEast,TorchWest}){
        Cell p{50+4*(int(kind)-int(TorchTop)),230,70};
        Cell d=AttachmentFor(kind)->towardSupport;
        w.Set({p.x+d.x,p.y+d.y,p.z+d.z},Block::Stone);
        auto drops=w.drops.size();
        require(w.Set(p,kind),"dry torch placement");
        require(w.AddWater({p.x,p.y+1,p.z},Full)==Full,"pour water above torch");
        w.Flow();
        require(w.Get(p.x,p.y,p.z)==Block::Air&&!w.Torches().contains(VoxelWorld::Key(p.x,p.y,p.z)),"flow removes emitter");
        require(w.drops.size()==drops+1&&w.drops.back().kind==TorchItem,"flow drops canonical model exactly once");
        require(!w.Set(p,kind),"cannot relight a flooded cell");
    }
    w.StreamAround(-4,32);
    w.Set({-4,219,32},Block::Stone);
    w.lightingDirty.clear();
    require(w.Set({-4,220,32},TorchTop),"place streamed torch");
    require(w.lightingDirty.contains(chunkSlot(w,1,32)),"relight across coordinate zero");
    auto previous=w.LightRevision();
    w.Set({-1601,219,32},Block::Stone);
    require(w.Set({-1601,220,32},TorchTop),"place distant torch");
    require(w.LightVersion({-100,2})>previous&&w.LightVersion({-97,2})==0,"invalidate nearby cached scenery only");
    std::cout<<"PASS: torch add/remove marks neighboring light chunks.\n";
}
static void attachmentTrials(const std::filesystem::path& folder){
    VoxelWorld w({"Mounts",Mode::Survival,413,1,1,TerrainPreset::Legacy});w.GenerateRows(Side);
    const Cell support{47,218,47};
    require(w.Set(support,Block::Stone),"make a support at a chunk corner");
    for(const auto& mount:Attachments){
        auto d=mount.towardSupport;
        require(MountItem(mount.item,d)==mount.placed,"orient from support face");
        require(w.Set({support.x-d.x,support.y-d.y,support.z-d.z},mount.placed),"place attachment");
    }
    require(MountItem(TorchItem,{0,1,0})==Block::Air,"underside rejects torch");
    require(!w.Set({57,220,57},TorchTop),"floating placement rejected");
    require(w.Set({49,218,47},Block::Stone)&&w.Set({49,219,47},TorchTop),"independent attachment");
    require(w.Set(support,Block::Wood)&&w.drops.empty(),"solid replacement preserves mounts");
    const auto file=folder/"mounts.realm";
    require(w.Save(file)&&w.Restore(file),"restore attached items");
    const auto legacy=folder/"legacy-mounts.realm";
    {
        std::ifstream input(file);
        std::ofstream output(legacy);
        std::string line;
        auto key=std::to_string(VoxelWorld::Key(support.x,support.y,support.z));
        while(std::getline(input,line))output<<(line==key+" "+std::to_string(int(Block::Wood))?key+" 0":line)<<'\n';
    }
    VoxelWorld repaired({});
    require(repaired.Restore(legacy)&&repaired.Torches().size()==1&&repaired.drops.size()==Attachments.size(),"repair legacy floating mounts");
    require(w.Set(support,Block::Air)&&w.drops.size()==Attachments.size(),"one item per detached mount");
    for(const auto& mount:Attachments){
        auto d=mount.towardSupport;Cell cell{support.x-d.x,support.y-d.y,support.z-d.z};
        require(w.Get(cell.x,cell.y,cell.z)==Block::Air,"detached mount removed");
        require(std::count_if(w.drops.begin(),w.drops.end(),[&](const auto& drop){
            return drop.kind==mount.item&&int(drop.x)==cell.x&&int(drop.y)==cell.y&&int(drop.z)==cell.z;
        })==1,"canonical item drops at its attachment");
    }
    require(!w.Set(support,Block::Air)&&w.Torches().size()==1,"repeat break and unrelated mount");
    require(w.AddWater({48,218,47},Full)==Full&&w.drops.size()==Attachments.size(),"water after detachment does not drop again");
    require(w.Save(file)&&w.Restore(file)&&w.drops.size()==Attachments.size(),"restore drops once");
    std::cout<<"PASS: mounted items detach once from their own support across chunk borders.\n";
}
static void equipmentTrials(VoxelWorld& garden,const std::filesystem::path& dir){
    std::set<Block> species;
    for(int x=0;x<Side;++x)for(int z=0;z<Side;++z){
        auto b=garden.Get(x,garden.At(x,z).height+1,z);if(IsPlant(b))species.insert(b);
    }
    require(species.size()>=6,"legacy meadow, woodland and highland support several wild species");
    for(int x=0;x<Side;++x)for(int z=0;z<Side;++z){
        int y=garden.At(x,z).height+1;auto plant=garden.Get(x,y,z);
        if(IsPlant(plant))require(PlantSubstrate(plant,garden.Get(x,y-1,z),garden.Water(x,y,z)>0),"wild plant substrate");
        if(plant==Block::Wood)require(garden.Get(x,y-1,z)==Block::Grass||garden.Get(x,y-1,z)==Block::Soil,"wild tree substrate");
    }
    Traveler p;
    for(auto& recipe:CraftRecipes()){
        p={};
        if(recipe.width>2)continue;
        for(int i=0;i<4;++i)if(recipe.ingredients[i]!=Block::Air)
            p.belt[i]={recipe.ingredients[i],ToolFor(recipe.ingredients[i])?1:recipe.Need(i)+1};
        for(int i=0;i<4;++i)if(p.belt[i].amount)require(p.Transfer(i,CraftStart+i),"ingredient transfer");
        int selected=int(&recipe-CraftRecipes().data());
        require(p.BeginCraft(selected)&&!p.BeginCraft()&&p.craftRemaining==recipe.seconds,"single timed recipe");
        require(!p.Transfer(CraftOutput,0),"unfinished output cannot be taken");
        for(int i=0;i<4;++i)if(recipe.ingredients[i]!=Block::Air){
            require(p.Slot(CraftStart+i).amount==1,"recipe consumes the specified amount");
            if(ToolFor(recipe.ingredients[i]))require(p.Slot(CraftStart+i).wear==1,"craft tool remains with wear");
        }
        p.craftRemaining=0;
        require(p.Transfer(CraftOutput,1)&&p.Slot(1).type==recipe.result&&p.Slot(1).amount==recipe.amount,"take correct completed output");
    }
    p.fittings[WornCount-1]={GearItem(Gear::FieldPack),1};
    p.craftRemaining=1.25f;p.Slot(CraftOutput)={GearItem(Gear::Ring),1};
    std::swap(garden.player,p);
    auto file=dir/"field-pack.realm";require(garden.Save(file),"save equipped field pack");
    std::swap(garden.player,p);
    VoxelWorld restored({});require(restored.Restore(file),"restore equipped field pack");
    require(restored.player.ExpandedBench()&&restored.player.craftRemaining==1.25f&&restored.player.Slot(CraftOutput).type==GearItem(Gear::Ring),"persist crafting and equipment");
    require(!restored.Set({81,200,100},GearItem(Gear::Ring)),"jewelry cannot be placed as terrain");
    std::cout<<"PASS: "<<species.size()<<" wild plant species, all recipes, gear compatibility, expansion and saved craft.\n";
}
static void blockShapeTrials(const std::filesystem::path& directory){
    std::filesystem::create_directories(directory);
    VoxelWorld w({"Shapes",Mode::Survival,1025,1,1,TerrainPreset::Superflat});w.GenerateRows(Side);
    Cell hit{32,80,31};Block flat=SlabFor(Block::Stone),vertical=SlabState(flat,SlabForm::West);
    constexpr Cell outward[]={{0,1,0},{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
    for(int kind=0;kind<SlabKinds;++kind)for(int side=0;side<6;++side){
        Block half=SlabState(BottomSlab(kind),SlabForm(side)),item=InventoryItem(half);
        w.Set(hit,half);
        Cell n=outward[side],other{hit.x+n.x,hit.y+n.y,hit.z+n.z};
        auto joined=w.PlanSlab(item,hit,other,other,.5f,.5f,.5f);
        require(joined&&joined->cell==hit&&joined->previous==half&&PairedSlab(joined->state)&&
            BuildingMaterial(joined->state)==SlabBase(half)&&KnownBlock(int(joined->state)),"merge complementary halves in the picked cell");
        require(w.Set(hit,joined->state),"place slab pair");
        w.DropMined(hit,joined->state,StonePickaxe);
        require(w.drops.back().amount==2&&w.drops.back().kind==item,"drop two original slabs for every material and axis");
    }
    w.Set(hit,flat);
    require(w.PlanSlab(vertical,hit,{32,81,31},{32,81,31},.95f,.5f,.5f)->state==SlabState(flat,SlabForm::East),"top click near east edge places upright slab");
    require(w.PlanSlab(flat,hit,{32,79,31},{32,79,31},.5f,0,.5f)->state==SlabState(flat,SlabForm::Top),"ceiling click places upper slab");
    Cell neighbor{33,80,31};
    w.Set(neighbor,SlabState(vertical,SlabForm::East));
    auto merge=w.PlanSlab(vertical,hit,neighbor,neighbor,1,.5f,.5f);
    require(merge&&merge->cell==neighbor&&PairedSlab(merge->state),"merge free half from neighboring support");
    require(!w.PlanSlab(SlabState(SandSlab,SlabForm::West),hit,neighbor,neighbor,1,.5f,.5f)&&
            !w.PlanSlab(flat,hit,neighbor,neighbor,1,.5f,.5f),"different materials and axes do not merge");
    w.Set(hit,SlabState(flat,SlabForm::HorizontalPair));w.Set(neighbor,merge->state);
    require(w.Save(directory/"slabs.realm"),"save slab pairs");
    VoxelWorld copy({});require(copy.Restore(directory/"slabs.realm")&&
        copy.Get(32,80,31)==SlabState(flat,SlabForm::HorizontalPair)&&copy.Get(33,80,31)==merge->state,"restore both pair types");

    for(int x=15;x<=22;++x)w.Set({x,79,16},Block::Stone);
    w.Set({17,80,16},StoneFragments);w.Set({19,80,16},TimberJoint(true,5));
    const auto pile=ModelBoxes(StoneFragments,FragmentForm(w.recipe.seed,{17,80,16}));
    const auto rock=pile.front();
    require(PlayerMotion::ClearBody(w,17.99f,80.001f,16.92f,.04f,.4f)&&
        !PlayerMotion::ClearBody(w,17+(rock.x0+rock.x1)*.5f,80+rock.y1*.5f,16+(rock.z0+rock.z1)*.5f,.01f,.4f),"stone pile occupies only its rocks");
    require(PlayerMotion::ClearBody(w,19.5f,80.1f,16.91f,.08f,1.f),"walk beside the root");
    auto& p=w.player;p.x=16.35f;p.z=16.5f;p.y=80;p.yaw=1.5707963f;
    PlayerMotion motion;bool onRock=false,onRoot=false;
    for(int i=0;i<90;++i){
        motion.Update(w,{1},1.f/60);
        if(p.x>17&&p.x<17.8f&&p.y>80.04f&&p.y<80.5f)onRock=true;
        if(p.x>19&&p.x<19.8f&&std::abs(p.y-80.5025f)<.005f)onRoot=true;
    }
    require(onRock&&onRoot&&p.x>20,"step across fragments and roots without jumping");
    w.Set({22,80,16},vertical);
    require(PlayerMotion::ClearBody(w,22.80f,80.1f,16.5f,.12f,.6f)&&
        !PlayerMotion::ClearBody(w,22.25f,80.1f,16.5f,.12f,.6f),"upright half leaves a walkable space");
    std::cout<<"PASS: individual model collision, automatic stepping and both slab orientations across all materials.\n";
}
static void workshopExperienceTrials(const std::filesystem::path& directory){
    VoxelWorld w({"Workshop XP",Mode::Survival,1025,1,1,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    Cell a{70,40,70};auto& p=w.player;
    for(int x=70;x<=71;++x)w.Set({x,39,70},Block::Stone);
    for(auto station:{EarthenKiln,SteelFurnace,StoneAnvil}){
        p.x=68;p.z=70;p.y=40;p.belt[0]={SmithingHammer,1};p.selected=0;
        require(w.PlaceBench(a,0,station)&&w.OpenBench(a),"place experience test station");
        bool forge=station==StoneAnvil;
        int awards=0,eligible=0;
        for(int batch=0;batch<32;++batch){
            require(w.OpenBench(a),"reopen station");
            auto g=p.station;g->slots.back()={};w.experienceOrbs.clear();
            bool ruined=forge&&batch%5==0;
            if(forge){
                p.x=70.65f;p.y=40;p.z=71.18f;
                g->slots[0]={ForgePlan,1};g->slots[1]={IronIngot,1};
                require(p.BeginForge(),"start experience test blank");p.station.reset();
                for(int hit=0;hit<5;++hit){
                    g->phase=ruined?0:g->Zone();require(p.SwingForge(),"strike experience test blank");
                    for(int j=0;j<4;++j)w.StepCraft(.15f);
                    if(hit<4)require(w.experienceOrbs.empty(),"partial forging never awards XP");
                }
            }else{
                g->door=1;g->slots[0]={RawMineral(0),1};g->slots[g->InputCount()]={RawMineral(CoalIndex),1};
                require(g->Fire(),"start experience test smelt");p.station.reset();
                w.StepCraft(.15f);require(w.experienceOrbs.empty(),"no XP on ignition");
                g->remaining=.1f;
                if(batch==0){
                    auto path=directory/"kiln-xp.realm";
                    require(w.Save(path)&&w.Restore(path)&&w.OpenBench(a),"restore nearly finished kiln");
                    g=p.station;p.station.reset();
                }
                w.StepCraft(.15f);
            }
            auto drops=w.experienceOrbs.size();
            require(drops<=1&&(!ruined||drops==0),"one chance at a successful batch and none for ruined work");
            if(!ruined)++eligible;
            awards+=int(drops);
            if(drops){
                auto orb=w.experienceOrbs.front();
                require(orb.value>=(forge?2:1)&&orb.value<=(forge?5:3),"workshop XP range");
                if(awards==1){
                    auto path=directory/"earned-xp.realm";
                    require(w.Save(path)&&w.Restore(path)&&w.experienceOrbs.size()==1,"completed batch and orb survive reload");
                    p.x=orb.x;p.y=orb.y-p.Height()*.48f;p.z=orb.z;
                    int xp=p.experience;w.StepExperience(.05f);
                    require(w.experienceOrbs.empty()&&p.experience==xp+orb.value,"collect the shared mob XP orb");
                    drops=0;
                }
            }
            w.StepCraft(.15f);require(w.experienceOrbs.size()==drops,"finished output never repeats its XP roll");
        }
        require(awards>0&&awards<eligible,"both successful and unsuccessful workshop XP rolls");
        require(w.Set(a,Block::Air),"remove experience test station");
    }
}
static void workshopTrials(const std::filesystem::path& directory){
    std::filesystem::create_directories(directory);
    workshopExperienceTrials(directory);
    VoxelWorld w({"Workshop",Mode::Survival,1025,1,1,TerrainPreset::Superflat});w.GenerateRows(Side);
    Cell a{95,40,95};auto& p=w.player;
    for(int i=0;i<3;++i)w.Set({a.x+(i&1),39,a.z+(i>>1)},Block::Stone);
    require(!w.PlaceBench(a,1),"four supported cells required");
    w.Set({96,39,96},Block::Stone);
    w.Set({96,41,96},Block::Stone);require(!w.CanPlaceBench(a),"clearance includes shelf");
    w.Set({96,41,96},Block::Air);
    auto oldX=p.x,oldY=p.y,oldZ=p.z;p.x=95.5f;p.y=40;p.z=95.5f;
    require(!w.CanPlaceBench(a),"invalid hologram when player occupies bench");
    p.x=oldX;p.y=oldY;p.z=oldZ;
    require(w.PlaceBench(a,1)&&!w.CanPlaceBench(a),"place once across four chunks");
    for(int n=0;n<8;++n){
        Cell c{95+(n&1),40+(n>>2),95+((n>>1)&1)};
        require(BenchAnchor(c,w.Get(c.x,c.y,c.z))==a&&w.OpenBench(c),"every occupied cell opens same bench");
    }
    int start=p.GridStart(),stride=p.GridWidth(),offset=(stride-2)*(stride+1);
    p.Slot(start+offset)={ForestPiece(TreeSpecies::Fir,0),1};
    p.Slot(start+offset+1)={ForestPiece(TreeSpecies::Cherry,0),1};
    p.Slot(start+offset+stride)={BoundStick,3};p.Slot(start+offset+stride+1)={StoneNail,1};
    require(!p.BeginCraft(),"bench needs four bound sticks in one cell");
    p.Slot(start+offset+stride).amount=4;
    std::swap(p.Slot(start+offset+stride),p.Slot(start+offset+stride+1));
    require(!p.BeginCraft(),"shaped recipe rejects reversed lower inputs");
    std::swap(p.Slot(start+offset+stride),p.Slot(start+offset+stride+1));
    require(p.BeginCraft()&&p.CraftTime()==18&&!p.Transfer(BenchOutput,0),"timed station job across bottom right grid");
    auto file=directory/"bench.realm";
    require(w.Save(file)&&w.Restore(file)&&w.OpenBench(a),"restore placed bench");
    require(p.station->duration==18&&p.station->remaining==18&&p.station->anchor==a&&p.station->facing==1&&p.station->consumed.size()==4,"restore timed job and reserved ingredients");
    for(int i=0;i<130;++i)w.StepCraft(.15f);
    require(p.Transfer(BenchOutput,0)&&p.Slot(0).type==WoodBench,"finished station output quick transfer");
    p.Slot(BenchStart)={ForestPiece(TreeSpecies::Elder,0),1};p.Slot(BenchStart+1)={IronAxe,1};
    require(p.BeginCraft()&&p.Slot(BenchStart+1).wear==1,"axe is reusable and any whole log can be peeled");
    size_t drops=w.drops.size();
    require(w.Set({96,39,96},Block::Air)&&!p.station&&w.drops.size()==drops+3,"removing support returns input, tool and one bench");
    for(int n=0;n<8;++n)require(w.Get(95+(n&1),40+(n>>2),95+((n>>1)&1))==Block::Air,"all markers removed");
    w.Set({87,39,95},Block::Stone);w.Set({87,40,95},StoneFragments);
    auto ground=w.FootSupport(87.98f,40.2f,95.98f);
    const auto fragment=ModelBoxes(StoneFragments,FragmentForm(w.recipe.seed,{87,40,95})).front();
    auto pebble=w.FootSupport(87+(fragment.x0+fragment.x1)*.5f,40.2f,95+(fragment.z0+fragment.z1)*.5f);
    require(ground&&pebble&&*ground==40.f&&*pebble>40.f,"feet sample the rock and clear ground within one cell");
    require(w.PlaceBench(a,3,EarthenKiln)&&w.OpenBench({a.x,a.y+1,a.z}),"upper kiln cell opens station");
    require(p.station->kiln&&p.station->facing==3&&!p.station->Visible(6),"kiln slot geometry");
    Stack ore{RawMineral(0),4},fuel{RawMineral(CoalIndex),1};
    require(!p.PlaceSlot(BenchStart+4,ore,1)&&!p.PlaceSlot(BenchStart+6,ore,1),"kiln rejects misplaced ore");
    require(p.PlaceSlot(BenchStart+1,ore,4)&&!p.BeginCraft(),"cannot fire without fuel");
    require(p.PlaceSlot(BenchStart+5,fuel,1)&&p.BeginCraft(),"ignite copper batch");
    p.station.reset();
    for(int i=0;i<20;++i)w.StepCraft(.15f);
    require(w.Save(file)&&w.Restore(file)&&w.OpenBench(a)&&p.station->kiln&&p.station->Heat()>200,"kiln continues and restores heat");
    require(!p.Transfer(BenchOutput,1)&&!p.BeginCraft(),"protect unfinished output and fuel");
    for(int i=0;i<150;++i)w.StepCraft(.15f);
    require(p.Transfer(BenchOutput,1)&&p.Slot(1).type==CopperIngot&&p.Slot(1).amount==4,"finished copper batch transfers once");
    require(w.Set({a.x,a.y+1,a.z},Block::Air)&&!p.station&&w.Get(a.x,a.y,a.z)==Block::Air,"breaking chimney removes kiln");
    require(SolidHeight(Block(int(EarthenKiln)+1))==1.f,"earthen kiln fills two vertical cells");
    w.Set({96,39,96},Block::Stone);
    require(w.PlaceBench(a,0)&&w.OpenBench(a),"open woodbench for furnace recipe");
    const Block metals[]={SteelPlate,SteelPlate,SteelPlate,SteelPlate,SteelPlate,IronIngot,IronIngot,SteelPlate,Cobblestone,Cobblestone,Cobblestone,Cobblestone};
    const int counts[]={4,12,12,4,4,9,9,4,1,2,2,1};
    for(int i=0;i<12;++i)p.Slot(BenchStart+8+i/4*6+i%4)={metals[i],counts[i]};
    --p.Slot(BenchStart+9).amount;
    require(!p.BeginCraft(),"steel furnace rejects an underfilled center plate stack");
    ++p.Slot(BenchStart+9).amount;
    require(p.BeginCraft()&&p.Slot(BenchOutput).type==SteelFurnace,"translated 4 by 3 furnace recipe");
    require(w.Set(a,Block::Air)&&w.PlaceBench(a,2,SteelFurnace),"replace woodbench with steel furnace");
    require(w.Save(file)&&w.Restore(file)&&w.Workbenches().size()==1,"closed unused furnace persists");
    require(w.OpenBench({a.x,a.y+1,a.z})&&p.station->steel&&p.station->facing==2,"open steel furnace at chimney");
    Stack iron{RawMineral(1),3},coal{RawMineral(CoalIndex),1};
    require(!p.PlaceSlot(BenchStart+5,iron,3),"closed furnace blocks insertion");
    w.StepCraft(.15f);
    require(p.station->door>0&&!p.station->Accessible(),"opening door blocks early placement");
    for(int i=0;i<4;++i)w.StepCraft(.15f);
    require(p.station->Visible(7)&&!p.station->Visible(8)&&!p.PlaceSlot(BenchStart+6,iron,1),"six raw and two fuel slots");
    require(p.PlaceSlot(BenchStart+5,iron,3)&&p.PlaceSlot(BenchStart+7,coal,1)&&p.BeginCraft(),"last slots accept ore and fuel");
    auto steel=p.station;p.station.reset();w.StepCraft(.1f);
    require(steel->door>0&&steel->door<1,"door animates closed while firing");
    require(w.Save(file)&&w.Restore(file)&&w.OpenBench(a)&&!p.CanRemove(BenchOutput),"hot closed furnace restores");
    for(int i=0;i<145;++i)w.StepCraft(.15f);
    require(p.Transfer(BenchOutput,2)&&p.Slot(2).type==IronIngot&&p.Slot(2).amount==3,"iron smelts in sixth input slot");
    require(w.Set(a,Block::Air)&&!p.station,"remove steel furnace");
    require(w.PlaceBench(a,0,StoneAnvil)&&w.OpenBench({a.x+1,a.y,a.z}),"open either half of stone anvil");
    auto g=p.station;
    g->slots[0]={ForgePlan,1};g->slots[5]={IronIngot,3};
    require(!p.BeginForge(),"hammer required before reserving metal");
    p.Slot(15)={SmithingHammer,1};p.x=a.x+.65f;p.y=float(a.y);p.z=a.z+3.f;
    require(!p.BeginForge()&&!p.forging&&g->slots[5].amount==3&&p.Slot(15).type==SmithingHammer,"cannot lock or consume stock beyond hammer reach");
    p.z=a.z+1.18f;
    require(p.BeginForge()&&g->slots[5].amount==2&&g->slots[0].amount==1,"equip hammer and reserve one ingot");
    p.station.reset();
    {
        PlayerMotion motion;
        auto feet=std::array{p.x,p.y,p.z};
        const bool flying=p.flying;
        for(int i=0;i<12;++i)motion.Update(w,{1,1,true,true,true,true,true},.025f);
        require(feet==std::array{p.x,p.y,p.z}&&p.flying==flying&&motion.speed==0,"forging pins feet and ignores jump, sprint and strafe");
    }
    auto strike=[&](bool success){
        g->phase=success?g->Zone():0.f;
        require(p.SwingForge()&&!p.SwingForge(),"one swing before contact");
        w.StepCraft(.1f);require(g->pendingHit,"windup precedes contact");
        for(int i=0;i<4;++i)w.StepCraft(.1f);
    };
    float firstWindow=g->Window();strike(true);
    require(g->hits==1&&g->Window()<firstWindow&&p.belt[p.selected].wear==1,"contact, hammer wear and narrowing target");
    require(w.Save(file)&&w.Restore(file)&&w.OpenBench(a)&&p.BeginForge(),"resume reserved work from save");
    g=p.forging;p.station.reset();
    for(int i=0;i<4;++i)strike(true);
    require(g->slots.back().type==ForgedItem(0,2)&&g->slots[5].amount==2,"five precise strikes produce masterwork");
    require(w.OpenBench(a)&&p.Transfer(BenchOutput,4)&&ForgeGrade(p.Slot(4).type)==2,"quality survives collecting output");
    require(p.BeginForge(),"start next blank");p.station.reset();
    for(int i=0;i<5;++i)strike(i==0);
    require(g->slots.back().type==ForgedItem(0,0),"poor output carries a distinct quality");
    require(w.OpenBench(a)&&p.Transfer(BenchOutput,5)&&p.BeginForge(),"collect poor plate");
    p.station.reset();for(int i=0;i<5;++i)strike(false);
    require(!g->slots.back().amount&&g->consumed.empty()&&g->hits==5,"entirely missed blank breaks");
    require(w.OpenBench(a),"prepare steel batch");g->slots[1]={IronIngot,1};g->slots[2]={RawMineral(CoalIndex),1};
    require(p.BeginForge()&&g->Blows()==7,"steel has its own shaping time");
    auto beforeRemoval=w.drops.size();
    require(w.Set({a.x+1,a.y,a.z},Block::Air)&&!p.station&&!p.forging&&w.drops.size()==beforeRemoval+3,"refund reserved inputs on removal");
    p.x=oldX;p.y=oldY;p.z=oldZ;
    require(w.PlaceBench(a,1,StoneAnvil)&&w.OpenBench({a.x,a.y,a.z+1}),"rotated anvil occupies both depth cells");
    g=p.station;p.x=a.x+1.22f;p.y=float(a.y);p.z=a.z+.72f;
    g->slots[0]={ForgePlan,1};g->slots[3]={IronIngot,1};g->slots[9]={RawMineral(CoalIndex),2};
    require(p.BeginForge(),"reserve steel from rotated anvil");p.station.reset();
    for(int i=0;i<7;++i)strike(i<4);
    require(g->slots.back().type==ForgedItem(1,1)&&g->slots[9].amount==1,"steel recipe and intermediate grade");
    require(w.OpenBench(a)&&p.Transfer(BenchOutput,6),"collect forged steel");
    g->slots[9]={CutStick,1};g->slots[1]={IronIngot,2};
    require(p.BeginForge()&&g->Blows()==9,"hammer blank needs nine blows");p.station.reset();
    for(int i=0;i<9;++i)strike(i==0);
    auto tool=g->slots.back();
    require(tool.type==ForgedItem(2,0)&&tool.wear>0&&ToolFor(tool.type)!=nullptr,"worn low-quality hammer is a usable tool");
    require(Durability(ForgedItem(2,2))>Durability(tool.type)&&w.Set(a,Block::Air),"forged hammer quality changes lifespan");
    p.Slot(CraftStart)={GrassFiber,4};require(!p.BeginCraft(),"cord needs two occupied cells");
    p.Slot(CraftStart).amount=2;p.Slot(CraftStart+1)={GrassFiber,2};
    require(p.BeginCraft()&&p.Slot(CraftOutput).type==GrassCord,"four fibers make one cord");
    int rubble=0;
    for(int i=0;i<128;++i){w.DropMined({i,11,4},Block::Stone,WoodPickaxe);rubble+=w.drops.back().kind==StoneFragments;}
    require(rubble>64&&rubble<128,"rubble is more common than stone");
    w.DropMined(a,Block::MeadowGrass,Block::Air);require(w.drops.back().kind!=GrassFiber,"short grass does not drop fiber");
    w.DropMined(a,PlantBlock(6),Block::Air);require(w.drops.back().kind==GrassFiber,"tall grass drops fiber");
    Cell natural{};
    int surfaceCount=0;
    for(int x=0;x<96;++x)for(int z=0;z<96;++z){
        int y=w.At(x,z).height+1;
        if(w.Get(x,y,z)==StoneFragments){natural={x,y,z};++surfaceCount;}
    }
    require(surfaceCount>0&&surfaceCount<65,"sparse surface pebble distribution");
    p.x=natural.x+.5f;p.z=natural.z+.5f;
    for(int i=0;i<280;++i)w.Flow();
    Cell soil{natural.x,natural.y-1,natural.z};
    require(w.Get(soil.x,soil.y,soil.z)==Block::Grass,"nearby rocks preserve sod");
    require(w.Set(soil,Block::Soil)&&w.Get(natural.x,natural.y,natural.z)==StoneFragments,"natural pile survives soil edit");
    auto rocksFile=directory/"natural-fragments.realm";
    require(w.Save(rocksFile)&&w.Restore(rocksFile)&&w.Get(natural.x,natural.y,natural.z)==StoneFragments,"natural pile survives reload");
    require(w.Set(natural,Block::Air)&&w.Get(natural.x,natural.y,natural.z)==Block::Air,"mined pile stays removed");
    Cell tallBed{18,42,18},tall{18,43,18};
    w.Set(tallBed,Block::Grass);w.Set(tall,PlantBlock(12));
    auto dropsBefore=w.drops.size();
    require(w.Set(tallBed,Block::Air)&&w.Get(tall.x,tall.y,tall.z)==Block::Air&&
        w.drops.size()==dropsBefore+1&&w.drops.back().kind==GrassFiber,"uprooting tall grass drops fibers once");
    VoxelWorld caves({"Workshop caves",Mode::Creative,137,1,1,TerrainPreset::Legacy});caves.GenerateRows(Side);
    bool underground=false;
    for(int x=1;x<115&&!underground;++x)for(int z=1;z<115&&!underground;++z)
        for(auto span:caves.CavesAt(x,z))underground|=caves.Get(x,span.bottom,z)==StoneFragments;
    require(underground,"cave-floor pebble piles generated");
    bool uprooted=false;
    for(int x=0;x<Side&&!uprooted;++x)for(int z=0;z<Side&&!uprooted;++z){
        const int ground=caves.At(x,z).height;
        if(!TallGrass(caves.Get(x,ground+1,z)))continue;
        const auto before=caves.drops.size();
        require(caves.Set({x,ground,z},Block::Air)&&caves.Get(x,ground+1,z)==Block::Air&&
            caves.drops.size()==before+1&&caves.drops.back().kind==GrassFiber,"natural tall grass drops when its soil is dug");
        uprooted=true;
    }
    require(uprooted,"fixture contains naturally generated tall grass");
    require(!CoversGrass(StoneFragments)&&!CoversGrass(SlabFor(Block::Stone))&&
        !CoversGrass(TimberJoint(true,5))&&CoversGrass(Block::Stone)&&
        CoversGrass(SlabState(SlabFor(Block::Stone),SlabForm::HorizontalPair)),"only full blocks smother grass");
    std::cout<<"PASS: crafting quantities, reusable tools, 2x2 footprint, station storage, mining, grass and cave rubble.\n";
}
static void miningTrials(const std::filesystem::path& directory){
    VoxelWorld w({"Mining",Mode::Survival,913,1,1,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    Cell source{43,40,43},empty{44,40,43},floor{44,39,43};
    require(!CanMine(Block::Wood,Block::Air)&&CanMine(Block::Wood,WoodAxe)&&!CanMine(Block::RootE,IronPickaxe),"timber requires an axe");
    require(!CanMine(Block::Stone,WoodPickaxe)&&CanMine(Block::Stone,StonePickaxe)&&CanMine(MineralBlock(1),IronPickaxe),"stone tool tier");
    require(CanMine(Block::Sand,Block::Air)&&MiningSeconds(Block::Sand,WoodShovel)*3<MiningSeconds(Block::Sand,WoodAxe),"sand can be dug slowly by hand");
    Cell stones{46,40,44};w.Set({46,39,44},Block::Stone);
    require(w.Set(stones,StoneFragments)&&!CanMine(StoneFragments,IronPickaxe)&&w.GatherFragments(stones)&&!w.GatherFragments(stones)&&w.drops.back().kind==StoneFragments,"one gather creates one physical drop");
    Traveler starter;
    starter.Slot(CraftStart)={StoneFragments,1};starter.Slot(CraftStart+1)={StoneFragments,1};starter.Slot(CraftStart+2)={StickItem,1};
    auto crafts=[&](Block goal){int id=starter.MatchingRecipe();return id>=0&&CraftRecipes()[id].result==goal;};
    require(crafts(StonePickaxe),"gathered fragments and a stick craft the first pickaxe");
    starter.Slot(CraftStart).amount=2;starter.Slot(CraftStart+1)={};starter.Slot(CraftStart+3)={GrassCord,1};
    require(crafts(StoneAxe),"the starter axe fits the personal grid");
    auto habitat=[](int x,int){return x<0?Habitat::Forest:Habitat::Desert;};
    auto green=BlendedVegetation(-4,0,false,habitat),transitionTint=BlendedVegetation(-2,0,false,habitat),dry=BlendedVegetation(0,0,false,habitat);
    require(green[0]<transitionTint[0]&&transitionTint[0]<dry[0],"intermediate biome colors across a negative chunk boundary");
    auto& hand=w.player.belt[0];
    w.player.selected=0;hand={WoodBucket,1};
    require(w.AddWater(source,9)==9&&w.UseWoodBucket(source,empty)&&hand.type==WaterBucket(9)&&!w.Water(43,40,43),"scoop partial flowing cell");
    require(w.Set(floor,Block::Stone)&&w.UseWoodBucket(floor,empty)&&hand.type==WoodBucket&&w.Water(44,40,43)==9,"pour exact bucket volume");
    require(w.AddLava(source,Full)==Full&&!w.UseWoodBucket(source,empty)&&hand.type==WoodBucket,"wood rejects lava");
    for(int i=0;i<TotalSlots;++i)w.player.Slot(i)={Block::Soil,64};
    hand={WoodBucket,2};
    require(!w.UseWoodBucket(empty,source)&&w.Water(44,40,43)==9&&hand.amount==2,"full inventory does not consume fluid or stacked buckets");
    w.player.belt[1]={};
    require(w.UseWoodBucket(empty,source)&&hand.amount==1&&w.player.belt[1].type==WaterBucket(9),"stacked empty buckets produce exactly one filled item");
    std::array<int,MineralCount> counts{};int boundary=0;
    require(MiningSeconds(Block::Wood,IronAxe)<MiningSeconds(Block::Wood,StoneAxe)&&MiningSeconds(Block::Wood,StoneAxe)<MiningSeconds(Block::Wood,WoodAxe)&&MiningSeconds(Block::Wood,WoodAxe)<MiningSeconds(Block::Wood,IronPickaxe),"axe tiers only accelerate timber");
    require(MiningSeconds(Block::Sand,IronShovel)<MiningSeconds(Block::Sand,StoneShovel)&&MiningSeconds(Block::Sand,WoodShovel)<MiningSeconds(Block::Sand,IronAxe),"shovels accelerate loose terrain");
    require(MiningSeconds(MineralBlock(CoalIndex),IronPickaxe)<MiningSeconds(MineralBlock(CoalIndex),StonePickaxe)&&!MineralRadiance(MineralBlock(CoalIndex)),"coal responds to pick tiers and does not glow");
    for(auto& tool:Tools)require(KnownItem(int(tool.id))&&!KnownBlock(int(tool.id))&&ChipIndex(tool.id)<0,"tools retain independent save IDs");
    for(int x=-64;x<64;++x)for(int z=-32;z<48;++z)for(int y=-64;y<42;++y){
        auto sample=[&](int wx){return VeinMaterial(wx,y,z,52-y,93041,Block::Deep);};
        Block b=sample(x);
        if(int i=MineralIndex(b);i>=0){
            ++counts[i];require(52-y>=Minerals[i].minDepth,"mineral depth band");
            if(x%16==0&&sample(x-1)==b)++boundary;
        }
    }
    require(boundary>0,"veins continue across chunk faces");
    for(int i=0;i<MineralCount;++i){
        Block ore=MineralBlock(i);
        require(counts[i]>0&&KnownBlock(int(ore))&&!IsStair(ore)&&KnownItem(int(MineralChip(i)))&&!KnownBlock(int(RawMineral(i))),"each mineral generated with distinct item IDs");
        require(MiningSeconds(ore,Block::Air,80)>MiningSeconds(ore,WoodPickaxe,80)&&MiningSeconds(ore,WoodPickaxe,80)>MiningSeconds(ore,StonePickaxe,80)&&MiningSeconds(ore,WoodPickaxe,80)>MiningSeconds(ore,WoodPickaxe,20),"depth and tools change mining time");
        for(int x=0;x<20;++x){
            w.DropMined({x,41,43},ore,WoodPickaxe);
            Block drop=w.drops.back().kind;
            require(drop==RawMineral(i)||drop==MineralChip(i),"drop matches mined mineral");
        }
    }
    const VoxelWorld::ChunkPos chart{-3,7},legacy{2,-5};
    w.ChartChunk(chart);w.ChartChunk(legacy);
    auto& tile=w.chartTiles[chart];tile.revision=w.SurveyStamp(0,chart);tile.day=3;
    for(size_t i=0;i<tile.rgb.size();++i)tile.rgb[i]=static_cast<unsigned char>(i);
    auto file=directory/"mine.realm";
    require(w.Set(empty,MineralBlock(7))&&w.Save(file),"save ore block, ore items and partial bucket");
    VoxelWorld restored({});
    require(restored.Restore(file)&&restored.Get(44,40,43)==MineralBlock(7)&&restored.player.belt[1].type==WaterBucket(9)&&restored.drops.size()==w.drops.size(),"restore mining items and partial water");
    require(restored.chartTiles.at(chart).rgb==tile.rgb&&restored.chartTiles.at(chart).day==3&&
            restored.chartTiles.at(chart).revision==restored.SurveyStamp(0,chart)&&!restored.unpainted.contains(chart)&&restored.unpainted.contains(legacy),
            "saved RGB survives reopening and old coordinate-only entries can be painted");

    for(int i=0;i<MineralCount;++i){
        require(MineralIndex(MineralBlock(i))==i&&RawIndex(RawMineral(i))==i&&ChipIndex(MineralChip(i))==i,"mineral item IDs round trip");
        require(KnownItem(int(RawMineral(i)))&&KnownItem(int(MineralChip(i)))&&!KnownBlock(int(MineralChip(i))),"inventory materials cannot be placed as terrain");
    }
    for(int id=int(Sandstone);id<=int(RiverClay);++id){
        Block ground=Block(id),slab=SlabFor(ground);
        require(KnownBlock(id)&&MineralIndex(ground)<0&&IsGroundSlab(slab)&&SlabBase(slab)==ground,"natural terrain IDs and slabs");
        if(ground==RiverClay)continue;
        Block stair=StairItem(FirstGroundStairMaterial+id-int(Sandstone));
        require(IsStair(stair)&&BuildingMaterial(StairState(stair,3,true,StairShape::OuterRight))==ground,"rock stair shapes keep their material");
    }
    std::set<Block> strata;
    for(int y=-160;y<0;++y)strata.insert(VeinMaterial(38,y,53,48-y,93041,Block::Deep));
    for(Block band:{Shale,Quartzite,Marble,Basalt})require(strata.contains(band),"buried rock forms distinct beds");
    auto edge=Cell{47,40,43};require(w.Set(edge,MineralBlock(12)),"place radiant green deposit");
    auto adjacent=w.LightVersion({3,2});
    require(w.Set(edge,MineralBlock(6))&&w.LightVersion({3,2})>adjacent,"changing ore hue invalidates light in neighboring chunk");
    std::cout<<"PASS: water volume, "<<MineralCount<<" ore veins, tools, mining saves and light invalidation.\n";
}
static void overworldTrials(const std::filesystem::path& directory){
    constexpr uint64_t reference[][3]={{0x5fb38d324dc2baafULL,0xc1a9c177d066a4f1ULL,0xfbaad3584e406077ULL},{0x4908e8bbb0b69a36ULL,0x38ca9c8ff0828ca3ULL,0x102feca191147e0fULL},{0x6361c9438d5557cdULL,0xc1a9c177d066a4f1ULL,0xfbaad3584e406077ULL}};
    constexpr int64_t seeds[]={0,1,-4172144997902289642LL};
    constexpr TerrainPreset presets[]={TerrainPreset::Default,TerrainPreset::LargeBiomes,TerrainPreset::Amplified};
    for(int preset=0;preset<3;++preset)for(int trial=0;trial<3;++trial){
        Recipe recipe{"Oracle",Mode::Creative,seeds[trial],1,1,presets[preset]};
        Overworld263 gen(recipe);
        const auto chunk=gen.ChunkAt(trial-1,trial-1);
        uint64_t sum=14695981039346656037ULL;
        for(Block b:chunk->blocks){sum^=b==Block::Air?0:b==Block::Water?1:b==TerrainLava?2:3;sum*=1099511628211ULL;}
        if(sum!=reference[preset][trial])std::cerr<<"preset "<<preset<<" seed "<<seeds[trial]<<" got "<<std::hex<<sum<<" expected "<<reference[preset][trial]<<std::dec<<'\n';
        require(sum==reference[preset][trial],"26.3 vanilla terrain topology");
    }
    VoxelWorld ocean({"Ocean",Mode::Survival,-4172144997902289642LL,1,1,TerrainPreset::Default});
    ocean.GenerateRows(Side);
    Cell landing=ocean.spawn;
    require(!ocean.Water(landing.x,landing.y,landing.z)&&IsSolid(ocean.Get(landing.x,landing.y-1,landing.z)),"dry supported ocean landing");
    Recipe flat{"Flat",Mode::Creative,INT64_MIN,1,2,TerrainPreset::Superflat};
    VoxelWorld w(flat);w.GenerateRows(Side);
    for(int x:{-288,0,16,73,1789}){
        require(w.At(x,-2).height==-61&&w.Get(x,-64,-2)==Block::Bedrock&&w.Get(x,-63,-2)==Block::Soil&&w.Get(x,-62,-2)==Block::Soil&&w.Get(x,-61,-2)==Block::Grass,"flat four layers");
        require(w.Get(x,-60,-2)==Block::Air&&!w.Water(x,-60,-2)&&w.CavesAt(x,-2).empty(),"flat clear surface");
    }
    require(w.Set({15,150,32},Block::Sand)&&w.Set({15,151,32},CactusStem)&&w.Set({15,152,32},CactusStem),"cactus rooted in sand");
    require(w.Set({16,152,32},CactusArm)&&w.Set({16,153,32},CactusCrown)&&w.Set({15,153,32},CactusCrown),"cactus across a chunk boundary");
    require(!w.Set({14,152,32},CactusArm)&&!w.Set({18,152,32},CactusStem),"unattached cactus rejected");
    auto cactusFile=directory/"cactus.realm";
    require(w.Save(cactusFile),"save branched cactus");
    VoxelWorld loaded({});require(loaded.Restore(cactusFile),"restore branched cactus");
    require(loaded.Set({16,152,32},Block::Air)&&loaded.Get(15,153,32)==CactusCrown&&loaded.Get(16,153,32)==Block::Air&&loaded.drops.size()==1,"cutting arm preserves living trunk");
    require(w.Set({15,152,32},Block::Air)&&w.Get(15,151,32)==CactusStem&&w.Get(16,152,32)==Block::Air&&w.Get(16,153,32)==Block::Air,"cut stem and release unsupported branches");
    int arms=0,tips=0;for(auto d:w.drops){arms+=d.kind==CactusArm;tips+=d.kind==CactusCrown;}
    require(arms==1&&tips==2&&w.drops.size()==3,"exact dependent item drops without duplicates");
    require(w.Set({15,150,32},Block::Air)&&w.drops.back().kind==CactusStem,"breaking sand uproots cactus");
    require(!PlantSubstrate(Block::MeadowGrass,Block::Sand,false)&&!PlantSubstrate(Block::Flower,Block::Stone,false)&&
            !PlantSubstrate(Block::Pondweed,Block::Sand,false)&&PlantSubstrate(Block::Pondweed,Block::Gravel,true),"dry and aquatic ecosystems");
    require(VegetationTint(Habitat::Savanna,true)!=VegetationTint(Habitat::Forest,true),"canopy colors reflect biome");
    VoxelWorld desert({"Desert ecology",Mode::Creative,0,1,2,TerrainPreset::Default,0});
    const Cell cactus{34667,77,19925};
    auto scenery=desert.ScenerySnapshot({cactus.x/Chunk,cactus.z/Chunk});scenery.GenerateScenery();
    require(scenery.At(cactus.x,cactus.z).habitat==Habitat::Desert&&scenery.Get(cactus.x,cactus.y-1,cactus.z)==Block::Sand&&
            !scenery.Water(cactus.x,cactus.y,cactus.z)&&scenery.Get(cactus.x,cactus.y,cactus.z)==CactusStem,"natural desert cactus on dry sand");
    int rocky=0,dry=0,dunes=0;
    for(int z=19912;z<19952;++z)for(int x=34648;x<34688;++x){
        int h=scenery.At(x,z).height;
        if(scenery.At(x,z).habitat==Habitat::Desert&&scenery.Get(x,h,z)==Block::Sand&&!scenery.Water(x,h+1,z)){
            Block b=scenery.Get(x,h+1,z);require(b==Block::Air||IsCactus(b)||b==PlantBlock(6)||b==PlantBlock(11)||b==SandSlab||b==StoneFragments,"desert vegetation matches dry sand");
            rocky+=b==PlantBlock(11);dry+=b==PlantBlock(6);dunes+=b==SandSlab;
        }
    }
    require(rocky&&dry&&dunes,"natural dunes have both grasses and half steps");
    for(Block excluded:{Block::Wood,Block::Leaves,Block::Pine,Block::RootE,TwigTip(2),CactusStem,Block::Air,Block::Water})
        require(SlabFor(excluded)==Block::Air,"no slabs for plants, trees or fluid");
    for(int i=0;i<int(std::size(SlabMaterials));++i){
        auto material=SlabMaterials[i].base,slab=SlabFor(material);
        require(IsSlab(slab)&&SolidHeight(slab)==.5f&&SlabBase(slab)==material&&KnownItem(int(slab)),"material-specific half height");
        require(w.Set({i+20,180,20},slab),"place a material slab");
    }
    w.Set({50,160,50},Block::Stone);w.Set({51,161,50},SlabFor(Block::Stone));w.Set({52,161,50},Block::Stone);
    w.player.x=50.5f;w.player.y=161;w.player.z=50.5f;w.player.yaw=1.5707963f;
    PlayerMotion climb;for(int i=0;i<8;++i)climb.Update(w,{},1.f/60);
    bool half=false;
    for(int i=0;i<32;++i){climb.Update(w,{1},1.f/60);half|=std::abs(w.player.y-161.5f)<.003f;}
    require(half&&w.player.x>52&&std::abs(w.player.y-162)<.01f,"walk up both half steps without jumping");
    int blossomX=50;while(Hash(blossomX+152,50,uint32_t(w.recipe.seed))%3!=0)++blossomX;
    w.Set({blossomX,150,50},Block::Sand);w.Set({blossomX,151,50},CactusStem);
    require(w.Set({blossomX,152,50},FloweringCrown),"plant flowering crown");
    w.StepDesert(45.1f);
    require(w.Get(blossomX,152,50)==FruitingCrown&&w.HarvestCactus({blossomX,152,50})&&w.drops.back().kind==CactusFruit,"ripening and independent fruit harvest");
    desert.GenerateRows(Side);
    int upland=0;
    for(int z=0;z<Side;z+=2)for(int x=0;x<Side;x+=2){
        auto c=desert.At(x,z);auto slab=desert.Get(x,c.height+1,z);
        if(c.habitat!=Habitat::Desert&&IsSlab(slab)&&slab!=SandSlab){
            require(SlabBase(slab)==desert.Get(x,c.height,z),"natural half step uses its substrate outside desert");++upland;
        }
    }
    require(upland>0,"natural half steps outside the desert");
    desert.player.x=cactus.x+.5f;desert.player.y=cactus.y+2;desert.player.z=cactus.z+.5f;
    desert.StreamAround(desert.player.x,desert.player.z);desert.StepDesert(.01f);
    auto bushes=desert.Tumbleweeds();require(!bushes.empty(),"seed rolling desert bushes");
    for(int i=0;i<30;++i)desert.StepDesert(1.f/60);
    bool rolled=false;for(size_t i=0;i<bushes.size();++i){
        auto t=desert.Tumbleweeds()[i];rolled|=t.x>bushes[i].x&&t.z>bushes[i].z&&t.roll!=bushes[i].roll;
    }
    auto home=bushes.front().home;
    require(rolled&&desert.BreakTumbleweed(home)&&!desert.BreakTumbleweed(home)&&desert.drops.back().kind==StickItem,"wind rolls bush and one strike drops one stick");
    auto bushFile=directory/"desert-life.realm";require(desert.Save(bushFile),"save desert life");
    {VoxelWorld copy({});require(copy.Restore(bushFile),"restore desert life");copy.StepDesert(.02f);
     require(copy.Tumbleweeds().size()==bushes.size()-1&&!copy.BreakTumbleweed(home)&&copy.drops.back().kind==StickItem,"broken bush stays harvested");}
    std::cout<<"PASS: "<<dry<<" dry grasses, "<<rocky<<" rocky grasses, "<<dunes<<" sand steps, "<<upland<<" non-desert steps; cactus fruit and rolling bush drops.\n";
    auto file=directory/"flat263.realm";
    require(w.Set({3,-60,-2},Block::Stone)&&w.Save(file),"save flat edit");
    VoxelWorld resumed({});require(resumed.Restore(file)&&resumed.recipe.seed==INT64_MIN&&resumed.recipe.terrain==TerrainPreset::Superflat&&resumed.Get(3,-60,-2)==Block::Stone,"flat terrain preset and seed round trip");
    for(int i=0;i<int(std::size(SlabMaterials));++i)require(resumed.Get(i+20,180,20)==SlabFor(SlabMaterials[i].base),"preserve exact slab on reload");
    std::cout<<"PASS: 884736 vanilla 26.3 terrain cells, Superflat layers and preset round trip.\n";
}
static void orbitTrials(const std::filesystem::path& directory){
    const Vector3 primary{9000000,0,0};
    require(eaturm::solarTransmission({-29000,0,0},primary)==0 &&
        eaturm::solarTransmission({29000,0,0},primary)==1 &&
        eaturm::solarTransmission({-29000,14000,0},primary)==1,"planet eclipses only moons in its shadow");
    const float partial=eaturm::solarTransmission({-29000,eaturm::radius,0},primary);
    require(partial>.35f&&partial<.65f,"partial planetary shadow has a penumbra");
    require(eaturm::reflectedPhase(-1)<.0001f && eaturm::reflectedPhase(0)>.30f &&
        eaturm::reflectedPhase(0)<.34f && eaturm::reflectedPhase(1)>.999f,"new, quarter and full reflected light");
    for(double day:{0.,12.5,31.999,32.001,110.75}){
        const Vector3 eye{53,3000,74};
        const auto sky=eaturm::moonSky(eye,day);
        const auto frame=eaturm::surfaceFrame(eye.x,eye.z,day);
        for(size_t i=0;i<eaturm::planets.size();++i){
            const auto p=eaturm::planetPosition(i,day);
            require(std::abs(Vector3Length(p)-eaturm::planets[i].radius*eaturm::orbitUnit)<3,"planet remains on charted orbit");
            const auto expected=frame.local(Vector3Subtract(Vector3Subtract(p,eaturm::planetPosition(eaturm::home,day)),eaturm::observer(eye,frame)));
            const auto v=sky.planetsFromEye[i];
            require(Vector3Distance(expected,{v.x,v.y,v.z})<2,"chart and observer agree for every planet");
        }
        const auto star=sky.stars[0];
        require(Vector3Distance(eaturm::solarDirection(eye,day),Vector3Normalize({star.x,star.y-eaturm::radius-eye.y,star.z}))<1.e-5f,"daylight points towards the primary stellar disc");
    }
    bool moonUp=false,moonDown=false,outerOnly=false;
    for(int i=0;i<192;++i){
        const double day=i/24.;
        const Vector3 eye{130,64,190};
        const auto sky=eaturm::moonSky(eye,day);
        const auto frame=eaturm::surfaceFrame(eye.x,eye.z,day);
        const Vector3 observer=Vector3Scale(frame.up,eaturm::radius+eye.y);
        const auto expected=frame.local(Vector3Normalize(Vector3Subtract(eaturm::moonPosition(eaturm::moons.front(),day),observer)));
        require(Vector3Distance(expected,sky.toInner)<.00001f,"night light points at the visible inner moon from the camera");
        require(sky.bodies[0].w>sky.bodies[1].w,"the primary night light is the large moon");
        if(i%24<12)continue;
        if(expected.y>.2f){moonUp=true;require(sky.innerVisibility==1.f,"night light above the horizon");}
        if(expected.y<-.22f){
            moonDown=true;require(sky.innerVisibility==0.f,"no directional moonlight through the planet");
            outerOnly|=sky.bodies[1].y>eaturm::radius+eye.y;
        }
    }
    require(moonUp&&moonDown&&outerOnly,"cover both visible and set inner moon while the outer moon is up");
    for(const auto& moon:eaturm::moons){
        for(double day:{0.,1.25,6.5,31.99}){
            Vector3 here=eaturm::moonPosition(moon,day);
            require(std::abs(Vector3Length(here)-moon.distance)<.04f,"moon stays in orbit around Eaturm-12");
            require(Vector3Length(Vector3Add(here,eaturm::moonPosition(moon,day+moon.periodDays*.5)))<.06f,
                "moon reaches the opposite side of the planet halfway through its orbit");
            require(Vector3Distance(here,eaturm::moonPosition(moon,day+moon.periodDays))<.05f,"lunar period closes");
            require(Vector3Distance(here,eaturm::moonPosition(moon,day+32.))<.05f,"lunar path survives calendar rollover");
            auto frame=eaturm::surfaceFrame(130,190,day);
            auto local=frame.local(here);
            auto observer=Vector3Scale(frame.up,eaturm::radius+6000);
            require(std::abs(Vector3Distance(observer,here)-Vector3Distance(local,{0,eaturm::radius+6000,0}))<.05f,
                "sky and orbital map place observer at the same distance from moon");
        }
    }
    VoxelWorld w({"Upper atmosphere",Mode::Creative,13,1,0,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    auto& p=w.player;
    p.x=50;p.z=50;p.y=float(w.TopY());p.flying=true;
    PlayerMotion motion;
    MoveInput climb;climb.jump=true;
    for(int i=0;i<60;++i)motion.Update(w,climb,1.f/60);
    require(p.y>w.TopY()+8&&!w.Set({50,w.TopY()+1,50},Block::Stone),"player crosses the build limit while blocks remain bounded");
    w.SubmitChat("pilot","/tp 50 5650 50");require(p.y==5650,"teleport into orbit");
    w.recipe.mode=Mode::Survival;p.flying=false;p.driftVelocity={3,4,-5};
    motion.Update(w,{},.25f);
    require(p.y>5650.9f&&p.x>50.7f&&p.z<48.8f&&motion.VerticalSpeed()==4,"weightless survival drift on all axes");
    MoveInput reverse;reverse.sneak=true;
    motion.Update(w,reverse,.25f);
    require(motion.VerticalSpeed()>3.f&&motion.VerticalSpeed()<4.f,"opposing input changes momentum gradually");
    p.belt[0]={Block::Stone,1};require(w.TossSlot(0,1)&&w.drops.back().y>5600,"dropped items start at orbital altitude");
    const auto file=directory/"orbital.realm";
    require(w.Save(file),"save in space");
    VoxelWorld restored({});
    require(restored.Restore(file)&&restored.player.y==p.y&&restored.player.driftVelocity==p.driftVelocity,"orbital position and velocity survive reload");
    PlayerMotion resumed;resumed.Update(restored,{},.1f);
    require(resumed.VerticalSpeed()==p.driftVelocity[1],"reload resumes drift");
    w.SubmitChat("pilot","/tp 50 2850 50");
    motion.Update(w,{},.25f);
    require(motion.VerticalSpeed()<0,"gravity returns on atmospheric reentry");
    w.SubmitChat("pilot","/tp 50 2700 50");
    p.driftVelocity={};
    motion.Update(w,{},.25f);
    require(p.y<2699.2f&&std::abs(motion.VerticalSpeed()+7.6f)<.15f,"full planetary pull at 2700 despite a thinning sky");
    w.recipe.mode=Mode::Creative;p.flying=true;
    for(float altitude:{1500.f,2400.f,2700.f,2950.f,3000.f}){
        p.y=altitude;p.driftVelocity={};
        for(int i=0;i<4;++i)motion.Update(w,climb,.25f);
        require(p.y>altitude+.15f,"powered ascent can cross each atmospheric layer");
    }
    p.y=2700;p.driftVelocity={};motion.Update(w,{},.25f);
    require(p.y<2699.9f&&motion.VerticalSpeed()<0,"coasting flyer feels gravity before leaving the planet");
    require(atmosphere::spaceFraction(1500)==0&&atmosphere::spaceFraction(2700)>.75f&&atmosphere::spaceFraction(3000)==1&&
        atmosphere::gravityFraction(2700)==1&&atmosphere::gravityFraction(2999)>0&&atmosphere::gravityFraction(3000)==0,"sky transition is independent of gravity");
    w.calendarDay=31;w.dayTime=DaySeconds-.1;
    w.AdvanceClock(.2);require(w.calendarDay==0&&w.OrbitalDay()>32 && w.Save(file),"orbital clock survives year rollover");
    require(restored.Restore(file)&&restored.OrbitalDay()==w.OrbitalDay(),"saved epoch preserves every body's position");
    std::cout<<"PASS: binary system, six planetary orbits, lunar phases and eclipses, two planet-centered lunar orbits, sky/chart geometry, build ceiling, orbital movement, save/load, and reentry.\n";
}
static void fishTrials(const std::filesystem::path& directory){
    VoxelWorld w({"Fish pond",Mode::Survival,309,1,1,TerrainPreset::Superflat});
    w.GenerateRows(Side);w.player.x=80;w.player.y=151;w.player.z=80;
    for(int x=74;x<=86;++x)for(int z=74;z<=86;++z){
        w.Set({x,149,z},Block::Stone);w.AddWater({x,150,z},Full);
    }
    auto step=[&](int frames){while(frames-->0)w.StepFish(1.f/30);};
    auto& held=w.player.belt[w.player.selected];
    held={CarpEgg,2};
    require(!w.UseSpawnEgg(CarpEgg,{80,152,80})&&held.amount==2,"a fish egg requires water");
    require(w.UseSpawnEgg(CarpEgg,{80,150,80})&&held.amount==1&&w.fish.back().species==0,"use the carp egg in water");
    require(!w.UseSpawnEgg(CarpEgg,{80,150,80})&&held.amount==1,"occupied spawn does not spend an egg");
    held={TropicalFishEgg,1};w.recipe.mode=Mode::Creative;
    require(w.UseSpawnEgg(TropicalFishEgg,{82,150,80})&&held.amount==1&&w.fish.back().species==1,"creative tropical egg remains available");
    for(int x=74;x<=86;++x)for(int z=74;z<=86;++z)for(int y=151;y<155;++y)w.AddWater({x,y,z},Full);
    for(int i=0;i<2;++i){
        auto& f=w.fish[i];f.school=w.fish[0].id;f.y=152.5f;f.yaw=0;f.heading.fill(0);
        f.goal={f.x,i==0?154.1f:150.7f,76.f};f.goalTime=4;f.pace=1;
    }
    step(12);
    require(w.fish[0].pitch>.1f&&w.fish[1].pitch<-.1f&&w.fish[0].y>152.5f&&w.fish[1].y<152.5f,
            "two schoolmates independently steer their noses up and down");
    require(w.fish[0].elevation.back()<w.fish[0].pitch&&w.fish[1].elevation.back()>w.fish[1].pitch,"tail follows the head in depth");
    auto swimming=directory/"swimming.realm";require(w.Save(swimming),"save swimming fish");
    VoxelWorld continued({});require(continued.Restore(swimming)&&std::abs(continued.fish[1].velocity[1]-w.fish[1].velocity[1])<.001f&&
        std::abs(continued.fish[1].goal[1]-150.7f)<.001f,"restore velocity and independent dive target");
    w.fish.clear();w.recipe.mode=Mode::Survival;
    step(30*18);
    require(w.fish.size()>=2,"schools inhabit a player-made pond above sea level");
    for(const auto& f:w.fish){
        require(!f.stranded&&f.variant>=0&&f.variant<FishKinds[f.species].skins,"spawn in water with valid skin");
        for(size_t i=1;i<f.heading.size();++i)require(std::abs(std::remainder(f.heading[i]-f.heading[i-1],6.2831853f))<=.481f,"tail turn stays within joint limits");
    }
    // Move two naturally spawned adults into an isolated one-cell nursery.
    w.fish.resize(2);w.fishRoe.clear();auto school=w.fish.front().school;
    w.player.x=w.player.z=40.5f;
    w.AddWater({40,150,40},Full);w.Set({40,149,40},Block::Stone);
    for(auto& f:w.fish){
        f.x=f.z=40.5f;f.y=150.4f;f.species=0;f.variant=0;f.school=school;f.health=12;f.female=true;f.breedingRest=f.gestation=0;
    }
    step(120);require(w.fishRoe.empty(),"two females cannot produce roe");
    w.fish.back().female=false;w.calendarDay=2*VoxelWorld::DaysPerSeason;
    step(120);require(w.fishRoe.empty(),"carp do not spawn in autumn");
    w.calendarDay=0;step(120);require(w.fishRoe.size()==1,"mixed adult carp lay eggs in spring");
    auto file=directory/"fish.realm";
    require(w.Save(file),"save fish, sex and incubating eggs");
    VoxelWorld restored({});require(restored.Restore(file)&&restored.fish.size()==w.fish.size()&&restored.fishRoe.size()==1&&restored.fish[0].female&&!restored.fish[1].female,"restore fish family");
    step(30*37);require(w.fishRoe.empty()&&std::any_of(w.fish.begin(),w.fish.end(),[](const auto& f){return f.age<180;}),"roe hatches into fry");
    w.fish.resize(2);for(auto& f:w.fish){f.species=1;f.health=f.MaxHealth();f.breedingRest=0;}
    w.calendarDay=VoxelWorld::DaysPerSeason;
    step(120);require(w.fish.front().gestation>0&&w.fishRoe.empty(),"the tropical pair gestates in summer");
    step(30*24);require(w.fish.size()>2&&w.fish.back().age<180,"tropical fish give birth to fry");
    // Measure escape in navigable water, with space to accelerate away from the attacker.
    w.fish.resize(2);w.player.x=79;w.player.z=80.5f;
    auto& swimmer=w.fish.front();swimmer.x=80.5f;swimmer.z=80.5f;swimmer.y=150.4f;
    swimmer.yaw=1.5708f;swimmer.velocity={.48f,0,0};swimmer.pitch=0;
    auto id=swimmer.id;auto cruise=.48f;
    require(w.StrikeFish(id,Block::Air)&&w.fish.front().health<7,"strike damages fish");
    step(22);require(w.fish.front().speed>cruise*1.8f,"hurt fish accelerates");
    w.player.x=w.player.z=40.5f;
    w.fish.resize(2);for(auto& f:w.fish){f.x=f.z=42.5f;f.y=150.1f;}
    w.fish.front().health=1;w.fish.back().health=3;
    for(int x=39;x<=46;++x)for(int z=39;z<=46;++z)w.Set({x,149,z},Block::Stone);
    step(16);require(w.fish.front().stranded&&w.fish.front().landBlend>.8f,"stranded fish flops");
    step(50);require(w.fish.size()==1&&w.fish.front().health==2,"stranding kills the weaker fish first");
    step(135);require(w.fish.empty(),"stronger fish eventually dies on land");
    w.recipe.mode=Mode::Creative;
    for(auto egg:{GobyEgg,ClownfishEgg}){
        int species=egg==GobyEgg?2:3,skins=egg==GobyEgg?2:15;
        held={egg,1};std::set<int> seen;
        for(int n=0;n<256&&int(seen.size())<skins;++n){
            require(w.UseSpawnEgg(egg,{40,150,40}),"hatch a new aquatic species");
            const auto& f=w.fish.back();
            require(f.species==species&&f.variant>=0&&f.variant<skins,"egg selects its own species and palette");
            seen.insert(f.variant);w.fish.pop_back();
        }
        require(int(seen.size())==skins,"all goby and clownfish color variants can hatch");
        require(w.UseSpawnEgg(egg,{40,150,40}),"start breeding pair");
        w.fish.front().x=40.18f;
        require(w.UseSpawnEgg(egg,{40,150,40}),"add breeding partner");
        w.fish.front().female=true;w.fish.front().variant=skins-1;w.fish.back().female=false;
        w.calendarDay=FishKinds[species].breedingSeason*VoxelWorld::DaysPerSeason;
        step(100);
        require(w.fishRoe.size()==1&&w.fishRoe[0].species==species,"new pair lays species-specific roe");
        auto path=directory/(std::string(FishKinds[species].asset)+".realm");
        VoxelWorld saved({});require(w.Save(path)&&saved.Restore(path)&&saved.fish.front().variant==skins-1&&
            saved.fishRoe.front().variant==skins-1&&saved.fishRoe.front().species==species,"persist highest color and species in roe");
        for(int i=0;i<30*37;++i)saved.StepFish(1.f/30);
        require(std::any_of(saved.fish.begin(),saved.fish.end(),[&](const auto& f){
            return f.age<180&&f.species==species&&f.variant==skins-1;
        }),"roe hatches into the correct species and color after reloading");
        w.fish.clear();w.fishRoe.clear();
    }
    std::cout<<"PASS: aquatic spawning, joint limits, damage response, seasonal breeding, fry, saves and stranding.\n";
}
static void chatTrials(const std::filesystem::path& directory){
    VoxelWorld w({"Journal",Mode::Creative,195,1,1,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    auto send=[&](std::string value){w.SubmitChat("Rin",std::move(value));};
    w.player.flying=true;
    send("/gm 2");require(w.recipe.mode==Mode::Adventure&&!w.player.flying,"adventure clears creative flight");
    send("/gamemode survival");send("/gamemode invalid");
    require(w.recipe.mode==Mode::Survival&&w.chat.back().reply=="Usage","bad game mode cannot change world");
    auto before=w.player.Count();send("/give @s torch 70");
    require(w.player.Count()==before+70,"give stacks beyond one slot");
    w.player.Slot(TotalSlots)={GearItem(Gear::Hood),1};
    w.player.Slot(CraftOutput)={TorchItem,4};w.player.craftRemaining=1.2f;
    send("/clear other");require(w.player.Count()==before+70&&w.chat.back().reply=="Usage","invalid clear leaves inventory intact");
    send("/clear");require(w.player.Count()==0&&w.player.craftRemaining==0&&w.chat.back().reply=="Items cleared","clear cancels crafting and empties storage");
    for(int i=0;i<AllSlots;++i)require(!w.player.Slot(i).amount&&w.player.Slot(i).type==Block::Air,"clear includes every slot");
    require(w.chat.size()>1&&w.chat[w.chat.size()-2].input=="/clear other","clear retains chat history");
    double startClock=w.dayTime;
    send("/time set midnight");require(w.dayTime==startClock,"time command starts at the current tick");
    w.AdvanceClock(2);require(w.dayTime>startClock&&w.dayTime<DaySeconds*.75,"time advances through intermediate ticks");
    w.AdvanceClock(2);require(std::abs(w.dayTime-DaySeconds*.75)<1.e-6,"command arrives at midnight");
    float x=w.player.x;send("/tp ~2 21 ~");require(w.player.x==x+2&&w.player.y==21,"relative teleport");
    send("/tp 8388609 22 nan");require(w.player.x==x+2&&w.player.y==21,"invalid teleport is atomic");
    send("/weather thunder");require(FrontAt(w.recipe.seed,w.player.x,w.player.z,w.weatherTime,w.SeasonPhase()).storm>.75f,"weather command selects regional storm");
    for(int i=0;i<ChatLimit+1;++i)send("note "+std::to_string(i));
    send("A quoted \"note\"");
    require(w.chat.size()==ChatLimit&&w.chat.front().input=="note 2"&&w.chat.back().input=="A quoted \"note\"","session history limit");
    auto path=directory/"chat.realm";require(w.Save(path),"save changed world");
    std::ifstream saved(path);
    std::string contents((std::istreambuf_iterator<char>(saved)),{});saved.close();
    require(contents.find("\nchat ")==std::string::npos,"chat stays out of the save");
    {std::ofstream old(path,std::ios::app);old<<"chat 1\n\"Rin\" \"previous session\" \"\" \"\"\n";}
    VoxelWorld copy({});require(copy.Restore(path),"reopen legacy chat save");
    require(copy.chat.empty()&&copy.recipe.mode==Mode::Survival&&copy.player.Count()==w.player.Count(),"new session keeps world state and clears chat");
    std::cout<<"PASS: chat commands, inventory, invalid input, history limit and save round trip.\n";
}
static void glacialTerrainTrials(const std::filesystem::path& dir){
    Recipe recipe{"Eaturm frostlands",Mode::Creative,138921,1,2,TerrainPreset::Default};
    Overworld263 terrain(recipe);
    int keel=0,cap=0,weak=0;Cell peak{};
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
        auto sea=terrain.ChunkAt(108+i,-12+j);
        for(int y=52;y<72;++y)for(int z=0;z<16;++z)for(int x=0;x<16;++x){
            auto b=sea->At(x,y,z);
            keel+=y<61&&b==BlueIce;cap+=y>=62&&b==PackedIce;weak+=b==FragileIce;
        }
        auto ridge=terrain.ChunkAt(114+i,90+j);
        for(auto p:ridge->reflectiveIce)if(ridge->At(p.x,p.y,p.z)==CrystalIce&&p.y>peak.y)peak=p;
    }
    require(keel&&cap&&weak&&peak.y>64,"frozen-ocean floes, submerged blue ice and crystal spires");
    VoxelWorld field(recipe);field.GenerateRows(Side);
    auto low=ClimateAt(field,1160,64,-1720,{});
    require(low.snow==1&&low.celsius<0,"natural lowland snowy biome");
    int whiteGrass=0;
    for(int z=-1734;z<-1706;++z)for(int x=1146;x<1174;++x){
        auto h=field.At(x,z).height;auto p=field.PlantAt(x,h+1,z);
        whiteGrass+=(p==PlantBlock(13)||p==PlantBlock(15));
    }
    require(whiteGrass>0,"snow-covered grass grows in lowland snow");
    field.player.x=peak.x+.5f;field.player.z=peak.z+11.5f;
    field.player.y=1.f+field.At(peak.x,peak.z+11).height;field.player.pitch=.16f;
    field.calendarDay=29;field.dayTime=DaySeconds*.23;field.player.flying=true;
    field.SubmitChat("Rin","/weather clear");field.StepWeather(20);
    require(field.Save(dir/"frostlands.realm"),"save playable polar terrain");
    std::cout<<"PASS: polar biome seed 138921, crystal tip at "<<peak.x<<","<<peak.y<<","<<peak.z<<", "<<whiteGrass<<" snowy plants; floes above and below sea level.\n";
}
static void seasonTrials(const std::filesystem::path& dir){
    VoxelWorld w({"Ice field",Mode::Creative,138921,1,2,TerrainPreset::Superflat});w.GenerateRows(Side);
    w.calendarDay=7;w.dayTime=DaySeconds-.5;w.AdvanceClock(1);
    require(w.SeasonIndex()==1&&std::abs(w.dayTime-.5)<.001,"midnight advances into summer");
    w.SubmitChat("Rin","/season set summer");float warm=ClimateAt(w,50,63,50,{}).celsius;
    w.SubmitChat("Rin","/season set winter");float cold=ClimateAt(w,50,63,50,{}).celsius;
    require(warm-cold>19&&SnowFraction(Habitat::Alpine,3,true)==1,"seasonal temperature and lowland polar snow");
    auto green=SeasonPigment(1.5f),gold=SeasonPigment(2.5f);
    require(green[1]>green[0]&&gold[0]>gold[1],"summer greens and autumn copper");
    for(int i=0;i<4;++i){
        auto ice=Block(int(FragileIce)+i),slab=SlabFor(ice),stair=StairState(StairItem(OriginalStairMaterials+i),2,true);
        require(IsIce(ice)&&IsSlab(slab)&&IsStair(stair)&&BuildingMaterial(slab)==ice&&BuildingMaterial(stair)==ice,"ice building shapes");
        require(w.Set({41+i,-60,51},stair)&&w.Set({41+i,-60,52},slab),"ice placement");
    }
    require(MiningSeconds(FragileIce)<MiningSeconds(PackedIce)&&MiningSeconds(PackedIce)<MiningSeconds(BlueIce),"ice hardness");
    require(w.Save(dir/"ice-field.realm"),"save ice and season");VoxelWorld copy({});
    require(copy.Restore(dir/"ice-field.realm")&&copy.calendarDay==w.calendarDay&&BuildingMaterial(copy.Get(44,-60,52))==CrystalIce,"restore season and crystalline slab");
    w.calendarDay=31;w.dayTime=DaySeconds-1;w.AdvanceClock(1);
    require(w.calendarDay==0&&w.SeasonIndex()==0,"winter wraps to spring");
    std::cout<<"PASS: four-season calendar, lowland snowfall, temperature, foliage and twelve ice building pieces.\n";
}
static void mistTrials(){
    VoxelWorld w({"Mist valley",Mode::Creative,794,1,1,TerrainPreset::Legacy});
    w.GenerateRows(Side);
    WeatherEffects fx;
    Camera3D camera{{0,34,0},{0,34,-1},{0,1,0},60,CAMERA_PERSPECTIVE};
    bool clear=false,woodland=false,secondTint=false;
    for(int z=-48;z<160;z+=48)for(int x=-48;x<160;x+=48){
        camera.position.x=float(x);camera.position.z=float(z);
        w.player.x=float(x);w.player.z=float(z);
        fx.Step(w,camera,0,0);
        auto& look=fx.look;
        for(int j=0;j<look.MistSide;++j)for(int i=0;i<look.MistSide;++i){
            const auto& col=w.At(int(look.mistOrigin.x)+i*look.MistSpacing,int(look.mistOrigin.y)+j*look.MistSpacing);
            auto v=look.mistField[j*look.MistSide+i];
            if(col.habitat==Habitat::Rocky)require(v.y==0&&v.z==0&&v.w==0,"no drifting fog over bare crags");
            if(v.z==0){clear=true;continue;}
            require(std::abs(v.x-(std::max<int>(col.height,w.SeaCell())+1))<.001f,"mist anchored to local terrain or water");
            if(col.habitat==Habitat::Forest)woodland|=v.z>v.y&&v.z>v.w;
            else secondTint|=v.y>v.z||v.w>v.z;
        }
        auto previous=look.mistField;
        camera.position.x+=look.MistSpacing;
        fx.Step(w,camera,0,0);
        for(int j=0;j<look.MistSide;++j)for(int i=0;i<look.MistSide-1;++i){
            auto a=previous[j*look.MistSide+i+1],b=look.mistField[j*look.MistSide+i];
            require(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w,"moving camera preserves overlapping mist samples");
        }
    }
    require(clear&&woodland&&secondTint,"seed contains clear air and distinct forest and open-country mist");
    fx.Step(w,camera,0,0,false);require(fx.look.mistExposure==0,"disabled volumetric mist");
    std::cout<<"PASS: local mist patches, biome tint, terrain heights, stable scrolling and mist switch.\n";
}
static void weatherTrials(const std::filesystem::path& directory){
    VoxelWorld w({"Rain shadow",Mode::Creative,794,1,1,TerrainPreset::Superflat});w.GenerateRows(Side);
    auto& p=w.player;p.x=41.5f;p.z=54.5f;p.y=90;
    auto rainfall=[&](double t){return FrontAt(w.recipe.seed,p.x,p.z,t,w.SeasonPhase());};
    double peak=0;
    while(peak<12000&&(rainfall(peak).storm<.9f||rainfall(peak+12).storm<.9f))peak+=3;
    require(peak<12000,"a moving regional thunderstorm reaches the test site");
    bool remoteDry=false;
    for(int x=-550;x<550;x+=48)remoteDry|=FrontAt(w.recipe.seed,p.x+x,p.z+300,peak,w.SeasonPhase()).precipitation<.02f;
    require(remoteDry,"clear region exists at the same instant as local storm");
    require(SkyPigment(Habitat::Desert)[0]>1&&SkyPigment(Habitat::Taiga)[1]>SkyPigment(Habitat::Taiga)[0],"desert warmth and conifer green");
    require(SnowFraction(Habitat::Forest,70,true)==0&&SnowFraction(Habitat::Forest,180,true)==1&&
            SnowFraction(Habitat::Taiga,125,true)>SnowFraction(Habitat::Forest,125,true),"altitude and biome change rain into snow");
    require(RainReserve(w.recipe.seed,p.x,p.z,peak,w.SeasonPhase())>.5f,"rain accumulates at the site");
    bool dried=false;
    for(int i=1;i<2600;i+=4)if(RainReserve(w.recipe.seed,p.x,p.z,peak+i,w.SeasonPhase())<.03f){dried=true;break;}
    require(dried,"pools evaporate when the front has passed");
    w.weatherTime=peak;WeatherEffects fx;
    Camera3D camera{{p.x,p.y+p.Eye(),p.z},{p.x,p.y+p.Eye(),p.z-1},{0,1,0},60,CAMERA_PERSPECTIVE};
    auto tick=[&](){w.weatherTime+=1./60;fx.Step(w,camera,1.f/60,17);};
    auto lenses=[&](){return std::count_if(fx.look.lens.begin(),fx.look.lens.end(),[](Vector4 d){return d.w>0;});};
    for(int i=0;i<80;++i)tick();
    require(lenses()>0&&fx.rainAudio>.8f,"exposed eye receives rain");
    w.Set({41,95,54},SlabFor(Block::Stone));Block hit{};
    require(std::abs(w.RainSurface(41,54,hit)-95.5f)<.001f&&IsSlab(hit),"player-built slab roofs intercept precipitation");
    tick();require(lenses()>0&&fx.rainAudio<.25f,"shelter muffles rain while existing drops remain");
    for(int i=0;i<322;++i)tick();
    require(lenses()==0,"no new lens droplets under a roof");
    w.Set({41,95,54},Block::Air);
    for(int i=0;i<65;++i)tick();
    require(lenses()>0,"removing roof exposes player immediately");
    bool flashed=false,rumbled=false;
    for(int i=0;i<760&&!rumbled;++i){
        tick();if(fx.look.flash>.3f){flashed=true;auto strike=fx.look.strike;
            require(std::abs(w.RainSurface(int(std::floor(strike.x)),int(std::floor(strike.z)),hit)-strike.y)<.001f,"lightning reaches real world surface");}
        if(fx.thunder>0){require(flashed,"thunder follows lightning");rumbled=true;}
    }
    require(flashed&&rumbled,"storm produces light and delayed thunder");
    auto path=directory/"weather.realm";require(w.Save(path),"save weather clock");
    VoxelWorld copy({});require(copy.Restore(path)&&std::abs(copy.weatherTime-w.weatherTime)<.0001,"resume regional weather from save");
    std::cout<<"PASS: regional rain and snow, shelter, lens drainage, wet ground, lightning, delayed thunder and persistent weather.\n";
}
static void vortexTrials(const std::filesystem::path& dir){
    VoxelWorld w({"Gale",Mode::Creative,13,1,1,TerrainPreset::Superflat});w.GenerateRows(Side);
    auto& p=w.player;p.x=48.5f;p.z=58.5f;p.y=-60.f;
    for(int t=0;t<20000;t+=3){
        auto f=FrontAt(w.recipe.seed,p.x,p.z,t,w.SeasonPhase());
        if(f.vortex>.93f&&f.grade>=2){w.weatherTime=t;p.x=f.centerX+.8f;p.z=f.centerZ;break;}
    }
    int x=int(std::floor(p.x)),z=int(std::floor(p.z));
    require(w.WeatherAt(p.x,p.z).vortex>.9f,"find mature vortex");
    for(int y=-60;y<-57;++y)require(w.Set({x+2,y,z},Block::Stone),"storm test tower");
    double stormStart=w.weatherTime;
    auto untreated=w.WeatherAt(p.x,p.z);
    w.weatherStrength={0,1,0,0};
    for(int i=0;i<20;++i)w.StepWeather(.05f);
    require(w.vortex.power>.5f&&w.debris.empty()&&w.Get(x+2,-58,z)==Block::Stone,"disable block pickup independently of tornado");
    w.weatherTime=stormStart;
    auto quiet=w.WeatherAt(p.x,p.z);
    require(quiet.storm==0&&quiet.vortex==untreated.vortex&&quiet.wind<=untreated.wind,"independent storm intensity");
    w.weatherStrength={1,0,1,1};w.StepWeather(.01f);
    require(w.vortex.power==0&&w.debris.empty(),"disabled tornado cannot strip blocks");
    w.weatherTime=stormStart;w.weatherStrength={};
    PlayerMotion motion;float peak=p.y;bool expelled=false;
    for(int i=0;i<365;++i){
        w.StepWeather(1.f/60);motion.Update(w,{},1.f/60);peak=std::max(peak,p.y);
        if(peak>-55&&std::hypot(p.x-w.vortex.x,p.z-w.vortex.z)>w.vortex.radius+5)expelled=true;
    }
    require(!w.debris.empty()&&w.Get(x+2,-58,z)==Block::Air,"vortex removes a tower and lifts its blocks");
    require(peak>-55&&expelled,"vortex lifts player and throws them outside its core");
    auto path=dir/"wind.realm";auto before=w.WeatherAt(p.x,p.z);
    w.SubmitChat("Rin","/weather clear");auto first=w.WeatherAt(p.x,p.z);
    require(std::abs(before.cloud-first.cloud)<.001f,"weather command starts with current sky");
    for(int i=0;i<180;++i)w.StepWeather(1.f/60);
    auto midway=w.WeatherAt(p.x,p.z);
    w.SubmitChat("Rin","/weather rain");
    require(std::abs(midway.cloud-w.WeatherAt(p.x,p.z).cloud)<.002f,"repeated command preserves blended sky");
    require(w.Save(path),"save transition and airborne blocks");
    VoxelWorld copy({});require(copy.Restore(path)&&copy.debris.size()==w.debris.size()&&
        std::abs(copy.WeatherAt(p.x,p.z).cloud-w.WeatherAt(p.x,p.z).cloud)<.001f,"resume weather and debris");
    for(int i=0;i<750;++i)copy.StepWeather(1.f/60);
    require(copy.WeatherBlend()==1&&std::abs(copy.WeatherAt(p.x,p.z).cloud-FrontAt(copy.recipe.seed,p.x,p.z,copy.weatherTime,copy.SeasonPhase()).cloud)<.001f,"new front completes");
    VoxelWorld still({"Landing",Mode::Creative,2,1,1,TerrainPreset::Superflat});still.GenerateRows(Side);
    still.debris={{Block::Stone,23.5f,-56,23.5f,0,-1,0,5,2,false},{Block::Wood,26.5f,-56,24.5f,0,-1,0,5,2,true}};
    for(int i=0;i<90;++i)still.StepWeather(1.f/60);
    require(still.debris.empty()&&still.Get(23,-60,23)==Block::Stone&&std::any_of(still.drops.begin(),still.drops.end(),[](auto d){return d.kind==Block::Wood;}),"landing restores solid blocks or drops the matching item");
    std::cout<<"PASS: tornado track, player lift and ejection, falling block placement and drops, smooth weather commands and save/load.\n";
}
static void treeFallTrials(const std::filesystem::path& directory){
    VoxelWorld grove({"Forest trials",Mode::Survival,138926,1,1,TerrainPreset::Legacy});
    grove.GenerateRows(Side);
    std::array<int,3> species{};
    Cell cherry{};int best=100000;
    std::array<Cell,3> specimens{};
    std::array<int,3> matched{};
    auto nativeCell=[](Cell p, ForestVoxel v,Cell axis){
        return Cell{p.x+axis.x*v.x-axis.z*v.z,p.y+v.y,p.z+axis.z*v.x+axis.x*v.z};
    };
    for(int z=0;z<Side;++z)for(int x=0;x<Side;++x){
        int y=grove.At(x,z).height+1;
        auto b=grove.Get(x,y,z);
        if(ForestBlock(b)&&IsTrunk(b)){
            int kind=int(SpeciesOf(b));++species[kind];
            if(x>12&&x<145&&z>12&&z<145&&grove.HasTreeSeed(x,z,grove.At(x,z))){
                const auto turn=(grove.At(x,z).decoration>>25)&3;
                int score=0;
                for(auto v:forestPatterns[kind+2]){
                    auto p=nativeCell({x,y,z},v,Cardinal[turn]);
                    auto found=grove.Get(p.x,p.y,p.z);
                    if(!ForestBlock(found)||SpeciesOf(found)!=TreeSpecies(kind))continue;
                    if(v.shape<0)score+=v.shape==-1?IsTrunk(found):IsCanopy(found);
                    else score+=int(BranchMesh(found))==FirstTreeLink+4*v.shape+int((v.dir+turn)&3);
                }
                if(score>matched[kind]){matched[kind]=score;specimens[kind]={x,y,z};}
            }
            if(SpeciesOf(b)==TreeSpecies::Cherry&&x>10&&z>10&&
               grove.Get(x,y+1,z)==b&&grove.Get(x,y+2,z)==b){
                int score=0;
                for(int dx=-4;dx<=9;++dx)for(int dz=-3;dz<=8;++dz){
                    const int ground=grove.At(x+dx,z+dz).height;
                    score+=std::abs(ground-y+1)+(IsTrunk(grove.Get(x+dx,ground+1,z+dz))?32:0);
                }
                for(int dz=1;dz<=5;++dz)if(IsSolid(grove.Get(x,y+1,z+dz)))score+=1000;
                if(score<best){best=score;cherry={x,y,z};}
            }
        }
    }
    require(cherry.y&&species[0]&&species[1]&&species[2],"all three new wild species grow");
    const Cell stump=cherry,cut{stump.x,stump.y+1,stump.z};
    std::filesystem::create_directories(directory);
    grove.recipe.mode=Mode::Creative;grove.player.flying=true;
    grove.player.x=stump.x+.5f;grove.player.z=stump.z+4.6f;grove.player.y=cut.y-1.1f;
    grove.player.yaw=0;grove.player.pitch=0;
    require(grove.Save(directory/"standing-cherry.realm"),"save playable forest fixture");
    VoxelWorld specimenGrove=grove;
    auto cherryLog=grove.Get(stump.x,stump.y,stump.z);
    require(grove.FellTree(cut,1,0)&&grove.Get(stump.x,stump.y,stump.z)==cherryLog,"natural tree leaves its stump");
    auto& falling=grove.fallingTrees.front();
    require(falling.cells.size()>10,"natural crown detached");
    require(std::all_of(falling.cells.begin(),falling.cells.end(),[&](auto n){
        auto live=grove.Get(n.cell.x,n.cell.y,n.cell.z);
        bool ok=ForestBlock(n.type)&&SpeciesOf(n.type)==TreeSpecies::Cherry&&live==Block::Air;
        if(!ok)std::cerr<<"tree cell "<<n.cell.x<<","<<n.cell.y<<","<<n.cell.z<<" detached "<<int(n.type)<<" live "<<int(live)<<"\n";
        return ok;
    }),"keeps exact wild blocks, isolated from neighbors");
    grove.player.x=stump.x+8.f;grove.player.y=stump.y+3.3f;grove.player.z=stump.z+13.f;
    grove.player.yaw=-.37f;grove.player.pitch=-.07f;
    for(int i=0;i<70;++i)grove.StepFallingTrees(1.f/60);
    require(grove.Save(directory/"falling-cherry.realm"),"save wild tree from the side");
    VoxelWorld gallery({"Woodland",Mode::Creative,138921,1,0,TerrainPreset::Superflat});
    gallery.GenerateRows(Side);
    for(int i=0;i<3;++i){
        auto p=specimens[i];
        require(matched[i]>int(forestPatterns[i+2].size())*.95f,"native tree uses authored Blender coordinates and oriented branch models");
        const auto habitat=specimenGrove.At(p.x,p.z).habitat;
        const Habitat habitats[]={Habitat::Rocky,Habitat::Forest,Habitat::Meadow};
        require(habitat==habitats[i],"authored tree grows in its own highland, forest or meadow habitat");
        auto base=specimenGrove.Get(p.x,p.y,p.z);
        require(specimenGrove.FellTree(p,1,0),"detach species specimen");
        int bx=61+i*15;
        gallery.Set({bx,-60,88},base);
        int forks=0,sprays=0;
        for(auto [c,b]:specimenGrove.fallingTrees.back().cells){
            gallery.Set({bx+c.x-p.x,-60+c.y-p.y,88+c.z-p.z},b);
            if(!ForestBlock(b)||SpeciesOf(b)!=TreeSpecies(i))continue;
            int part=ForestPart(b);forks+=part>=18&&part<26;sprays+=part>=30;
        }
        require(sprays>0&&(i==0||forks>0),"species grows tapered spray or branching crown");
    }
    gallery.player.x=77;gallery.player.y=-53;gallery.player.z=120;gallery.player.flying=true;
    gallery.player.yaw=0;gallery.player.pitch=0;gallery.calendarDay=4;gallery.dayTime=300;
    require(gallery.Save(directory/"forest-gallery.realm"),"save standing tree silhouettes");
    for(int run=0;run<3;++run){
        VoxelWorld w({"Felling",Mode::Survival,138921,1,1,TerrainPreset::Legacy});w.GenerateRows(Side);
        bool big=run==1,miss=run==2;
        int height=big?13:6;
        Block log=ForestPiece(big?TreeSpecies::Elder:TreeSpecies::Cherry,0);
        Block leaves=Block(int(log)+1),branch=Block(int(log)+3);
        for(int z=67;z<=77;++z)for(int x=60;x<=84;++x)w.Set({x,199,z},Block::Stone);
        for(int i=0;i<height;++i)w.Set({63,200+i,72},log);
        w.Set({63,197+height,71},branch);
        w.Set({63,197+height,70},leaves);
        for(int x=62;x<=64;++x)for(int z=71;z<=73;++z)w.Set({x,200+height,z},leaves);
        if(miss){
            auto pruned=w;
            require(!pruned.FellTree({63,197+height,71},0,-1),"branch uses ordinary mining");
            auto high=w;
            require(high.FellTree({63,199+height,72},-1,0),"highest trunk drops the crown");
            auto bareTip=w;
            for(int y=200+height;y<=202+height;++y)bareTip.Set({63,y,72},log);
            const Cell tip{63,202+height,72};
            require(bareTip.FellTree(tip,0,1)&&bareTip.fallingTrees.back().cells.size()==1&&
                bareTip.fallingTrees.back().cells.front().cell==tip,"bare top above foliage still falls");
            auto stumpFile=directory/"high-stump.realm";
            require(high.Save(stumpFile),"save tall stump with a leafy lower branch");
            VoxelWorld stumpWorld({});
            require(stumpWorld.Restore(stumpFile)&&!stumpWorld.FellTree({63,200,72},1,0),
                "cutting a tall stump after reload does not animate the lower branch");
            require(pruned.FellTree({63,201,72},1,0,true),"second trunk starts gradual item release");
            require(!pruned.FellTree({63,200,72},1,0),"remaining stump uses ordinary mining");
            for(int i=0;i<15;++i)pruned.StepFallingTrees(1.f/60);
            auto file=directory/"gradual-drops.realm";
            require(pruned.Save(file),"save partial gradual release");
            VoxelWorld reload({});require(reload.Restore(file),"restore gradual release");
            require(reload.fallingTrees.front().dropsOnly&&reload.fallingTrees.front().angle==0&&
                reload.fallingTrees.front().first>0,"partial release resumes upright");
            const auto expected=reload.drops.size()+reload.fallingTrees.front().cells.size()-reload.fallingTrees.front().first;
            for(int i=0;i<600&&!reload.fallingTrees.empty();++i)reload.StepFallingTrees(1.f/60);
            require(reload.fallingTrees.empty()&&reload.drops.size()==expected,"all remaining drops released exactly once");
            auto building=w;
            building.Set({90,205,90},log);building.Set({90,206,90},log);
            require(!building.FellTree({90,205,90},1,0),"ordinary timber construction stays in place");
        }
        w.player.x=67.45f;w.player.z=miss?75.5f:72.5f;w.player.y=200.f;
        require(w.FellTree({63,200,72},1,0),"fells constructed tree spanning chunk border");
        auto total=w.fallingTrees.front().cells.size();
        auto& released=w.fallingTrees.front().cells;
        auto group=[](TreeCell n){return IsTrunk(n.type)?0:IsCanopy(n.type)?2:1;};
        require(std::is_sorted(released.begin(),released.end(),[&](auto a,auto b){return group(a)<group(b);})
            &&released.front().cell==Cell{63,201,72},"release starts above the cut and runs from trunk through branches to leaves");
        std::map<Block,int> wanted,got;
        for(auto n:w.fallingTrees.front().cells)++wanted[n.type];
        require(total==height+10&&wanted[branch]==1&&wanted[leaves]==10,"keeps every upper log, exact branch and ten leaf blocks");
        for(int i=0;i<40;++i)w.StepFallingTrees(1.f/60);
        auto& t=w.fallingTrees.front();
        auto a=t.Center({63,201,72}),b=t.Center({63,200+height,72});
        require(std::abs(std::hypot(a[0]-b[0],a[1]-b[1])-(height-1))<.001f&&!t.landed&&w.drops.empty(),"rigid distances before impact, no premature drops");
        if(miss){
            auto path=directory/"falling-tree.realm";
            require(w.Save(path),"save in flight");
            VoxelWorld restored({});require(restored.Restore(path),"restore in flight");
            require(restored.fallingTrees.size()==1&&restored.fallingTrees[0].cells.size()==total&&
                restored.fallingTrees[0].angle==t.angle,"preserves shape and angle");
            w=std::move(restored);
        }
        bool partial=false;
        for(int i=0;i<1200&&!w.fallingTrees.empty();++i){
            w.StepFallingTrees(1.f/60);
            if(!w.drops.empty()&&w.drops.size()<total){
                require(w.fallingTrees.front().landed,"drops occur only after ground contact");
                if(!partial&&miss){
                    auto after=directory/"grounded-tree.realm";
                    require(w.Save(after),"save while dropping blocks");
                    VoxelWorld resumed({});require(resumed.Restore(after)&&resumed.fallingTrees.front().first==w.fallingTrees.front().first&&
                        resumed.fallingTrees.front().slide==w.fallingTrees.front().slide&&resumed.fallingTrees.front().spin==w.fallingTrees.front().spin,"restores next piece and active ground motion");
                    w=std::move(resumed);
                }
                partial=true;
            }
        }
        for(auto d:w.drops)got[d.kind]+=d.amount;
        require(w.fallingTrees.empty()&&partial&&got==wanted,"release one matching item per block");
        require(miss?w.player.health==100:big?w.player.health==0:w.player.health>0&&w.player.health<100,"crush damage reflects contact and tree size");
    }
    for(bool downhill:{false,true}){
        VoxelWorld slope({"Slope",Mode::Creative,3,1,0,TerrainPreset::Superflat});
        slope.GenerateRows(Side);
        for(int x=38;x<=62;++x)for(int z=46;z<=50;++z){
            int top=45+(downhill?-1:1)*std::clamp((x-42)/3,0,4);
            for(int y=39;y<=top;++y)slope.Set({x,y,z},Block::Stone);
        }
        for(int y=46;y<60;++y)slope.Set({42,y,48},Block::Wood);
        slope.Set({42,60,48},Block::Leaves);
        slope.Set({43,59,48},Block::Leaves);
        for(int y=47;y<=60;++y)slope.Set({47,y,48},Block::Wood);
        slope.Set({47,61,48},Block::Leaves);
        require(slope.FellTree({42,47,48},1,0),"cut elevated trunk toward neighboring tree");
        auto& tree=slope.fallingTrees.front();
        for(int i=0;i<12;++i)slope.StepFallingTrees(1.f/60);
        require(tree.lift<-.20f&&tree.angle<.25f&&!tree.landed,"unhinged cut descends immediately");
        for(int i=0;i<360&&!tree.landed;++i)slope.StepFallingTrees(1.f/60);
        std::cout<<"Slope touchdown: downhill="<<downhill<<" angle="<<tree.angle<<" landed="<<tree.landed<<"\n";
        require(tree.landed&&tree.angle>(downhill?1.65f:1.f)&&tree.angle<(downhill?2.21f:1.55f),"rests along the incline through adjacent tree");
        require(slope.Get(47,52,48)==Block::Wood&&slope.Get(47,61,48)==Block::Leaves&&slope.drops.empty(),"neighbor stands and drops wait for landing");
        float clearance=100;
        for(auto piece:tree.cells){
            auto c=tree.Center(piece.cell);
            for(float probe:{-.28f,.28f}){
                int x=int(std::floor(c[0]+probe)),y=45+(downhill?-1:1)*std::clamp((x-42)/3,0,4);
                clearance=std::min(clearance,c[1]-(IsCanopy(piece.type)?.36f:.5f*(std::abs(std::cos(tree.angle))+std::sin(tree.angle)))-(y+1));
            }
        }
        require(std::abs(clearance)<.12f,"fallen timber rests directly on the terrain");
        for(int i=0;i<90&&!tree.first;++i)slope.StepFallingTrees(1.f/60);
        require(tree.first>0,"dismantling started before support was removed");
        const auto tip=tree.cells.back().cell;
        const float before=tree.Center(tip)[1];
        const float settledAngle=tree.angle;
        slope.Set({42,46,48},Block::Air);
        for(int x=38;x<=62;++x)for(int z=46;z<=50;++z)for(int y=39;y<=50;++y)slope.Set({x,y,z},Block::Air);
        for(int i=0;i<24;++i)slope.StepFallingTrees(1.f/60);
        require(!slope.fallingTrees.empty()&&tree.Center(tip)[1]<before-.3f&&tree.slide==0&&tree.angle==settledAngle,"remaining crown falls under gravity while shedding after touchdown");
    }
    std::cout<<"PASS: fir, elderwood and cherry growth, rigid felling across chunks, matching drops, crushing, safe flank and save/load.\n";
}
static void environmentTrials(const std::filesystem::path& dir){
    VoxelWorld w({"Thermal basin",Mode::Creative,12,1,0,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    Cell grass{45,-61,48},lid{45,-60,48},other{46,-61,48};
    w.Set(lid,Block::Stone);w.Set({46,-60,48},Block::Stone);
    for(int i=0;i<40;++i)w.Flow();
    require(w.Get(grass.x,grass.y,grass.z)==Block::Grass,"covered grass has a delay");
    w.Set({other.x,other.y+1,other.z},Block::Air);
    w.Set({48,-58,49},Block::Stone);
    require(w.AddLava({48,-56,49},12)==12,"place finite lava");
    require(w.Save(dir/"thermal.realm"),"save decay and lava");
    VoxelWorld restored({});require(restored.Restore(dir/"thermal.realm"),"restore decay and lava");
    require(restored.Lava({48,-56,49})==12,"partial lava volume survives reload");
    for(int i=0;i<40;++i)restored.Flow();
    require(restored.Get(grass.x,grass.y,grass.z)==Block::Soil&&restored.Get(other.x,other.y,other.z)==Block::Grass,"covered grass decays and uncovered grass survives");
    int mass=0,spread=0;
    for(int z=41;z<=57;++z)for(int x=40;x<=56;++x)for(int y=-60;y<=-56;++y){
        int n=restored.Lava({x,y,z});mass+=n;if(n&&y<-56)++spread;
    }
    require(mass==12&&spread>1,"lava flows down and sideways conserving volume");
    Cell source{68,-57,68};
    require(restored.AddLava(source,10)==10&&restored.Set(source,Block::Stone),"solid displaces a partial lava cell");
    int displaced=0;
    for(auto d:std::array<Cell,6>{{{0,-1,0},{0,1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}}})
        displaced+=restored.Lava({source.x+d.x,source.y+d.y,source.z+d.z});
    require(displaced==10,"placing a block conserves displaced lava");
    require(restored.AddLava({70,-59,70},8)==8&&restored.AddWater({70,-58,70},16)==16,"water above lava");
    restored.Flow();
    require(restored.Get(70,-59,70)==Block::Stone&&restored.Lava({70,-59,70})==0,"water cools lava to rock");
    auto& p=w.player;p.x=48.5f;p.y=-56.f;p.z=49.5f;
    w.StepTemperature(.5f);require(p.health==100&&p.bodyTemperature==37,"creative immune to lava");
    for(auto mode:{Mode::Survival,Mode::Adventure}){
        w.recipe.mode=mode;p.health=100;p.thermalDamage=0;p.bodyTemperature=37.f;
        for(int i=0;i<4;++i)w.StepTemperature(.5f);
        require(p.health<100&&p.bodyTemperature>39&&p.ThermalStress()>0,"hot exposure and contact damage");
    }
    p.x=48.8f;p.z=49.5f;p.y=-57.2f;p.health=100;p.bodyTemperature=37.f;
    w.StepTemperature(.5f);require(p.health<100,"lava touching the upper body burns the traveler");
    p.x=50.5f;p.y=-56.f;p.bodyTemperature=37.f;p.health=100;
    for(int i=0;i<18;++i)w.StepTemperature(.5f);
    require(p.bodyTemperature>37.5f,"a nearby lava cell heats without contact");
    p.x=58.5f;p.z=58.5f;p.y=-59.f;p.bodyTemperature=37;p.health=100;
    w.calendarDay=28;
    for(int y=-60;y<=-40;++y)w.AddWater({58,y,58},Full);
    for(int i=0;i<140;++i)w.StepTemperature(.5f);
    require(p.bodyTemperature<34.3f&&p.health<100,"deep water chills the traveler and drains health");
    float cold=p.bodyTemperature;w.Save(dir/"thermal-body.realm");
    require(restored.Restore(dir/"thermal-body.realm")&&std::abs(restored.player.bodyTemperature-cold)<.001f,"body temperature survives reload");
    float springRain=0,winterRain=0,summerStorm=0,winterStorm=0;
    for(int t=0;t<4000;t+=4){
        springRain+=FrontAt(12,50,50,t,.5f).precipitation;
        auto winter=FrontAt(12,50,50,t,3.5f);winterRain+=winter.precipitation;winterStorm+=winter.storm;
        summerStorm+=FrontAt(12,50,50,t,1.5f).storm;
    }
    require(springRain>winterRain&&summerStorm>winterStorm,"regional rain and storms respond to season");
    std::cout<<"PASS: grass decay, seasonal fronts, lava transport, thermal damage and saves.\n";
}
static void waterSeamTrial(){
    VoxelWorld world({"Water seam",Mode::Creative,42,1,0,TerrainPreset::Superflat});
    world.GenerateRows(Side);
    constexpr int y=100,z=31;
    for(int x=30;x<=33;++x){
        world.Set({x,y-1,z},Block::Stone);
        world.Set({x,y,z-1},Block::Stone);
        world.Set({x,y,z+1},Block::Stone);
    }
    for(int x:{30,32,33})require(world.Set({x,y,z},Block::Stone),"channel wall");
    require(world.AddWater({31,y,z},Full)==Full,"fill enclosed channel");
    world.Flow();
    require(world.Water(31,y,z)==Full,"water stays behind closed wall");
    require(world.Set({32,y,z},Block::Air),"open wall across chunk seam");
    for(int i=0;i<8;++i)world.Flow();
    require(world.Water(32,y,z)==Full/2&&world.Water(31,y,z)==Full/2,"water crosses opened seam and settles evenly");
    std::cout<<"PASS: removing a wall across the chunk seam redistributes the original water volume.\n";
}
int main(int argc,char** argv) try {
    if(argc==3&&std::string_view(argv[2])=="overworld"){std::filesystem::create_directories(argv[1]);overworldTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="water-seam"){waterSeamTrial();return 0;}
    if(argc==3&&std::string_view(argv[2])=="fish"){std::filesystem::create_directories(argv[1]);fishTrials(argv[1]);chatTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="trees"){treeFallTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="mining"){std::filesystem::create_directories(argv[1]);miningTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="shapes"){blockShapeTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="workshop"){workshopTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="held-poses"){
        auto dir=std::filesystem::absolute(argv[1]);
        std::filesystem::create_directories(dir);
        heldItemTrials(dir);sharedGripTrial(dir);return 0;
    }
    if(argc==3&&std::string_view(argv[2])=="weather"){std::filesystem::create_directories(argv[1]);mistTrials();weatherTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="orbit"){std::filesystem::create_directories(argv[1]);orbitTrials(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="islands"){CheckSkyIslands(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="dragons"){CheckDragons(argv[1]);return 0;}
    if(argc==3&&std::string_view(argv[2])=="goblins"){CheckGoblins(argv[1]);return 0;}
    if(argc!=2)return 2;
    waterSeamTrial();
    std::filesystem::create_directories(argv[1]);
    CheckSkyIslands(argv[1]);
    fishTrials(argv[1]);
    CheckDragons(argv[1]);
    heldItemTrials(argv[1]);
    CheckGoblins(argv[1]);
    orbitTrials(argv[1]);environmentTrials(argv[1]);seasonTrials(argv[1]);glacialTerrainTrials(argv[1]);treeFallTrials(argv[1]);chatTrials(argv[1]);mistTrials();weatherTrials(argv[1]);vortexTrials(argv[1]);
    blockShapeTrials(argv[1]);workshopTrials(argv[1]);miningTrials(argv[1]);overworldTrials(argv[1]);
    VoxelWorld garden({"Grass catalogue",Mode::Creative,137,1,1,TerrainPreset::Legacy});garden.GenerateRows(Side);
    require(garden.player.Count()==0,"new creative inventory is empty");
    equipmentTrials(garden,argv[1]);
    for(int i=OriginalPlants;i<PlantCount;++i){
        Block plant=PlantBlock(i);
        require(IsPlant(plant)&&!IsSolid(plant)&&PlantIndex(plant)==i,"grass variant is passable");
        Cell base{30+i,250,30},tip{base.x,base.y+1,base.z};
        require(garden.Set({base.x,base.y-1,base.z},Block::Grass),"root bed for planted grass");
        require(garden.Set(tip,Block::Stone),"grass headroom fixture");
        require(garden.Set(base,plant)!=TallGrass(plant),"authored grass fits headroom");
        if(TallGrass(plant)){
            require(garden.Set(tip,Block::Air)&&garden.Set(base,plant),"tall grass placement");
            require(garden.Set(tip,Block::Air)&&garden.Get(base.x,base.y,base.z)==CutGrass(plant),"cut tall grass back to its short form");
            require(garden.Set(base,plant)&&garden.Set(tip,Block::Stone)&&garden.Get(base.x,base.y,base.z)==Block::Air,"replace upper cell");
            require(!garden.Set({base.x,Ceiling,base.z},plant),"tall grass at build limit");
        }
    }
    attachmentTrials(argv[1]);
    lightingInvalidationTrials();
    VoxelWorld w({"Test valley",Mode::Survival,138921,1,1,TerrainPreset::Legacy});while(!w.Ready())w.GenerateRows(7);
    Cell chamber=caveTrials(w);
    w.player.x=chamber.x+.5f;w.player.y=chamber.y+1;w.player.z=chamber.z+.5f;
    auto caveFile=std::filesystem::path(argv[1])/"underground.realm";
    require(w.Save(caveFile),"save player inside a cave");VoxelWorld caveCopy({});
    require(caveCopy.Restore(caveFile)&&caveCopy.CaveAir(chamber.x,chamber.y,chamber.z),"restore player and carved terrain inside a cave");
    std::cout<<"PASS: save and restore while underground."<<std::endl;
    std::array<int,5> regions{};int low=Ceiling,high=Bottom;int64_t fingerprint=0;
    for(int z=0;z<Side;++z)for(int x=0;x<Side;++x){auto col=w.At(x,z);regions[int(col.region)]++;low=std::min(low,int(col.height));high=std::max(high,int(col.height));fingerprint+=int64_t(col.height)*(1+z*Side+x);
        require(w.Get(x,Bottom,z)==Block::Bedrock&&w.Get(x,Bottom+1,z)==Block::Deep,"deep layers");}
    require(std::all_of(regions.begin(),regions.end(),[](int n){return n>0;}),"biomes");
    require(!w.Set({1,-301,1},Block::Stone)&&!w.Set({1,301,1},Block::Stone)&&!w.Set({1,-300,1},Block::Air),"vertical bounds");
    require(w.Set({8,300,8},Block::Stone)&&w.Set({8,300,8},Block::Air),"ceiling block");
    bool foundRiverFlow=false;
    for(int z=2;z<Side-2&&!foundRiverFlow;++z)for(int x=46;x<90;++x)
        if(w.Current(x,RiverCellY,z)[2]>.20f){foundRiverFlow=true;break;}
    require(foundRiverFlow,"generated river carries current before a block is edited");
    const int floor=200;
    for(int z=40;z<=44;++z)for(int x=40;x<=44;++x){w.Set({x,floor,z},Block::Stone);
        if(x==40||x==44||z==40||z==44)w.Set({x,floor+1,z},Block::Stone);}
    auto mass=w.Volume();require(w.AddWater({42,204,42},Full)==Full,"pour");
    require(w.AddWater({42,204,42},Full)==0&&w.AddWater({42,200,42},Full)==0,"capacity");
    for(int n=0;n<42;++n){w.Flow();require(w.Volume()==mass+Full,"mass conservation");}
    require(!w.Water(42,204,42)&&w.Water(41,201,42)>0,"gravity and spread");
    int filled=0;for(int z=41;z<=43;++z)for(int x=41;x<=43;++x)filled+=w.Water(x,201,z);require(filled==Full,"sealed basin");
    require(w.Set({42,floor,42},Block::Air),"open drain");for(int i=0;i<12;++i)w.Flow();
    int inBasin=0;for(int z=41;z<=43;++z)for(int x=41;x<=43;++x)inBasin+=w.Water(x,201,z);
    require(inBasin<Full&&w.Volume()==mass+Full,"water reacts to excavations");
    require(w.AddWater({50,210,50},13)==13,"water for displacement");auto before=w.Volume();
    require(w.Set({50,210,50},Block::Stone)&&w.Volume()==before&&!w.Water(50,210,50),"solid displaces water conservatively");
    for(Cell d:{Cell{1,0,0},Cell{-1,0,0},Cell{0,1,0},Cell{0,-1,0},Cell{0,0,1},Cell{0,0,-1}})w.Set({55+d.x,210+d.y,55+d.z},Block::Stone);
    require(w.AddWater({55,210,55},16)==16,"sealed water");
    before=w.Volume();require(!w.Set({55,210,55},Block::Stone)&&w.Volume()==before&&w.Water(55,210,55)==16,"sealed displacement is atomic");
    require(w.Set({50,202,50},Block::Mud)&&w.Set({51,202,50},Block::Gravel),"editable riverbank materials");
    {
        VoxelWorld frontier({"Frontier",Mode::Survival,95431,1,2,TerrainPreset::Legacy});frontier.GenerateRows(Side);
        auto far=frontier.ScenerySnapshot({-6,13});far.GenerateScenery();
        frontier.StreamAround(-84.5f,217.5f);
        for(int z=13*Chunk;z<14*Chunk;++z)for(int x=-6*Chunk;x<-5*Chunk;++x){
            require(far.At(x,z).height==frontier.At(x,z).height,"block-scale streaming uses exact procedural heights");
            for(int y=far.At(x,z).height;y<=far.At(x,z).height+24;++y){
                auto a=far.Get(x,y,z),b=frontier.Get(x,y,z);
                if(a!=b)std::cerr<<"scenery mismatch at "<<x<<","<<y<<","<<z<<": "<<int(a)<<" vs "<<int(b)<<"\n";
                require(a==b,"worker scenery matches generated in-world blocks");
            }
        }
        auto chart=far.SurveySurface({-6,13});
        for(int z=0;z<Chunk;++z)for(int x=0;x<Chunk;++x){int h;auto block=frontier.MapSurface(-6*Chunk+x,13*Chunk+z,h);
            auto sample=chart[(z+SurveyHalo)*SurveyWidth+x+SurveyHalo];require(sample.surface==h&&sample.block==block,"map matches loaded scene material and exact canopy height");
        }
        Cell placed{-85,209,217};
        require(frontier.Explored(placed.x,placed.z)&&VoxelWorld::Decode(VoxelWorld::Key(placed.x,placed.y,placed.z))==placed,"signed streamed cells");
        require(frontier.Set({placed.x,placed.y-1,placed.z},Block::Sand),"pond bottom");
        require(!frontier.Set(placed,Block::Flower)&&!frontier.Set(placed,Block::Pondweed),"sand excludes meadow flowers and dry pondweed");
        require(frontier.AddWater(placed,Full)==Full&&frontier.Set(placed,Block::Pondweed),"submerged pondweed rooted in sand");
        require(frontier.Set(placed,Block::Air)&&frontier.Water(placed.x,placed.y,placed.z)==Full,"harvest water plant");
        frontier.player.x=-84.5f;frontier.player.z=217.5f;frontier.player.y=210;
        auto path=std::filesystem::path(argv[1])/"frontier.realm";require(frontier.Save(path),"save frontier");
        VoxelWorld copy({});require(copy.Restore(path)&&copy.Explored(-85,217)&&copy.Volume()==frontier.Volume()&&copy.player.x<0,"restore generated frontier and water");
        Cell source{62,185,63};frontier.Set({62,184,63},Block::Stone);
        for(auto wall:{Cell{61,185,63},Cell{62,185,62},Cell{62,185,64}})frontier.Set(wall,Block::Stone);
        frontier.AddWater(source,Full);frontier.Flow();require(frontier.Current(62,185,63)[0]>0,"current follows open channel");
        frontier.player={};frontier.player.x=62.5f;frontier.player.y=185.001f;frontier.player.z=63.5f;
        PlayerMotion drift;for(int i=0;i<25;++i)drift.Update(frontier,{},1.f/120);
        require(frontier.player.x>62.54f,"water pushes an idle swimmer");
        std::cout<<"PASS: negative chunks, water plants, current, frontier save and restore.\n";
    }
    {
        w.Set({62,200,64},Block::Sand);w.Set({63,200,64},Block::Mud);
        FootEffects feet;
        std::array<SoleContact,2> soles={SoleContact{{62.88f,201.003f,64.5f},-.12f},SoleContact{{63.12f,201.003f,64.5f},.12f}};
        auto check=[&](Block left,Block right){
            feet.Step(w,soles,0,true,1.f/60);
            if(feet.Contacts()!=std::array<Block,2>{left,right})
                std::cerr<<"sole expected "<<int(left)<<","<<int(right)<<" found "<<int(feet.Contacts()[0])<<","<<int(feet.Contacts()[1])<<"\n";
            require(feet.Contacts()==std::array<Block,2>{left,right},"independent sole contact");
        };
        check(Block::Sand,Block::Mud);check(Block::Air,Block::Air);
        soles[0].point.y+=.22f;check(Block::Air,Block::Air);
        soles[0].point.y-=.22f;check(Block::Sand,Block::Air);
        soles[1].point.y+=.22f;check(Block::Air,Block::Air);
        soles[1].point.y-=.22f;check(Block::Air,Block::Mud);
        std::cout<<"PASS: both standing soles, independently lifted and replanted feet.\n";
    }
    {
        VoxelWorld grove({"Boughs",Mode::Survival,138921,1,2,TerrainPreset::Legacy});grove.GenerateRows(Side);
        int boughs=0,roots=0,forks=0,twigForks=0;Cell legacyWater{};
        std::array<int,2> joined{};
        constexpr int dx[]={1,0,-1,0},dz[]={0,-1,0,1};
        for(int ch=0;ch<Grid*Grid;++ch)for(auto k:grove.Extras(ch)){
            auto c=VoxelWorld::Decode(k);auto b=grove.Get(c.x,c.y,c.z);
            if(TreePart(b)){if(!IsRoot(b)){++boughs;legacyWater=c;}else ++roots;}
            int id=int(b)-FirstTreeLink;if(id<0)continue;
            int shape=id/4,stage=shape/9%3,dir=id%4,turn=shape/3%3-1,out=(dir+turn+4)%4;
            if(shape>=56){
                if(shape<58){int arm=(dir+(shape==56?3:1))%4;
                    if(grove.Get(c.x+dx[dir],c.y,c.z+dz[dir])==TwigTip(dir)&&grove.Get(c.x+dx[arm],c.y,c.z+dz[arm])==TwigTip(arm))++twigForks;}
                continue;
            }
            if(shape>=54){
                int arm=(dir+(shape==54?3:1))%4;
                auto terminal=[&](int d){int id=int(grove.Get(c.x+dx[d],c.y,c.z+dz[d]))-FirstTreeLink;return id>=72&&id<108&&id%4==d;};
                if(terminal(dir)&&terminal(arm))++forks;
                continue;
            }
            if(stage<2){
                int next=int(grove.Get(c.x+dx[out],c.y+shape%3-1,c.z+dz[out]))-FirstTreeLink;
                if(next>=0&&next%4==out&&next/36%3==stage+1&&next/108==id/108)++joined[IsRoot(b)];
            }
        }
        require(joined[0]>100&&joined[1]>50,"both tree paths join successive size classes in generated terrain");
        require(forks>5&&twigForks>5,"generated secondary forks feed two thinner twigs in different blocks");
        require(boughs>0&&roots>0,"mature trees carry branches and buttress roots");
        auto legacy=std::filesystem::path(argv[1])/"legacy-tree-water.realm";
        {
            std::ofstream fixture(legacy);
            fixture<<"ASHEN_WORLD_2\n\"Grove\" 0 138921 1 2\n80.5 18 104.5 0 0 0 100 0\n0 1 0 0";
            for(int i=0;i<BeltSlots;++i)fixture<<" 0 0";
            fixture<<'\n'<<VoxelWorld::Key(legacyWater.x,legacyWater.y,legacyWater.z)<<" 12\n";
        }
        VoxelWorld old({});require(old.Restore(legacy)&&old.Water(legacyWater.x,legacyWater.y,legacyWater.z)==12&&!IsSolid(old.Get(legacyWater.x,legacyWater.y,legacyWater.z)),"saved water wins over newly generated branches");
        grove.Set({89,199,85},Block::Sand);grove.Drop({89,202,85},Block::BranchW);
        for(int i=0;i<180;++i)grove.StepDrops(1.f/60);
        require(grove.drops.size()==1&&std::abs(grove.drops[0].y-200.005f)<.03f,"placed drop rests on surface");
        auto path=std::filesystem::path(argv[1])/"loose.realm";grove.Chart(53);require(grove.Save(path),"save drops");
        VoxelWorld resumed({});require(resumed.Restore(path)&&resumed.drops.size()==1&&resumed.drops[0].kind==Block::BranchW&&resumed.charted==grove.charted,"restore exact dropped variant and survey");
        auto d=resumed.drops.front();resumed.player.x=d.x;resumed.player.y=d.y;resumed.player.z=d.z;
        resumed.player.x+=1.85f;
        require(resumed.StepDrops(.08f)==0&&resumed.drops.size()==1&&resumed.drops[0].x>d.x+.03f&&resumed.drops[0].y>d.y,"visible pickup flight before inventory changes");
        require(resumed.StepDrops(.8f)==1&&resumed.drops.empty()&&resumed.player.belt[0].type==Block::BranchE,"pickup from almost two blocks away");
        resumed.player.pack[0]={Block::Sand,12};
        require(resumed.TossSlot(9,1)&&resumed.player.pack[0].amount==11,"Q removes one");
        require(resumed.TossSlot(9,11)&&!resumed.player.pack[0].amount&&!resumed.TossSlot(9,1),"outside drop removes a stack once");
        require(resumed.Save(path)&&resumed.Restore(path)&&resumed.drops.size()==2&&resumed.drops.back().amount==11,"restore thrown stacks");
        auto& stackDrop=resumed.drops.back();
        stackDrop.x=resumed.player.x;stackDrop.y=resumed.player.y+resumed.player.Height()*.55f-.15f;stackDrop.z=resumed.player.z;
        require(!resumed.StepDrops(.01f),"thrown stack pickup delay");
        for(int slot=0;slot<TotalSlots;++slot)resumed.player.Slot(slot)={Block::Stone,StackLimit};
        resumed.player.pack[0]={Block::Sand,StackLimit-3};
        stackDrop.age=2;
        std::vector<Stack> receipts;
        require(resumed.StepDrops(.01f,&receipts)==3&&resumed.drops.back().amount==8&&receipts.size()==1&&
                receipts.front().amount==3&&receipts.front().type==InventoryItem(resumed.drops.back().kind),"notify only the portion that fit in inventory");
        resumed.player.pack[1]={};
        require(resumed.StepDrops(.01f)==8&&resumed.player.pack[1].amount==8,"pick up the remainder");
        resumed.drops.clear();
        auto& p=resumed.player;
        p.x=-19.5f;p.y=200.f;p.z=30.5f;
        for(int x=-21;x<=-14;++x)for(int z=29;z<=32;++z)resumed.Set({x,199,z},Block::Stone);
        resumed.drops={{Block::MeadowGrass,-16.15f,200.005f,30.5f,0,0,0,3,63},
                       {Block::MeadowGrass,-15.85f,200.005f,30.5f,0,0,0,3,6},
                       {Block::Flower,-16.f,200.005f,30.5f,0,0,0,3,2},
                       {Block::MeadowGrass,-17.85f,200.005f,32.5f,0,0,0,3,4}};
        resumed.StepDrops(.26f);
        require(resumed.drops.size()==4 && resumed.drops[0].amount==64 && resumed.drops[1].amount==5 &&
                resumed.drops[2].kind==Block::Flower && resumed.drops[2].amount==2 && resumed.drops[3].amount==4,
                "merge exact IDs across chunk seam within local cells, retain overflow and distant drops");
        require(resumed.Save(path)&&resumed.Restore(path)&&resumed.drops[0].amount==64&&resumed.drops[1].amount==5,"restore merged stack counts");
        for(int slot=0;slot<TotalSlots;++slot)p.Slot(slot)={Block::Stone,StackLimit};
        p.x=-17.15f;
        resumed.StepDrops(.4f);
        require(resumed.drops.size()==4 && std::abs(resumed.drops[0].x+16.15f)<.001f,"full bag leaves drop on ground");
        p.pack[0]={};p.x=-18.20f;
        resumed.StepDrops(.4f);
        require(std::abs(resumed.drops[0].x+16.15f)<.001f,"drop outside two blocks stays put");
        resumed.Set({-18,200,30},Block::Stone);resumed.Set({-18,201,30},Block::Stone);
        p.x=-18.1f;
        resumed.StepDrops(.4f);
        require(std::abs(resumed.drops[0].x+16.15f)<.001f,"wall blocks attraction within reach");
        p.pack[0]={};resumed.drops.clear();
        Cell base{-16,203,30};
        for(auto b:{SlabFor(Block::Stone),StairState(FirstStair,0,false),StairState(FirstStair,0,true)}){
            resumed.Set(base,b);
            for(float u:{.25f,.75f}){
                float x=base.x+u,z=base.z+.25f;
                float top=base.y+BlockSurface(b,u,.25f);
                p.x=x;p.y=top;p.z=z+4;
                resumed.drops={{Block::Wood,x,top+.42f,z,0,0,0,2}};
                resumed.StepDrops(.6f);
                require(std::abs(resumed.drops[0].y-top)<.001f,"loose item settles on actual tread");
                require(resumed.ClearDropPath({p.x,p.y+p.Eye(),p.z},{x,top+.16f,z}),"holo line reaches settled item");
                p.z=z+1.5f;
                require(resumed.StepDrops(1.f)==1&&resumed.drops.empty(),"attraction and pickup above either tread or slab");
            }
        }
        require(resumed.ClearDropPath({-16.4f,203.25f,30.25f},{-15.75f,203.25f,30.25f})&&
                !resumed.ClearDropPath({-16.4f,203.25f,30.25f},{-15.25f,203.25f,30.25f}),"clear below overhang, blocked by stair riser");
        resumed.Set(base,SlabFor(Block::Grass));
        p.z=36;
        resumed.drops={{Block::Wood,-15.75f,203.505f,30.25f,0,0,0,2,3},{Block::Wood,-15.25f,203.505f,30.75f,0,0,0,2,2}};
        resumed.StepDrops(.25f);
        require(resumed.drops.size()==1&&resumed.drops[0].amount==5,"merge drops across top of a slab");
        std::cout<<"PASS: "<<boughs<<" branches, "<<roots<<" roots, ground contact, persistent items and pickup.\n";
    }
    {
        VoxelWorld state(w.recipe);state.GenerateRows(Side);auto& p=state.player;
        require(p.SpendMana(37)&&!p.SpendMana(80)&&p.mana==63,"mana spending");
        p.hunger=40;p.belt[0]={CactusFruit,2};p.selected=0;
        require(p.EatSelected()&&p.hunger==64&&p.belt[0].amount==1,"consume one fruit");
        for(int i=0;i<4;++i)p.fittings[i]={GearItem(WornKinds[i]),1};
        require(p.Armor()==20,"armor from worn gear");p.Hit(20);require(p.health==92,"armor reduces damage");
        p.GainExperience(227);p.stamina=23;
        auto path=std::filesystem::path(argv[1])/"vitals.realm";
        state.drops={{Block::Wood,p.x+5000,100,p.z,0,0,0,DropLifetime-1,2}};
        require(state.Save(path),"save resources");VoxelWorld copy({});
        require(copy.Restore(path)&&copy.player.mana==63&&copy.player.hunger==64&&copy.player.Level()==3&&copy.player.experience==227&&copy.player.stamina==23&&copy.player.Armor()==20,"restore all resources");
        copy.StepDrops(.5f);require(copy.drops.size()==1,"drop kept before expiry");
        copy.StepDrops(.5f);require(copy.drops.empty(),"remote stack expires at five minutes");
        std::ifstream original(path);std::string legacy,line;
        while(std::getline(original,line))if(!line.starts_with("vitals "))legacy+=line+"\n";
        original.close();std::ofstream(path,std::ios::trunc)<<legacy;
        require(copy.Restore(path)&&copy.player.experience==0&&copy.player.stamina==100&&copy.player.hunger==100&&copy.player.mana==100,"legacy vitals defaults");
    }
    {
        auto stairs=StairItem(4);Cell p{63,205,64};
        require(w.Set(p,StairState(stairs,0,false)),"place east stairs");
        require(w.Set({64,205,64},StairState(StairItem(0),1,false))&&StairCorner(w.Get(63,205,64))==StairShape::OuterLeft,"outer corner across chunk border");
        require(w.Set({64,205,64},Block::Air)&&StairCorner(w.Get(63,205,64))==StairShape::Straight,"remove stair restores straight");
        require(w.Set({62,205,64},StairState(stairs,3,false))&&StairCorner(w.Get(63,205,64))==StairShape::InnerRight,"inner right stair");
        require(w.Set({62,205,64},StairState(stairs,3,true))&&StairCorner(w.Get(63,205,64))==StairShape::Straight,"half separates stair corners");
        for(int dir=0;dir<4;++dir)for(int shape=0;shape<5;++shape)for(bool top:{false,true}){
            Block b=StairState(stairs,dir,top,StairShape(shape));int raised=0;
            for(float x:{.25f,.75f})for(float z:{.25f,.75f}){
                bool high=StairRaised(b,x,z);raised+=int(high);
                require(BlockSurface(b,x,z)==(top||high?1.f:.5f)&&BlockBottom(b,x,z)==(top&&!high?.5f:0.f),"stair half occupancy");
            }
            require(raised==(shape==0?2:shape<=2?3:1),"stair corner footprint");
        }
        for(int i=0;i<9;++i)w.Set({100+i,199,73},Block::Stone);
        for(int i=0;i<3;++i)w.Set({102+i,200+i,73},StairState(stairs,0,false));
        auto& walker=w.player;walker=Traveler{};walker.x=101.35f;walker.y=200;walker.z=73.5f;walker.yaw=1.5707963f;
        PlayerMotion climb;for(int tick=0;tick<48;++tick)climb.Update(w,{1},1.f/60);
        require(walker.x>104.4f&&walker.y>=202.98f,"walk up successive stairs without jumping");
        auto file=std::filesystem::path(argv[1])/"stairs.realm";require(w.Save(file),"stair save");
        VoxelWorld restored({});require(restored.Restore(file)&&restored.Get(62,205,64)==w.Get(62,205,64),"inverted stair save round trip");
        require(w.PlaceTimber({91,200,75},{90,200,75},Block::BranchE,0),"attach branch east");
        require(w.PlaceTimber({91,200,74},{91,200,75},Block::BranchE,1),"turn north");
        require(w.Get(91,200,75)==TreeLink(false,0,1,0,0)&&w.Get(91,200,74)==TreeLink(false,1,0,0,1),"branch sockets turn toward child");
        require(w.PlaceTimber({91,201,75},{91,200,75},Block::BranchE,0)&&IsTimberJoint(w.Get(91,200,75))&&(TimberMask(w.Get(91,201,75))&32),"vertical branch connects both cells");
        std::cout<<"PASS: stair corners, eight placements, half-step walking, saves and branch connections.\n";
    }
    {
        // Two neighbouring canopy cores across a chunk seam. Opening one face
        // releases that cell immediately, including when the neighbour is solid stone.
        for(int x=62;x<=65;++x)for(int y=214;y<=216;++y)for(int z=62;z<=64;++z)
            w.Set({x,y,z},x%2?Block::Leaves:Block::Pine);
        auto clear=[&](int x){return PlayerMotion::ClearBody(w,x+.5f,215.1f,63.5f,.15f,.55f);};
        require(!clear(63)&&!clear(64)&&clear(62),"outer leaves yield, adjacent leaf cores collide");
        w.Set({63,216,63},Block::Stone);
        require(clear(63)&&!clear(64)&&w.Get(63,215,63)==Block::Leaves,"only leaves close the sixth face");
        w.Set({63,216,63},Block::Pine);
        require(!clear(63),"restored leaf face solidifies the core");
        std::cout<<"PASS: six-face leaf core and permeable outer canopy.\n";
    }
    playerTrials(w);bagTrials();w.player.pack[24]={Block::Wood,33};w.player.stance=Stance::Crouching;w.dayTime=897.625;
    auto file=std::filesystem::path(argv[1])/"roundtrip.realm";w.player.belt[0]={Block::Stone,7};require(w.Save(file),"save");
    w.player.belt[0].amount=12;w.player.selected=4;require(w.Save(file),"replace save");VoxelWorld back({});require(back.Restore(file),"load");
    require(back.Get(50,202,50)==Block::Mud&&back.Get(51,202,50)==Block::Gravel,"riverbank save IDs");
    require(back.Volume()==w.Volume()&&back.player.Count()==45&&back.player.pack[24].amount==33&&back.dayTime==897.625&&back.player.stance==Stance::Crouching&&back.player.selected==4&&back.player.belt[0].type==Block::Stone&&back.Get(42,200,42)==Block::Air&&back.Get(41,200,42)==Block::Stone,"saved changes");
    VoxelWorld twin(w.recipe);twin.GenerateRows(Side);int64_t sig=0;for(int z=0;z<Side;++z)for(int x=0;x<Side;++x)sig+=int64_t(twin.At(x,z).height)*(1+z*Side+x);
    require(sig==fingerprint,"repeatable seed");auto recipe=w.recipe;recipe.seed++;VoxelWorld other(recipe);other.GenerateRows(Side);sig=0;
    for(int z=0;z<Side;++z)for(int x=0;x<Side;++x)sig+=int64_t(other.At(x,z).height)*(1+z*Side+x);require(sig!=fingerprint,"different seeds");
    std::cout<<"PASS: terrain range "<<low<<".."<<high<<", five regions, voxel bounds, conserved "<<w.Volume()<<" fluid units, edited basin and save round trip.\n";
} catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
