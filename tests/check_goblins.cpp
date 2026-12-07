#include "world/Weather.h"
#include "world/PlayerMotion.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace wilds {
void CheckGoblinRagdoll(const VoxelWorld& world);
void CheckGoblins(const std::filesystem::path& dir){
    auto check=[](bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);};
    VoxelWorld w({"Goblin tests",Mode::Creative,571,1,0,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    std::set<int> sizes;
    for(int z=24;z<137;z+=11)for(int x=24;x<137;x+=11){
        int n=w.SpawnGoblinPack(x,z);
        check(n>=3&&n<=7,"pack size on open, dry ground");
        sizes.insert(n);
        check(w.SpawnGoblinPack(x,z)==0,"occupied site cannot spawn twice");
    }
    check(sizes.size()==5,"seeds cover all five pack sizes");
    auto g=w.goblins.front();w.goblins={g};
    auto reset=[&](){
        w.goblins={g};auto& m=w.goblins.front();
        m.x=50.5f;m.y=200;m.z=50.5f;m.sense=0;m.decision=20;m.goalX=m.x;m.goalZ=m.z;m.goalY=m.y;
        w.animals.clear();w.player.x=m.x;w.player.z=m.z;w.player.y=m.y;
        w.player.health=100;w.recipe.mode=Mode::Survival;
    };
    for(int x=44;x<74;++x)for(int z=40;z<59;++z)w.Set({x,199,z},Block::Stone);
    CheckGoblinRagdoll(w);
    reset();w.player.x+=4;w.player.y+=.8f;w.goblins[0].yaw=0;
    for(int tick=0;tick<12;++tick)w.StepGoblins(1.f/60);
    const auto& alert=w.goblins[0];
    check(alert.headTurn>.65f&&std::abs(alert.yaw+alert.headTurn-1.5708f)<.08f&&alert.headPitch>.1f,"head leads the torso and tracks elevated target");
    reset();w.recipe.mode=Mode::Creative;w.player.z+=.86f;w.player.yaw=0;
    PlayerMotion walk;
    for(int tick=0;tick<45;++tick){
        walk.Update(w,{1,0},1.f/60);
        check(w.player.z-w.goblins[0].z>=Goblin::Radius+PlayerMotion::BodyRadius-.002f,"walking cannot tunnel through a mob");
    }
    check(w.goblins[0].z<49.9f,"walking player pushes the goblin");
    reset();w.player.y+=2.2f;PlayerMotion falling;
    for(int tick=0;tick<80;++tick)falling.Update(w,{},1.f/60);
    check(std::abs(w.player.y-(w.goblins.front().y+Goblin::Height))<.005f,"player lands on the mob hitbox from above");
    reset();w.recipe.mode=Mode::Creative;w.player.z+=.69f;
    auto& pushing=w.goblins[0];pushing.goalZ+=4;pushing.decision=20;
    for(int tick=0;tick<30;++tick)w.StepGoblins(1.f/60);
    check(w.player.z>51.32f&&w.player.z-pushing.z>=.658f,"walking goblin pushes player");
    reset();w.player.x=52;w.goblins[0].x=52.5f;w.Set({53,200,50},Block::Stone);
    for(int tick=0;tick<45;++tick){w.player.x+=.03f;w.ResolvePlayerContacts();}
    check(w.goblins[0].x<52.641f&&w.goblins[0].x-w.player.x>.658f,"wall blocks shoving both bodies through it");
    w.Set({53,200,50},Block::Air);
    reset();w.player.z+=4;w.goblins.push_back(w.goblins.front());w.goblins[1].id+=10000;
    w.StepGoblins(.01f);
    check(std::hypot(w.goblins[0].x-w.goblins[1].x,w.goblins[0].z-w.goblins[1].z)>=2*Goblin::Radius-.001f,"overlapping mobs separate");
    reset();w.player.x+=15.01f;w.StepGoblins(.01f);
    check(w.goblins.front().target==-2,"player outside 15 blocks");
    reset();auto mate=w.goblins[0];mate.id+=10000;mate.z-=7;w.goblins.push_back(mate);
    w.player.x+=15;w.StepGoblins(.01f);
    check(std::all_of(w.goblins.begin(),w.goblins.begin()+2,[](auto& m){return m.state==GoblinState::Notice&&m.clip==GoblinAct::Detect;}),"detect and alert pack");
    reset();w.player.x+=5;w.Set({53,200,50},Block::Stone);w.Set({53,201,50},Block::Stone);w.StepGoblins(.01f);
    check(w.goblins[0].target==-2,"solid wall blocks detection");
    w.Set({53,200,50},Block::Air);w.Set({53,201,50},Block::Air);
    reset();w.recipe.mode=Mode::Creative;w.animals[13]={70.51f,200,50.5f,40};w.StepGoblins(.01f);
    check(w.goblins[0].target==-2,"animal outside 20 blocks");
    w.animals[13].x=70.5f;w.goblins[0].sense=0;w.StepGoblins(.01f);
    check(w.goblins[0].target==13,"animal at 20 blocks, creative player ignored");
    w.animals[13].x=51.5f;
    for(int i=0;i<180;++i)w.StepGoblins(1.f/60);
    check(w.animals[13].health<40,"melee hits animal after authored strike marker");
    reset();w.recipe.mode=Mode::Creative;
    auto& dancer=w.goblins[0];Cell fire{50,199,50};w.SetCampfireLit(fire,true);
    float ring=dancer.id*2.399963f;
    dancer.x=50.5f+std::sin(ring)*2.4f;dancer.z=50.5f+std::cos(ring)*2.4f;
    double rainy=-1;
    for(int i=0;i<100000;i+=12){
        w.weatherTime=i;auto front=w.WeatherAt(dancer.x,dancer.z);
        if(front.precipitation>.55f&&rainy<0)rainy=i;
        if(rainy>=0&&front.precipitation<.12f&&front.storm<.15f&&front.vortex<.1f)break;
    }
    check(rainy>=0,"weather fixture");
    dancer.decision=0;w.StepGoblins(.03f);
    check(dancer.state==GoblinState::Revel&&dancer.clip==GoblinAct::Dance,"dance around a lit campfire");
    w.recipe.mode=Mode::Survival;dancer.sense=0;w.StepGoblins(.03f);
    check(dancer.state==GoblinState::Notice&&dancer.clip==GoblinAct::Detect&&dancer.previous==GoblinAct::Dance,"interrupt dance and crossfade to alert");
    reset();w.recipe.mode=Mode::Creative;w.weatherTime=rainy;
    for(int x=52;x<=60;++x)for(int z=43;z<=57;++z)w.Set({x,204,z},Block::Stone);
    auto& shelter=w.goblins[0];shelter.decision=0;w.StepGoblins(.05f);
    check(shelter.state==GoblinState::Shelter&&shelter.goalX>=52,"select a covered destination in rain");
    for(int i=0;i<240;++i)w.StepGoblins(1.f/60);
    check(shelter.x>=52,"arrive under cover");
    w.SetCampfireLit(fire,false);
    reset();w.player.z+=1;w.StepGoblins(.01f);
    for(int i=0;i<120;++i)w.StepGoblins(1.f/60);
    check(w.player.health==100,"no early attack damage during detect and windup");
    for(int i=0;i<16;++i)w.StepGoblins(1.f/60);
    check(w.player.health<100&&w.goblins.front().blend==1,"strike applied, animation blended");
    for(int i=0;i<4;++i){
        reset();auto& m=w.goblins.front();m.state=GoblinState::Hunt;m.target=-1;m.yaw=0;m.weapon=WoodenClub;w.player.z+=1;
        for(uint32_t seed=0;;++seed){
            uint32_t one=1664525u*seed+1013904223u,two=1664525u*one+1013904223u;
            if((one>>8)%100<44&&(two>>8)%4==unsigned(i)){m.random=seed;break;}
        }
        int hp=m.health;
        check(w.StrikeGoblin(m.id,StoneAxe)&&m.health==hp,"successful defense prevents hit");
        const GoblinState expected[]={GoblinState::Parry,GoblinState::Backstep,GoblinState::Roll,GoblinState::Dodge};
        check(m.state==expected[i],"specific defense animation selected");
        float x=m.x,z=m.z;w.StepGoblins(.08f);
        check(i==0||std::hypot(m.x-x,m.z-z)>.1f,"evasive movement displaces the goblin");
    }
    reset();auto& m=w.goblins[0];m.health=12;m.weapon=WoodenClub;m.defense=5;w.player.z+=1;
    w.drops.clear();w.StrikeGoblin(m.id,WoodenClub);
    check(m.state==GoblinState::Flee&&m.weapon==Block::Air&&w.drops.size()==1&&w.drops[0].kind==WoodenClub,"flee once and discard held weapon");
    auto escaped=m;w.StepGoblins(.09f);check(m.z<escaped.z,"flee away from attacker");
    check(w.Save(dir/"flee.realm"),"save fleeing goblin");
    VoxelWorld loaded({});check(loaded.Restore(dir/"flee.realm"),"load fleeing goblin");
    check(loaded.goblins[0].state==GoblinState::Flee&&loaded.goblins[0].weapon==Block::Air&&loaded.drops.size()==1,"flee and disarm survive reload");
    w.StrikeGoblin(m.id,WoodenClub);
    check(w.goblins.empty()&&w.drops.size()==1&&w.experienceOrbs.size()==1,"no duplicate weapon on death");
    check(w.goblinCorpses.size()==1&&w.goblinCorpses[0].pose.health==0&&!w.StrikeGoblin(escaped.id,IronAxe),"ragdoll retains fatal pose and cannot be hit again");
    for(int tick=0;tick<240;++tick)w.StepGoblins(1.f/60);
    check(w.goblinCorpses.size()==1&&w.goblinCorpses[0].age>GoblinCorpse::RestTime,"corpse begins sinking after resting");
    for(int tick=0;tick<90;++tick)w.StepGoblins(1.f/60);
    check(w.goblinCorpses.empty()&&w.drops.size()==1,"corpse expires without dropping loot twice");
    for(int k=0;k<2;++k){
        reset();auto& armed=w.goblins[0];armed.health=9;armed.weapon=StoneAxe;armed.defense=5;
        for(uint32_t seed=0;;++seed)if((((1664525u*seed+1013904223u)>>8)%100<40)==bool(k)){armed.random=seed;break;}
        w.drops.clear();w.experienceOrbs.clear();w.StrikeGoblin(armed.id,IronAxe);
        check(w.goblins.empty()&&int(w.drops.size())==k&&int(w.experienceOrbs.size())==1-k,"exclusive loot roll for armed goblin");
    }
    reset();w.recipe.mode=Mode::Creative;w.goblins.clear();
    auto& hand=w.player.belt[w.player.selected];
    hand={GoblinEgg,2};Cell spot{53,200,50};
    check(KnownItem(int(GoblinEgg))&&!KnownBlock(int(GoblinEgg))&&EggFor(GoblinEgg),"registered egg is an item");
    check(w.UseSpawnEgg(GoblinEgg,spot)&&w.goblins.size()==1&&hand.amount==2,"one goblin per creative use");
    check(!w.UseSpawnEgg(GoblinEgg,spot)&&w.goblins.size()==1,"occupied egg site rejected");
    check(!w.UseSpawnEgg(GoblinEgg,{50,200,50}),"avoid spawning inside player");
    auto eggPack=w.goblins[0].pack;
    w.recipe.mode=Mode::Survival;w.Set({54,201,50},Block::Stone);
    check(!w.UseSpawnEgg(GoblinEgg,{54,200,50})&&hand.amount==2,"no egg spent in blocked headroom");
    w.Set({54,201,50},Block::Air);
    check(w.UseSpawnEgg(GoblinEgg,{54,200,50})&&hand.amount==1&&w.goblins[1].pack==eggPack,"join nearby pack and spend one survival egg");
    check(w.Save(dir/"egg.realm")&&loaded.Restore(dir/"egg.realm")&&loaded.goblins.size()==2&&loaded.player.belt[loaded.player.selected].type==GoblinEgg,"spawn and inventory survive reload");
    check(w.UseSpawnEgg(GoblinEgg,{55,200,50})&&hand.amount==0&&hand.type==Block::Air,"last egg clears slot");
    w.player.x=56;w.player.z=50.5f;
    std::vector<uint32_t> strikes;uint32_t previous=0;
    for(int tick=0;tick<1800&&strikes.size()<6;++tick){
        w.player.health=100;w.StepGoblins(1.f/60);
        uint32_t current=0;
        for(const auto& member:w.goblins)if(member.pack==eggPack&&member.state==GoblinState::Strike){
            check(current==0,"only one pack member strikes at a time");current=member.id;
        }
        if(current&&current!=previous)strikes.push_back(current);
        previous=current;
    }
    check(strikes.size()==6&&std::set<uint32_t>(strikes.begin(),strikes.begin()+3).size()==3&&
          std::equal(strikes.begin(),strikes.begin()+3,strikes.begin()+3),"all three circle and take consecutive turns twice");
    w.damageNumbers.clear();
    int dummy=100;
    int base=w.DamageMob(dummy,WoodenClub,54,201,50,false),crit=w.DamageMob(dummy,WoodenClub,54,201,50,true);
    check(base==6&&crit==9&&MeleeDamage(StoneAxe)==9&&MeleeDamage(IronAxe,true)==17,"per-weapon damage and critical multiplier");
    check(w.damageNumbers.size()==2&&!w.damageNumbers[0].critical&&w.damageNumbers[1].critical&&w.damageNumbers[1].amount==crit,"damage feedback uses actual strike");
    dummy=2;check(w.DamageMob(dummy,IronAxe,54,201,50,true)==2&&w.damageNumbers.back().amount==2,"show only health lost on overkill");
    w.DamageMob(dummy,IronAxe,54,201,50,true);check(w.damageNumbers.size()==3,"no popup for zero damage");
    w.recipe.mode=Mode::Creative;
    for(int tick=0;tick<65;++tick)w.StepGoblins(1.f/60);
    check(w.damageNumbers.empty(),"damage numbers expire");
    int criticals=0;for(int i=0;i<1000;++i)criticals+=w.MeleeCritical();
    check(criticals>90&&criticals<220,"sampled critical chance");
    w.player.x=50;w.player.y=200;w.player.z=50.5f;w.player.experience=0;
    w.experienceOrbs={{55.02f,200.09f,50.5f,0,0,7}};
    w.StepExperience(.05f);check(w.experienceOrbs[0].x==55.02f,"orb stays outside five blocks");
    w.player.x+=.04f;w.StepExperience(.05f);
    check(w.experienceOrbs[0].x<55.02f&&!w.player.experience,"orb flies before awarding XP");
    check(w.Save(dir/"orbs.realm")&&loaded.Restore(dir/"orbs.realm")&&loaded.experienceOrbs.size()==1,"XP survives reload");
    for(int i=0;i<150;++i)loaded.StepExperience(.05f);
    check(loaded.player.experience==7&&loaded.experienceOrbs.empty(),"collect XP exactly once");
    std::cout<<"PASS: goblin packs, perception, defenses, damage, loot and XP."<<std::endl;
}
}
