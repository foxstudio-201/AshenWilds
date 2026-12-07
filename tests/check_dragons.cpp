#include "world/VoxelWorld.h"
#include "render/DragonTail.h"
#include "render/DragonClearance.h"
#include <set>
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <sstream>

namespace wilds {
void CheckDragons(const std::filesystem::path& dir){
    auto check=[](bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);};
    {
        // A short tap cannot reach the artist's full pose. On a sustained roll
        // each section follows its parent; reversal must travel down the wing too.
        for(float direction:{-1.f,1.f}){
            DragonWingRoll wing;
            wing.Step(direction*.04f,.05f,0,0);
            check(wing.Extent()==0,"wings wait for the torso to begin rolling");
            for(int i=0;i<10;++i)wing.Step(direction*.10f,.05f,0,0);
            check(wing.shoulder.angle*direction>wing.elbow.angle*direction+.05f&&
                  wing.elbow.angle*direction>wing.tip.angle*direction+.04f&&wing.tip.angle*direction<.4f,
                  "wing fold travels from shoulder to elbow to claw");
            for(int i=0;i<70;++i)wing.Step(direction*.125f,.05f,0,0);
            check(wing.tip.angle*direction>.99f,"steady roll reaches the authored wing pose");
            wing.Step(-direction*.125f,.05f,0,0);
            check(wing.tip.angle*direction>.98f,"reversing cannot flip the claws immediately");
            bool shoulderLed=false;
            for(int i=0;i<85;++i){
                wing.Step(-direction*.125f,.05f,0,0);
                shoulderLed|=wing.shoulder.angle*direction<-.02f&&wing.tip.angle*direction>.02f;
            }
            check(shoulderLed&&wing.tip.angle*direction<-.99f,"reversed roll propagates out along the wing");
            for(int i=0;i<100;++i)wing.Step(0,.05f,0,0);
            check(wing.Extent()<.001f,"the entire wing opens after rotation stops");
        }
    }
    {
        for(float sign:{-1.f,1.f}){
            DragonWingRoll wing;
            float peakDifference=0;
            for(int i=1;i<=240;++i){
                const float angle=sign*2*PI*i/240;
                const float before=wing.Deflection(true,1);
                wing.Step(sign*2*PI/240,.01f,std::remainder(angle,2*PI),0);
                const float tip=wing.Deflection(true,1);
                check(std::abs(tip-before)<.07f,"crossing inverted banks keeps wing momentum continuous");
                if(i>=96&&i<=165)peakDifference=std::max(peakDifference,
                    wing.Deflection(true,1)-wing.Deflection(false,1));
            }
            check(peakDifference>.25f,"inverted gravity bends the two wing chains back relative to the torso");
            for(int i=0;i<600;++i)wing.Step(0,.01f,0,0);
            check(std::abs(wing.Deflection(true,1))+std::abs(wing.Deflection(false,1))<.002f,
                  "wing joints dissipate residual angular momentum after leveling");
        }
    }
    VoxelWorld w({"Dragon trials",Mode::Survival,243,1,0,TerrainPreset::Superflat});
    w.GenerateRows(Side);
    w.player.x=48;w.player.z=56;w.player.y=200;
    for(int x=34;x<64;++x)for(int z=35;z<64;++z)w.Set({x,199,z},Block::Stone);
    {
        Dragon d;
        d.Animate(DragonMotion::Glide,.3f);
        auto interrupted=d.weights;
        d.Animate(DragonMotion::Land,0);
        check(d.weights==interrupted,"interrupting a transition keeps the displayed pose weights");
        d.Animate(DragonMotion::Land,.16f);
        float total=0;for(auto weight:d.weights)total+=weight;
        check(std::abs(total-1)<.0001f&&d.weights[size_t(DragonMotion::Glide)]>0,"three-way landing blend remains normalized");
    }
    {
        Dragon d;
        auto advance=[&](DragonMotion motion,int frames){
            for(int i=0;i<frames;++i)d.Animate(motion,1.f/60);
            return d.finSpread.angle;
        };
        d.vz=12;
        float cruise=advance(DragonMotion::Glide,180);
        d.bank=.65f;
        float first=advance(DragonMotion::Glide,1),turn=advance(DragonMotion::Glide,120);
        check(first-cruise<.01f&&turn>cruise+.12f,"steering fins fan smoothly as the dragon banks during a glide");
        d.vy=-32;
        float dive=advance(DragonMotion::Dive,180);
        check(d.diveTuck.angle>.97f,"a steep flight path closes the main wings");
        d.vy=-9;
        float pullout=advance(DragonMotion::Glide,1);
        check(std::abs(pullout-dive)<.02f&&d.diveTuck.angle>.9f,"pull-out starts from the previous tuck");
        float midway=advance(DragonMotion::Glide,120);
        check(midway>dive+.08f&&midway<turn-.08f&&d.diveTuck.angle>.2f&&d.diveTuck.angle<.8f,"both wing spans follow the descent angle");
        d.vy=0;
        float flare=advance(DragonMotion::Land,180);
        check(dive<cruise-.12f&&flare>turn+.15f&&flare<.90f,"tail fins tuck in a dive and flare within the landing limit");
        check(advance(DragonMotion::Idle,210)<.01f,"fins fold back on the ground");
    }
    {
        DragonTail tail;
        std::vector<TailSocket> sockets{{-1,{0,0,1}},{0,{0,0,1}},{1,{}}};
        auto sample=[&](double age,float x){
            std::vector<Matrix> pose{MatrixIdentity(),MatrixTranslate(0,0,1),MatrixTranslate(0,0,2)};
            tail.Step(pose,sockets,MatrixIdentity(),{x,201,44},{0,0,0},age,1,w);
            for(int j=0;j<2;++j){
                Vector3 next{pose[j+1].m12,pose[j+1].m13,pose[j+1].m14};
                check(Vector3Distance(next,Vector3Transform(sockets[j].tip,pose[j]))<.0001f,"each tail joint stays on its parent");
                check(std::abs(Vector3Distance(next,{pose[j].m12,pose[j].m13,pose[j].m14})-1)<.0001f,"tail links retain their length");
            }
            return pose.back().m12;
        };
        for(int i=0;i<=30;++i)sample(i/60.,44);
        auto deflected=sample(31/60.,44.25f);
        check(deflected<-.05f,"tail lags lateral acceleration");
        float settled=0;
        for(int i=32;i<240;++i)settled=sample(i/60.,44.25f);
        check(std::abs(settled)<.02f,"tail settles after braking");
        DragonTail grounded;
        for(int i=0;i<160;++i){
            std::vector<Matrix> pose{MatrixIdentity(),MatrixTranslate(0,0,1),MatrixTranslate(0,0,2)};
            grounded.Step(pose,sockets,MatrixIdentity(),{44,200.06f,44},{4,0,0},i/60.,1,w);
            check(std::abs(pose.front().m12)+std::abs(pose.front().m13)+std::abs(pose.front().m14)<.0001f,"tail root remains pinned");
            check(pose.back().m13>=-.061f,"tail tip stays above the floor");
            if(i==159)check(pose.back().m12>.02f,"stationary tail responds to wind");
        }
    }
    {
        std::vector<TailSocket> chain{{-1,{0,0,1}},{0,{0,0,1}},{1,{0,0,1}},{2,{}}};
        for(bool gale:{false,true}){
            DragonTail tail;
            Vector3 previous{0,0,1};
            for(int frame=0;frame<600;++frame){
                float yaw=gale?0.f:.85f*std::sin(frame*.11f);
                Matrix rot=MatrixRotateY(yaw);
                std::vector<Matrix> skeleton;
                for(int j=0;j<4;++j)skeleton.push_back(MatrixMultiply(MatrixTranslate(0,0,float(j)),rot));
                Vector3 gust=gale?Vector3{frame%2?42.f:-36.f,5,0}:Vector3{};
                tail.Step(skeleton,chain,MatrixIdentity(),{45,215,44},gust,frame/60.,1,w);
                auto axis=Vector3Normalize(Vector3Subtract(Vector3Transform({0,0,1},skeleton[2]),Vector3Transform({},skeleton[2])));
                auto parentAxis=Vector3Normalize(Vector3Subtract(Vector3Transform({0,0,1},skeleton[1]),Vector3Transform({},skeleton[1])));
                check(Vector3DotProduct(axis,parentAxis)>=std::cos(27.f*DEG2RAD)-.0001f,"adjacent tail links stay inside the local joint limit");
                if(gale)check(Vector3DotProduct(axis,previous)>.999f,"gust reversals produce no abrupt tail swing");
                previous=axis;
            }
        }
    }
    {
        std::vector<TailSocket> sockets{{-1,{0,0,1}},{0,{0,0,1}},{1,{0,0,1}},{2,{}}};
        std::vector<Matrix> bind;
        for(int j=0;j<4;++j){
            auto local=j==0?MatrixIdentity():MatrixMultiply(MatrixRotateX(.14f*j),MatrixTranslate(0,0,1));
            bind.push_back(j==0?local:MatrixMultiply(local,bind.back()));
        }
        auto angle=[](Quaternion q){return 2*std::acos(std::clamp(std::abs(QuaternionNormalize(q).w),0.f,1.f))*RAD2DEG;};
        for(Vector3 axis: {Vector3{1,0,0},{0,1,0},{0,0,1},{1,1,0},{1,-1,1}}){
            for(float sign: {-1.f,1.f}){
                DragonTail tail;
                float rootPeak=0;
                for(int frame=0;frame<150;++frame){
                    auto pose=bind;
                    float turn=(frame<15?0.f:frame<40?100.f:frame<65?-75.f:0.f)*sign*DEG2RAD;
                    tail.Step(pose,sockets,MatrixRotate(Vector3Normalize(axis),turn),{45,215,44},{},frame/60.,1,w);
                    Quaternion parent=QuaternionIdentity();
                    for(int j=0;j<3;++j){
                        auto orientation=QuaternionFromMatrix(pose[j]);
                        auto correction=QuaternionMultiply(orientation,QuaternionInvert(QuaternionFromMatrix(bind[j])));
                        float jointAngle=angle(QuaternionMultiply(correction,QuaternionInvert(parent)));
                        check(jointAngle<=25.02f+j,"combined swing and twist stay within the per-joint cone");
                        auto end=Vector3Transform(sockets[j].tip,pose[j]);
                        check(Vector3Distance(end,Vector3Transform({},pose[j+1]))<.0002f,"turn limit keeps a curved tail connected");
                        if(j==0)rootPeak=std::max(rootPeak,jointAngle);
                        parent=correction;
                    }
                }
                check(rootPeak>24.f,"a strong turn can use the full 25 degree allowance at the root in either direction");
            }
        }
    }
    {
        DragonTail tail;
        const int links=6;
        std::vector<TailSocket> sockets;
        std::vector<Matrix> bind;
        for(int j=0;j<=links;++j){
            sockets.push_back({j-1,j==links?Vector3{}:Vector3{0,0,1}});
            bind.push_back(MatrixTranslate(0,0,float(j)));
        }
        std::array<int,links> passed{};passed.fill(-1);
        float maxLag=0;
        for(int frame=0;frame<480;++frame){
            float yaw=std::clamp((frame-60)/60.f,0.f,1.f)*80.f*DEG2RAD;
            auto pose=bind;
            auto body=MatrixRotateY(yaw);
            tail.Step(pose,sockets,body,{44,215,44},{},frame/120.,1,w);
            for(int j=0;j<links;++j){
                auto m=MatrixMultiply(pose[j],body);
                float facing=std::atan2(m.m8,m.m10);
                if(passed[j]<0&&facing>=35.f*DEG2RAD)passed[j]=frame;
                if(j==links-1)maxLag=std::max(maxLag,std::abs(std::remainder(yaw-facing,2.f*PI)));
                if(frame==479)check(std::abs(yaw-facing)<.08f,"tail settles after the body stops turning");
            }
        }
        check(maxLag>50.f*DEG2RAD,"six locally constrained links form a curve beyond a single joint's angle");
        check(maxLag<125.f*DEG2RAD,"an 80 degree body turn does not fold the tip back on itself");
        check(passed.front()>=60&&passed.back()-passed.front()>=18,"tail tip trails the first segment by at least 150 ms in a sharp turn");
        for(int j=1;j<links;++j)check(passed[j]>passed[j-1],"the turn travels to each successive tail segment");
        std::cout<<"Tail turn: root to tip "<<(passed.back()-passed.front())/120.f<<" s, peak tip lag "<<maxLag*RAD2DEG<<" degrees.\n";
    }
    {
        const std::vector<TailSocket> chain{{-1,{0,0,1}},{0,{0,0,1}},{1,{0,0,1}},{2,{}}};
        auto flight=[&](int fps,bool moveHip,bool bank){
            DragonTail tail;
            Vector3 result{};
            for(int frame=0;frame<=fps*2;++frame){
                double time=double(frame)/fps;
                float angle=std::clamp(float(time-.25)*1.4f,0.f,.35f);
                auto rotation=bank?MatrixRotateZ(angle):MatrixRotateX(angle);
                auto body=moveHip?MatrixIdentity():rotation;
                std::vector<Matrix> pose;
                for(int j=0;j<4;++j){
                    auto local=MatrixTranslate(0,0,float(j));
                    pose.push_back(moveHip?MatrixMultiply(local,rotation):local);
                }
                tail.Step(pose,chain,body,{44,215,44},{},time,1,w);
                auto lag=[&](int joint){
                    auto m=MatrixMultiply(pose[joint],body);
                    float actual=bank?std::atan2(m.m1,m.m0):std::atan2(-m.m9,m.m10);
                    return angle-actual;
                };
                if(frame==fps/4)result.z=lag(2);
                if(frame==fps/2){
                    result.x=lag(0); result.y=lag(2);
                    check(result.x>.025f&&result.y>result.x+.045f,"climbing or banking leaves a progressively delayed tail even with no wind");
                }
                if(frame==fps*2)check(std::abs(lag(2)-result.z)<.035f,"tail settles into the new flight attitude");
            }
            return result;
        };
        for(bool bank:{false,true})for(bool moveHip:{false,true}){
            auto fast=flight(120,moveHip,bank),slow=flight(40,moveHip,bank);
            check(std::abs(fast.y-slow.y)<.035f,"flight inertia agrees at different frame rates");
        }
        DragonTail bob;
        float tipY=0;
        for(int i=0;i<=61;++i){
            float hipY=i==61?.12f:0.f;
            std::vector<Matrix> pose;
            for(int j=0;j<4;++j)pose.push_back(MatrixTranslate(0,hipY,float(j)));
            bob.Step(pose,chain,MatrixIdentity(),{44,215,44},{},i/60.,1,w);
            if(i==60)tipY=pose.back().m13;
            if(i==61)check(std::abs(pose[0].m13-hipY)<.0001f&&pose.back().m13-tipY<hipY-.05f,"tail root follows a bobbing hip while the tip lags behind it");
        }
    }
    {
        float vertices[]={0,0,0,5,0,0,0,0,5};
        Mesh mesh{};mesh.vertices=vertices;mesh.vertexCount=3;
        auto matrix=MatrixTranslate(45.1f,200.4f,45.1f);
        BoundingBox bounds{{0,0,0},{5,0,5}};
        w.Set({46,200,46},Block::Stone);
        check(std::abs(DragonGroundClearance(w,mesh,bounds,matrix)-.61f)<.002f,"wing interior clears a raised block even when every vertex misses it");
        w.Set({46,200,46},Block::Air);w.Set({49,200,49},Block::Stone);
        check(DragonGroundClearance(w,mesh,bounds,matrix)==0,"empty wing footprint does not lift dragon");
        w.Set({49,200,49},Block::Air);
        // A poised wing can pass beside a ledge or below a shelf without contacting it.
        w.Set({47,200,46},Block::Stone);
        WingHinge joint{{45,201,46},{1,0,0}};
        auto contact=[&](float x,float y){
            DragonTerrainPatch patch(w,{{45,199,45},{50,203,49}});
            return patch.Contact({x,y,46.15f},{x+.15f,y,46.18f},{x+.1f,y,46.8f},202,&joint);
        };
        check(contact(46.82f,200.4f).angle==0,"an adjacent ledge does not fold a free wing");
        check(contact(47.2f,201.02f).angle==0,"no folding before the wing touches the block");
        check(contact(47.2f,200.8f).angle>0,"a wing crossing a ledge responds at the joint");
        w.Set({47,200,46},Block::Air);w.Set({47,201,46},Block::Stone);
        check(contact(47.2f,200.4f).lift==0,"a suspended block does not lift the dragon below it");
        w.Set({47,201,46},Block::Air);
        w.Set({47,200,46},StairState(StairItem(0),0,false));
        check(contact(47.1f,200.65f).lift==0&&contact(47.65f,200.65f).lift>.34f,"both treads use their own contact height");
        w.Set({47,200,46},StairState(StairItem(0),0,true));
        check(contact(47.1f,200.3f).lift==0,"clearance under an inverted tread");
        w.Set({47,200,46},Block::Air);
    }
    {
        VoxelWorld spring({"Spring brood",Mode::Creative,45,1,0,TerrainPreset::Superflat});
        spring.GenerateRows(Side);spring.player.x=50;spring.player.y=-60;spring.player.z=50;
        auto spawn=[&](int x){
            auto egg=DragonSpawnItem(NightFury);spring.player.belt[0]={egg,1};
            check(spring.UseSpawnEgg(egg,{x,-60,48}),"spawn Night Fury");
        };
        std::set<int> skins;
        for(int i=0;i<32;++i){spawn(48);skins.insert(spring.dragons.back().coat);if(i<31)spring.dragons.clear();}
        check(skins.size()>=4,"spawns at the same location vary their coats");
        spawn(51);spring.dragons[0].female=true;spring.dragons[1].female=false;
        spring.calendarDay=VoxelWorld::DaysPerSeason*2;spring.StepDragons(.05f);
        check(spring.nests.empty(),"no breeding outside spring");spring.calendarDay=0;
        for(int i=0;i<86;++i)spring.StepDragons(.05f);
        check(spring.nests.size()==1&&spring.dragons.front().breedCooldown>0,"adult pair lays a single egg in spring");
        check(spring.Save(dir/"spring.realm"),"save seasonal nest");
        VoxelWorld again({});check(again.Restore(dir/"spring.realm")&&again.nests.size()==1&&again.dragons[0].breedCooldown>0&&again.dragons[0].coat==spring.dragons[0].coat,"coat and spring nesting cooldown persist");
        spring.nests.clear();spring.dragons.resize(1);
        auto& fury=spring.dragons.front();fury.x=50.5f;fury.y=-53;fury.z=55.5f;fury.yaw=0;fury.travel=DragonTravel::Cruising;
        fury.travelTime=30;fury.groundY=-60;fury.gaze.sense=0;fury.breathCooldown=0;
        Goblin quarry;quarry.x=50.5f;quarry.z=47.5f;quarry.y=-60;quarry.id=10;spring.goblins={quarry};
        bool launched=false,impact=false,ejected=false,rising=false;
        const Block ground=spring.Get(50,-61,47);
        float startHeight=0,peakBeforeShot=0;
        bool dimmed=false;
        for(int i=0;i<330;++i){
            spring.StepDragons(.025f);launched|=!spring.plasmaBolts.empty();impact|=!spring.plasmaBursts.empty();
            const auto& state=spring.dragons.front();
            if(!launched)peakBeforeShot=std::max(peakBeforeShot,state.CrestCharge());
            if(launched&&state.chargeTime==0&&state.crestAfterglow==0)dimmed=true;
            if(!ejected&&!spring.plasmaFragments.empty()){
                ejected=true;startHeight=spring.plasmaFragments.front().position[1];
                check(spring.plasmaFragments.size()<=40&&std::any_of(spring.plasmaFragments.begin(),spring.plasmaFragments.end(),
                      [&](const auto& f){return f.material==ground&&f.velocity[1]>0;}),"crater ejects pieces of the material actually removed");
            }
            if(ejected&&!spring.plasmaFragments.empty())rising|=spring.plasmaFragments.front().position[1]>startHeight+.3f;
        }
        check(launched&&impact,"airborne Night Fury charges, fires and detonates purple plasma on target");
        check(peakBeforeShot>.75f&&dimmed,"Night Fury crest charges before launch and restores its skin after release");
        check(spring.goblins.empty()||spring.goblins[0].health<quarry.health,"plasma burst deals damage");
        check(spring.Get(50,-61,47)==Block::Air,"plasma removes impacted terrain");
        check(ejected&&rising,"blast throws physical fragments upward");
        spring.dragons.front().chargeTime=.10f;
        spring.dragons.front().x=spring.player.x+120;
        spring.StepDragons(.025f);
        check(spring.dragons.front().CrestCharge()==0,"leaving the active area cancels a charging crest");
        spring.dragons.clear();
        for(int i=0;i<65;++i)spring.StepDragons(.05f);
        check(spring.plasmaFragments.empty()&&spring.plasmaBursts.empty(),"smoke and debris expire after impact");
        quarry.x=50.5f;quarry.z=47.5f;quarry.y=150;spring.goblins={quarry};
        spring.plasmaBolts.push_back({{50.5f,151,49},{0,0,-20},{50.5f,151,49},2.7f,false,7});
        spring.StepDragons(.12f);
        check(!spring.plasmaBursts.empty()&&spring.plasmaFragments.empty(),"airburst has a flash without materializing terrain fragments");
        spring.goblins.clear();spring.Set({51,161,49},Block::Carved);
        spring.plasmaBolts.push_back({{49.2f,161.5f,49.5f},{25,0,0},{49.2f,161.5f,49.5f},2.7f,true,9});
        spring.StepDragons(.1f);
        check(spring.Get(51,161,49)==Block::Air&&spring.plasmaFragments.size()==1&&spring.plasmaFragments.front().material==Block::Carved&&
              spring.plasmaBursts.back().normal[0]==-1&&spring.plasmaBursts.back().incoming.heavy,"heavy bolt ejects the struck wall block and lights its exposed face");
    }
    {
        VoxelWorld riding({"Flight controls",Mode::Creative,13,1,0,TerrainPreset::Superflat});
        riding.GenerateRows(Side);riding.dragons.reserve(32);
        Dragon rider;rider.id=81;rider.breed=NightFury;rider.tamed=true;rider.age=400;
        rider.x=rider.homeX=70;rider.y=211;rider.z=rider.homeZ=90;
        rider.travel=DragonTravel::Cruising;rider.travelTime=300;rider.vz=-12;
        riding.dragons={rider};riding.mountedDragon=rider.id;
        auto& dragon=riding.dragons.front();auto& p=riding.player;p.x=70;p.y=211;p.z=90;
        p.belt[0]={DragonStaff,1};riding.StepDragons(.05f);
        check(dragon.vz<-11&&dragon.z<90,"letting go preserves horizontal flight momentum");
        for(int i=0;i<320;++i)riding.StepDragons(.05f);
        check(std::abs(dragon.y-211)<.025f&&std::hypot(dragon.vx,dragon.vz)<.03f,"stationary hover retains altitude");
        for(float seconds:{.9f,6.f,17.f}){
            dragon.breathCooldown=0;riding.plasmaBolts.clear();
            riding.riderInput.abilityHeld=true;
            check(riding.CommandDragon(true),"begin held plasma charge");
            check(dragon.PlasmaJaw()>0,"jaw starts opening on the first charging frame");
            for(int i=0;i<int(seconds*20);++i){
                riding.StepDragons(.05f);
                if(i==9)check(dragon.PlasmaJaw()>.99f&&dragon.PlasmaCharge()<.20f,"jaw stays open while electricity is still near the tail");
            }
            check(riding.plasmaBolts.empty()&&dragon.chargingStaff&&dragon.heldCharge<=15.f,"holding never fires early or exceeds the cap");
            riding.riderInput.abilityHeld=false;
            for(int i=0;i<70&&riding.plasmaBolts.empty();++i)riding.StepDragons(.05f);
            check(riding.plasmaBolts.size()==1&&!dragon.chargingStaff,"release fires exactly one charged bolt");
            float power=riding.plasmaBolts.front().power;
            check(seconds<1?power<.05f:seconds<10?power>.20f&&power<.30f:power==1.f,"shot strength follows charge duration");
            for(int i=0;i<14;++i)riding.StepDragons(.05f);
            check(dragon.crestAfterglow>.60f&&dragon.crestAfterglow<.80f&&dragon.PlasmaJaw()==0,"crest remains lit after the jaw closes");
            for(int i=0;i<38;++i)riding.StepDragons(.05f);
            check(dragon.CrestCharge()==0,"afterglow returns smoothly to the normal skin");
        }
    }
    {
        VoxelWorld sky({"Orbital ride",Mode::Creative,13,1,0,TerrainPreset::Superflat});
        sky.GenerateRows(Side);
        sky.dragons.reserve(128);
        sky.player.x=50;sky.player.z=50;
        sky.StreamAround(50,50,2);sky.Set({50,199,50},Block::Stone);
        sky.player.belt[0]={DragonSpawnItem(NightFury),1};
        check(sky.UseDragonEgg(DragonSpawnItem(NightFury),{50,200,50}),"spawn orbital test mount");
        auto& d=sky.dragons.back();
        d.tamed=true;d.travel=DragonTravel::Cruising;d.travelTime=65;
        d.y=sky.player.y=5650;d.vx=4;d.vy=7;d.vz=-6;sky.mountedDragon=d.id;
        sky.StepDragons(.05f);
        check(d.y>5650.3f&&d.vx==4&&d.vy==7&&d.vz==-6&&sky.player.y>d.y,"mounted dragon coasts in vacuum");
        const auto file=dir/"orbital-mount.realm";check(sky.Save(file),"save mounted in space");
        VoxelWorld back({});check(back.Restore(file)&&back.Mount()&&back.Mount()->y==d.y,"restore orbital mount");
        check(back.DismountDragon()&&back.player.driftVelocity[1]==7,"dismount inherits momentum");
        sky.riderInput.descend=true;sky.StepDragons(.05f);
        check(d.vy<7&&d.vy>6.8f,"orbital dragon changes course gradually");
        sky.riderInput={};d.y=sky.player.y=2700;d.vx=d.vy=d.vz=0;
        sky.StepDragons(.05f);
        check(d.vy<0,"planet pulls on a coasting dragon at 2700 blocks");
        sky.riderInput.ascend=true;sky.riderInput.forward=1;sky.player.pitch=1.25f;
        for(float height:{2700.f,2950.f,3000.f}){
            d.y=sky.player.y=height;d.vx=d.vy=d.vz=0;
            for(int step=0;step<60;++step)sky.StepDragons(.05f);
            check(d.y>height+.2f,"ridden dragon can climb through the thinning atmosphere");
        }
    }
    {
        auto flyTrial=[&](int hz,bool pullUp,bool keepForward=false,bool brake=false){
            VoxelWorld sky({"Gliding",Mode::Creative,13,1,0,TerrainPreset::Superflat});
            sky.GenerateRows(Side);sky.dragons.reserve(128);
            Dragon flyer;flyer.id=81;flyer.breed=NightFury;flyer.tamed=true;flyer.age=400;
            flyer.travel=DragonTravel::Cruising;flyer.travelTime=300;
            flyer.x=60;flyer.z=90;flyer.y=246;flyer.vz=-10;
            sky.dragons={flyer};sky.mountedDragon=flyer.id;
            auto& d=sky.dragons.front();auto& p=sky.player;
            p.x=d.x;p.z=d.z;p.y=d.y;p.pitch=-1.12f;
            sky.riderInput.forward=1;
            const float dt=1.f/hz;
            DragonTail tail;
            const std::vector<TailSocket> sockets{{-1,{0,0,1}},{0,{0,0,1}},{1,{0,0,1}},{2,{}}};
            auto tick=[&](){
                sky.StreamAround(d.x,d.z,2);sky.StepDragons(dt);
                std::vector<Matrix> joints;
                for(int j=0;j<4;++j)joints.push_back(MatrixTranslate(0,0,float(j)+1.f));
                auto pitch=MatrixRotateX(d.pitch);
                tail.Step(joints,sockets,pitch,{d.x,d.y,d.z},{},d.age,d.Size(),sky,true,d.flare.angle);
                return d.y+Vector3Transform({},MatrixMultiply(joints.back(),pitch)).y;
            };
            for(int i=0;i<hz*5/2;++i)tick();
            float diveSpeed=std::hypot(std::hypot(d.vx,d.vz),d.vy);
            float bottom=d.y,climb=0,clearanceSpeed=0;
            check(diveSpeed>20&&d.vy<-16,"forward input and downward aim build dive speed");
            p.pitch=pullUp?.78f:0.f;
            sky.riderInput.forward=keepForward?1.f:0.f;
            sky.riderInput.brake=brake;
            float previousVertical=d.vy;
            float lowestTip=std::numeric_limits<float>::max();
            int bottomFrame=0,tipFrame=0;
            bool passedBottom=false;
            for(int i=0;i<hz*3;++i){
                float tipY=tick();
                if(tipY<lowestTip){lowestTip=tipY;tipFrame=i;}
                if(d.y<bottom)bottomFrame=i;
                if(i==hz/10)check(d.vy<-9,"pulling the nose up cannot instantly reverse the descent");
                if(pullUp&&previousVertical<0&&d.vy>=0){
                    check(d.pitch>.13f&&std::hypot(d.vx,d.vz)>5,"the chest leads the turn as momentum carries the dragon across the bottom");
                    passedBottom=true;
                }
                previousVertical=d.vy;
                bottom=std::min(bottom,d.y);
                if(d.y-bottom>climb){
                    climb=d.y-bottom;clearanceSpeed=std::hypot(std::hypot(d.vx,d.vz),d.vy);
                }
                if(pullUp)check(d.motion==DragonMotion::Glide,"surplus dive speed keeps wings spread throughout the pull-up");
            }
            if(pullUp){
                check(passedBottom&&climb>8&&clearanceSpeed<diveSpeed-3,"an unpowered pull-up trades dive speed for height");
                check(tipFrame>bottomFrame+.045f*hz&&tipFrame<bottomFrame+.7f*hz,"tail crosses the bottom after the torso while the wings are spread");
                std::cout<<"Pull-up at "<<hz<<" Hz: entry "<<diveSpeed<<" m/s, recovered "<<climb
                         <<" blocks, speed "<<clearanceSpeed<<" m/s after three seconds.\n";
            }
            return climb;
        };
        float climb=flyTrial(30,true);
        check(std::abs(climb-flyTrial(120,true))<.75f,"pull-up arc agrees across simulation rates");
        check(std::abs(climb-flyTrial(60,true,true))<.75f,"holding forward preserves excess dive speed through the turn");
        check(flyTrial(60,true,false,true)<climb,"spreading the wings with S keeps the arc and spends more speed on drag");
        check(flyTrial(60,false)+4<climb,"leveling off recovers less height than pulling up");
    }
    {
        VoxelWorld trial({"Rider flare",Mode::Creative,13,1,0,TerrainPreset::Superflat});
        trial.GenerateRows(Side);trial.dragons.reserve(64);
        Dragon flyer;flyer.id=71;flyer.breed=NightFury;flyer.tamed=true;flyer.travel=DragonTravel::Cruising;
        flyer.travelTime=120;flyer.x=55.5f;flyer.z=90.5f;flyer.y=245;flyer.vz=-11;
        trial.dragons={flyer};trial.mountedDragon=flyer.id;auto& d=trial.dragons[0];
        trial.player.x=d.x;trial.player.z=d.z;trial.player.y=d.y;
        auto ticks=[&](int n){while(n-->0)trial.StepDragons(1.f/60);};
        trial.player.pitch=-.85f;ticks(45);
        check(d.motion!=DragonMotion::Dive&&std::abs(d.y-245)<.1f,"looking diagonally down while coasting keeps altitude");
        trial.riderInput.forward=1;ticks(90);
        check(d.motion==DragonMotion::Dive&&d.vy< -6,"forward enables a diagonal dive");
        trial.riderInput.forward=0;
        for(int step=1;step<=9;++step){trial.player.pitch=std::lerp(-.85f,.8f,step/9.f);ticks(1);}
        ticks(20);
        check(d.flare.angle>.85f&&d.vz< -2&&d.finSpread.angle>.55f,"pull-up opens the wings and tail while carrying momentum");
        auto unpowered=d;trial.riderInput.descend=true;ticks(14);
        check(d.motion==DragonMotion::Climb&&d.liftingStroke&&d.shiftConsumed,"shift during flare commands a climbing stroke");
        float poweredY=d.vy;
        d=unpowered;trial.riderInput.descend=false;ticks(14);
        check(poweredY>d.vy+1,"loaded recovery stroke provides extra upward impulse");
        auto brakeRun=[&](float entry,int hz){
            d=flyer;d.vz=-entry;
            trial.riderInput={};trial.riderInput.forward=-1;trial.riderInput.brake=true;
            trial.player.yaw=trial.player.pitch=0;
            float previous=entry,afterOne=0,stopped=0;
            for(int n=1;n<=hz*16;++n){
                if(n==hz)trial.player.yaw=.65f;
                trial.StreamAround(d.x,d.z,2);trial.StepDragons(1.f/hz);
                const float speed=std::hypot(d.vx,d.vz);
                check(speed<=previous+.0001f&&previous-speed<8.f/hz&&d.vz<=.0001f&&std::abs(d.vx)<.003f,
                      "air brake spends momentum progressively along the original course");
                if(n==hz){
                    afterOne=speed;
                    check(speed>entry*.62f&&speed<entry*.94f&&d.flare.angle>.95f&&d.finSpread.angle>.85f&&
                          d.pitch>.30f&&d.pitch<.61f,"braking from level flight spreads the wings and pitches diagonally while still travelling");
                }
                if(speed<.001f&&stopped==0)stopped=float(n)/hz;
                previous=speed;
            }
            float distance=flyer.z-d.z;
            check(stopped>2&&stopped<15&&previous==0&&d.motion==DragonMotion::Hover&&std::abs(d.y-flyer.y)<.01f,
                  "sustained air brake settles into a stationary hover without going into reverse");
            std::cout<<"Level brake "<<entry<<" m/s at "<<hz<<" Hz: after 1 s "<<afterOne<<" m/s, "
                     <<distance<<" blocks, stopped at "<<stopped<<" s.\n";
            trial.player.yaw=0;
            return distance;
        };
        float normalDistance=brakeRun(11,60);
        float fastDistance=brakeRun(24,60);
        check(fastDistance>normalDistance*1.65f&&std::abs(brakeRun(24,30)-brakeRun(24,120))<.8f,
              "fast flight needs more room to brake at every update rate");
        d=flyer;d.vz=-24;trial.riderInput={};trial.riderInput.brake=true;ticks(6);
        const float releaseSpeed=-d.vz,releaseZ=d.z;
        trial.riderInput.brake=false;ticks(12);
        check(releaseSpeed>22&&-d.vz>releaseSpeed*.90f&&d.z<releaseZ-4&&d.brakePosture<.15f,
              "a short air-brake tap preserves speed and coasts when released");
        d=flyer;d.vz=-32;trial.riderInput={};ticks(60);
        float coastSpeed=-d.vz;
        d=flyer;d.vz=-32;trial.riderInput.brake=true;ticks(60);
        std::cout<<"High-speed coast and brake after one second: "<<coastSpeed<<" and "<<-d.vz<<" m/s.\n";
        check(-d.vz>22&&-d.vz<coastSpeed-2.f,"at high airspeed spread wings brake harder than coasting while retaining momentum");
        d=flyer;trial.riderInput={};trial.player.pitch=-1.48f;ticks(45);
        check(d.motion==DragonMotion::Dive&&d.vy< -4,"near-vertical dive works without forward input");
        for(int x=50;x<=60;++x)for(int z=60;z<96;++z)trial.Set({x,199,z},Block::Stone);
        d=flyer;d.y=201.6f;d.groundY=d.landingY=200;d.landingX=d.x;d.landingZ=d.z-3;
        d.vz=-4;d.vy=-2.4f;trial.player.pitch=0;
        bool flared=false;
        for(int i=0;i<360&&d.travel!=DragonTravel::Ground;++i){
            ticks(1);flared|=d.flare.angle>.9f&&d.y>200.15f;
        }
        float contactZ=d.z,landingSpeed=std::hypot(d.vx,d.vz);
        check(flared&&d.travel==DragonTravel::Ground&&landingSpeed>.4f,"a moving approach reaches the ground with open wings and forward momentum");
        ticks(24);
        check(d.z<contactZ-.15f&&std::hypot(d.vx,d.vz)<landingSpeed,"feet carry the remaining speed into the landing rollout");
        d=flyer;d.y=202;d.groundY=200;d.vz=-3;trial.riderInput.descend=true;ticks(28);
        check(d.travel==DragonTravel::Approaching&&d.flare.angle>.7f,"holding descend continues the landing flare");
        trial.riderInput.descend=false;ticks(1);trial.riderInput.descend=true;ticks(1);
        check(d.travel==DragonTravel::Cruising&&d.liftingStroke,"a fresh Shift press during approach starts a go-around");
    }
    {
        auto cadence=[&](bool fast,float turn){
            VoxelWorld sky({"Wing cadence",Mode::Creative,17,1,0,TerrainPreset::Superflat});
            sky.GenerateRows(Side);sky.dragons.reserve(128);
            Dragon flyer;flyer.id=81;flyer.breed=NightFury;flyer.tamed=true;flyer.y=205;flyer.z=85;flyer.x=60;
            flyer.travel=DragonTravel::Cruising;flyer.travelTime=300;flyer.vz=-6;
            sky.dragons={flyer};sky.mountedDragon=flyer.id;
            auto& d=sky.dragons.front();sky.player.x=d.x;sky.player.y=d.y;sky.player.z=d.z;
            sky.riderInput.forward=1;sky.riderInput.fast=fast;
            constexpr float dt=1.f/60;
            int strokes=0,glides=0,beats=0,totalBeats=0;float coastTime=0,longestCoast=0;
            for(int i=0;i<60*27;++i){
                sky.StreamAround(d.x,d.z,2);
                auto previous=d.motion;float phase=d.wing;
                sky.player.yaw=std::remainder(sky.player.yaw+turn*dt,2*PI);
                auto oldX=d.x,oldZ=d.z;
                sky.StepDragons(dt);
                for(const auto& sound:sky.dragonSounds)if(sound.call==DragonCall::Flap&&std::hypot(sound.x-oldX,sound.z-oldZ)<.001f){++beats;++totalBeats;}
                if(d.motion==DragonMotion::Flap&&previous!=d.motion)++strokes;
                if(d.motion==DragonMotion::Glide){
                    if(previous!=d.motion){
                        ++glides;
                        if(previous==DragonMotion::Flap){
                            if(beats<2||beats>4)std::cerr<<"Forward burst at frame "<<i<<", fast "<<fast<<", turn "<<turn<<", beats "<<beats<<"\n";
                            check(beats>=2&&beats<=4,"each forward burst drives two to four downstrokes");
                        }
                        beats=0;
                    }
                    else check(d.wing==phase,"gliding holds the wings between strokes");
                    coastTime+=dt;longestCoast=std::max(longestCoast,coastTime);
                }else coastTime=0;
            }
            check(strokes>=3&&glides>=3&&longestCoast>.5f,"normal and boosted forward flight alternate full strokes and visible glides");
            if(turn!=0)return totalBeats;
            sky.riderInput={};
            int supportBeats=0;float spreadTime=0;
            for(int i=0;i<60*10;++i){
                sky.StreamAround(d.x,d.z,2);auto previous=d.motion;sky.StepDragons(dt);
                if((d.motion==DragonMotion::Hover||d.motion==DragonMotion::Flap)&&previous==DragonMotion::Glide)++supportBeats;
                if(d.motion==DragonMotion::Glide)spreadTime+=dt;
                if(std::hypot(d.vx,d.vz)<1.1f&&d.holdingAltitude)
                    check(d.motion==DragonMotion::Hover,"stationary hover never pauses for a glide");
            }
            check(supportBeats>=1&&supportBeats<=3&&spreadTime>2,"released controls coast wings-out before settling into a hover");
            for(int i=0;i<180;++i){
                float phase=d.wing;auto before=d.motion;
                sky.StepDragons(dt);
                check(d.motion==DragonMotion::Hover&&d.wing!=phase&&before==DragonMotion::Hover,"stationary hover advances every wingbeat through recovery");
            }
            return totalBeats;
        };
        int straight=cadence(false,0);
        cadence(true,0);
        for(float turn:{-.9f,.9f}){
            int banked=cadence(false,turn);
            check(banked>straight,"a sustained bank in either direction adds downstrokes over equal flight time");
        }
    }
    {
        VoxelWorld arena(w.recipe);arena.GenerateRows(Side);
        Dragon source;source.id=11;source.breed=NightFury;source.x=50;source.y=150;source.z=50;
        Dragon victim=source;victim.id=12;victim.z=45;victim.tamed=true;
        arena.dragons={source,victim};
        arena.plasmaBolts.push_back({{50,151,50},{0,0,-140},{50,151,50},2.7f,false,source.id,1});
        arena.StepDragons(.06f);
        check(arena.plasmaBursts.size()==1&&arena.dragons[0].health==Dragon::MaxHealth&&arena.dragons[1].health==Dragon::MaxHealth-40,"fast plasma hits a same-species target in midair and excludes its caster");
        auto wingShot=[&](float distance){
            arena.plasmaBolts={{{54,151,50},{0,0,-140},{54,151,50},2.7f,false,source.id,0}};
            arena.StepDragons(.05f,{}, {}, {},[&](const Dragon& target,auto,auto)->std::optional<float>{
                return target.id==victim.id?distance:-1.f;
            });
        };
        int beforeWing=arena.dragons[1].health;
        wingShot(-1);
        check(arena.dragons[1].health==beforeWing,"projectile passing a gap in a posed wing misses");
        wingShot(4);
        check(arena.dragons[1].health==beforeWing-13,"a hit on a wing far from the torso deals direct damage exactly once");
        arena.dragons[0].breed=arena.dragons[1].breed=0;arena.dragons[1].z=arena.dragons[0].z-2;
        arena.dragons[0].yaw=0;arena.mountedDragon=source.id;arena.player.belt[0]={DragonStaff,1};
        int before=arena.dragons[1].health;
        check(arena.CommandDragon()&&arena.dragons[1].health<before,"a mounted dragon can bite another of its own species");
    }
    auto& hand=w.player.belt[w.player.selected];
    for(int i=0;i<DragonCount;++i){
        hand={DragonSpawnItem(i),1};
        check(KnownItem(int(hand.type))&&w.UseSpawnEgg(hand.type,{36+i,200,43})&&!hand.amount,"distinct dragon spawn eggs");
        check(w.dragons.back().breed==i,"spawn matched breed");
    }
    for(int breed=0;breed<DragonCount;++breed){
        int kind=BreedHatchKind(breed);
        check(HatchBreed(kind)==breed&&DragonHatchIndex(DragonHatchItem(kind))==kind&&
              DragonSpawnIndex(DragonHatchItem(kind))==-1&&DragonHatchIndex(DragonSpawnItem(breed))==-1,
              "spawn and incubation eggs round-trip independently for every breed");
    }
    static_assert(DragonHatchItem(FirstStingerHatch+1)==Block(2079)&&HatchBreed(FirstStingerHatch+1)==7);
    hand={DragonHatchItem(FirstStingerHatch+1),2};
    check(w.UseSpawnEgg(hand.type,{49,200,46})&&hand.amount==1&&w.nests.size()==1,"place incubation egg");
    check(!w.UseSpawnEgg(hand.type,{49,200,46})&&hand.amount==1,"prevent doubled nests");
    auto count=w.dragons.size();
    w.StepDragons(.1f);
    check(w.dragons.size()>=count&&w.nests[0].remaining<60,"incubation in loaded world");
    hand={StoneAxe,1,17};check(w.TossSlot(w.player.selected,1)&&w.drops.back().wear==17,"wear preserved on toss");
    w.player.belt[2]={StoneAxe,1,9};
    auto cap=GearItem(Gear::Hood);
    w.player.fittings[0]={cap,1,Durability(cap)-2};
    w.player.Hit(2);
    check(w.player.fittings[0].wear==Durability(cap)-1,"armor takes wear");
    auto file=dir/"dragons.realm";
    w.dragons[0].age=2417.125;
    check(w.Save(file),"save dragons");VoxelWorld restored({});
    check(restored.Restore(file),"restore dragons");
    check(restored.dragons.size()==w.dragons.size()&&restored.nests.size()==1&&restored.nests[0].kind==FirstStingerHatch+1,"restore nest type and population");
    check(restored.dragons.front().age==2417.125,"adult age persists beyond maturity");
    for(size_t i=0;i<w.dragons.size();++i){
        auto& d=w.dragons[i];
        check(d.female==restored.dragons[i].female,"sex persists across reload");
        auto s=d.Speeds(w.recipe.seed),saved=restored.dragons[i].Speeds(restored.recipe.seed);
        check(s.walk==saved.walk&&s.run==saved.run&&s.flight==saved.flight,"individual gaits survive reload");
        check(s.run>s.walk&&s.walk>0&&(s.flight>0)==DragonBreeds[d.breed].flies,"valid gait capabilities for every breed");
        Dragon sibling=d;sibling.id+=87;
        auto other=sibling.Speeds(w.recipe.seed);
        check(other.walk!=s.walk&&other.run!=s.run&&(!s.flight||other.flight!=s.flight),"gait traits differ within a breed");
    }
    check(std::any_of(w.dragons.begin(),w.dragons.end(),[](auto& d){return d.female;})&&
          std::any_of(w.dragons.begin(),w.dragons.end(),[](auto& d){return !d.female;}),"population has both sexes");
    {
        std::ifstream saved(file);std::ostringstream legacy;std::string line;
        while(std::getline(saved,line)){
            if(line.starts_with("dragonsV8 ")){
                std::istringstream header(line);std::string tag;int next,sites,live,eggs;
                header>>tag>>next>>sites>>live>>eggs;legacy<<"dragonsV1 "<<next<<' '<<sites<<' '<<live<<' '<<eggs<<'\n';
                for(int i=0;i<sites;++i){std::getline(saved,line);legacy<<line<<'\n';}
                for(int i=0;i<live;++i){
                    std::getline(saved,line);std::istringstream fields(line);
                    for(int j=0;j<14;++j){std::string value;fields>>value;legacy<<(j?" ":"")<<(j==12?"300":value);}legacy<<'\n';
                }
            }else legacy<<line<<'\n';
        }
        auto path=dir/"legacy-dragons.realm";std::ofstream(path)<<legacy.str();
        VoxelWorld previous({});check(previous.Restore(path),"V1 population migrates");
        for(size_t i=0;i<w.dragons.size();++i)check(previous.dragons[i].female==w.dragons[i].female,"old world receives stable sex");
    }
    check(restored.drops.back().wear==17&&restored.player.belt[2].wear==9&&restored.player.fittings[0].wear==Durability(cap)-1,"independent durability survives reload");
    restored.player.Hit(2);check(!restored.player.fittings[0].amount,"worn armor breaks");
    auto& drop=restored.drops.back();
    drop.x=restored.player.x;drop.y=restored.player.y+restored.player.Height()*.55f-.15f;drop.z=restored.player.z;
    drop.pickupAt=0;restored.StepDrops(.05f);
    check(restored.drops.empty()&&restored.player.belt[0].wear==17&&restored.player.belt[2].wear==9,"separate tools picked up with individual wear");
    restored.player.belt[0].Wear(Durability(StoneAxe)-17);
    check(!restored.player.belt[0].amount&&restored.player.belt[2].wear==9,"only exhausted tool breaks");
    restored.nests[0].remaining=.04f;
    restored.StepDragons(.06f);
    check(restored.nests.empty()&&std::any_of(restored.dragons.begin(),restored.dragons.end(),[](auto& d){return d.age<1&&d.breed==7&&d.coat==2;}),"hatch correct baby and skin");
    {
        VoxelWorld trial({"Dragon sight",Mode::Survival,94,1,0,TerrainPreset::Superflat});
        trial.GenerateRows(Side);
        trial.player.x=78;trial.player.z=74;trial.player.y=201;
        Dragon watcher;watcher.id=1;watcher.breed=7;watcher.x=watcher.homeX=50.5f;watcher.y=200;watcher.z=watcher.homeZ=50.5f;
        Goblin enemy;enemy.id=5;enemy.y=200;enemy.z=50.5f;enemy.x=67;
        trial.dragons={watcher};trial.dragons.reserve(32);trial.goblins={enemy};
        auto probe=[&]{trial.dragons[0].gaze.sense=0;trial.StepDragons(.025f);};
        probe();check(trial.dragons[0].gaze.focus==DragonFocus::None,"no target outside one chunk");
        trial.goblins[0].x=61;
        auto& d=trial.dragons[0];trial.Set({57,201,50},Block::Stone);
        probe();check(d.gaze.focus==DragonFocus::None,"solid wall blocks dragon vision");
        trial.Set({57,201,50},Block::Air);
        probe();check(d.gaze.focus==DragonFocus::Goblin,"hostile goblin takes target priority");
        trial.goblins[0].x=72;
        probe();check(d.gaze.focus!=DragonFocus::Goblin,"target lock lost outside one chunk");
        trial.goblins[0].x=d.x;trial.goblins[0].z=d.z-.75f;trial.goblins[0].health=1;d.yaw=0;
        probe();check(trial.goblins.empty()&&trial.goblinCorpses.size()==1,"dragon can defeat hostile mob");
        d.x=d.homeX=50.5f;d.z=d.homeZ=50.5f;d.y=200;
        for(int x=47;x<=54;++x)for(int z=43;z<=54;++z)trial.Set({x,199,z},Block::Stone);
        bool looking=false,lookedAway=false;
        int glanceFrames=0;
        d.gaze.glanceIn=.25f;d.groundPause=18;
        trial.animals[42]={50.5f,200,46,20};
        for(int i=0;i<520;++i){
            trial.StepDragons(.025f);
            looking|=d.gaze.focus==DragonFocus::Animal;
            if(d.gaze.focus==DragonFocus::Animal)++glanceFrames;
            lookedAway|=looking&&d.gaze.focus==DragonFocus::None;
            check(std::abs(d.gaze.lookYaw.angle)<=1.041f&&std::abs(d.gaze.lookPitch.angle)<=.661f,"gaze angles remain within neck limits");
        }
        check(looking&&lookedAway&&glanceFrames<85&&trial.animals.size()==1,"intermittent interest in nonhostile creatures");
        trial.animals.clear();
        Dragon twins;twins.id=17;twins.breed=Zippleback;twins.travelTime=110;twins.groundPause=15;
        twins.x=twins.z=twins.homeX=twins.homeZ=50.5f;twins.y=200;
        twins.gaze.glanceIn=twins.rightGaze.glanceIn=0;
        trial.dragons={twins};trial.animals[1]={54,200,46,20};trial.animals[2]={46,200,46,20};
        for(int frame=0;frame<18;++frame)trial.StepDragons(.025f);
        const auto& two=trial.dragons.front();
        check(two.gaze.focus==DragonFocus::Animal&&two.rightGaze.focus==DragonFocus::Animal&&
              two.gaze.subject!=two.rightGaze.subject&&two.gaze.lookYaw.angle*two.rightGaze.lookYaw.angle<-.1f,
              "Zippleback heads independently track two visible animals on opposite sides");
        trial.animals.clear();
        for(float sign:{-1.f,1.f}){
            Dragon turn;turn.id=24;turn.breed=3;turn.travel=DragonTravel::Cruising;turn.travelTime=30;
            turn.y=218;turn.x=turn.z=50.5f;turn.homeX=turn.x-80*sign;turn.homeZ=turn.z-30;turn.waypointX=turn.homeX;turn.waypointZ=turn.homeZ;turn.legTime=5;turn.cruiseHeight=52;turn.vz=-6;
            trial.dragons={turn};
            trial.StepDragons(.025f);auto& body=trial.dragons[0];
            check(sign*body.gaze.lookYaw.angle>std::abs(body.yaw)*2&&std::abs(body.gaze.neckYaw.angle)<std::abs(body.gaze.lookYaw.angle),"head anticipates body and neck follows");
            for(int i=0;i<28;++i)trial.StepDragons(.025f);
            check(sign*body.bank>.1f&&sign*body.yaw>.1f,"bank into left and right turns");
            check(body.legDrag.angle>0,"airborne legs have inertia");
        }
        std::cout<<"PASS: one-chunk sight, occlusion, neutral attention, attacks, head lead and both bank directions.\n";
    }
    {
        VoxelWorld shelf({"Landing shelf",Mode::Creative,13,1,0,TerrainPreset::Superflat});shelf.GenerateRows(Side);
        shelf.player.x=shelf.player.z=52;shelf.player.y=200.5f;
        for(int x=45;x<58;++x)for(int z=45;z<58;++z)shelf.Set({x,200,z},SlabFor(Block::Stone));
        auto egg=DragonSpawnItem(NightFury);shelf.player.belt[0]={egg,1};
        check(shelf.UseSpawnEgg(egg,{50,201,50}),"spawn flyer over slab landing site");
        shelf.dragons.reserve(32);auto& d=shelf.dragons.front();d.travel=DragonTravel::Approaching;d.travelTime=10;
        d.landingX=d.x;d.landingZ=d.z;d.landingY=200.5f;d.y=202;
        float touchdownSpeed=0;
        for(int i=0;i<320&&d.travel!=DragonTravel::Ground;++i){
            touchdownSpeed=std::abs(d.vy);shelf.StepDragons(.025f);
        }
        check(d.travel==DragonTravel::Ground&&d.y==200.5f,"touchdown follows a half-height slab");
        check(touchdownSpeed<.15f,"vertical speed tapers before foot contact");
        d.travelTime=0;shelf.StepDragons(.025f);shelf.StepDragons(.1f);
        auto path=dir/"launch-on-slab.realm";check(d.PreparingLaunch()&&shelf.Save(path),"save midway through a planted wingbeat");
        VoxelWorld reloaded({});check(reloaded.Restore(path),"restore planted launch");
        reloaded.dragons.reserve(32);auto& again=reloaded.dragons.front();reloaded.StepDragons(.025f);
        check(again.PreparingLaunch()&&again.y==200.5f&&again.vy==0,"loading a windup does not lift the feet early");
        for(int i=0;i<90&&again.PreparingLaunch();++i)reloaded.StepDragons(.025f);
        check(again.y-200.5f<.003f&&again.vy<.1f,"no height step or instant impulse on release after reloading");
        for(int i=0;i<28;++i)reloaded.StepDragons(.025f);
        check(again.y>200.5f&&again.vy>0&&std::hypot(again.vx,again.vz)>1,"restored wingbeat launches forward and up");
    }
    {
        VoxelWorld mountWorld({"Rider trials",Mode::Survival,13,1,0,TerrainPreset::Superflat});
        mountWorld.GenerateRows(Side);
        auto& p=mountWorld.player;p.x=51;p.z=49;p.y=200;
        for(int x=42;x<65;++x)for(int z=38;z<66;++z)mountWorld.Set({x,199,z},Block::Stone);
        p.belt[0]={DragonSpawnItem(NightFury),1};
        check(mountWorld.UseDragonEgg(p.belt[0].type,{50,200,50}),"rider trial spawn");
        mountWorld.dragons.reserve(64);
        auto& d=mountWorld.dragons.front();
        check(!mountWorld.UseDragon(d.id),"wild mount needs food");
        unsigned goal=d.TreatsNeeded(mountWorld.recipe.seed);
        check(goal>=10&&goal<=16,"Night Fury taming range");
        p.belt[0]={DragonTreat,int(goal)+1};
        check(mountWorld.UseDragon(d.id)&&!d.tamed&&d.trust==1,"first meal builds trust");
        check(mountWorld.UseDragon(d.id)&&d.trust==1&&p.belt[0].amount==int(goal),"no duplicate feeding on the same tick");
        auto partial=dir/"dragon-trust.realm";check(mountWorld.Save(partial),"save partial bond");
        VoxelWorld bond({});check(bond.Restore(partial)&&bond.dragons[0].trust==1&&bond.dragons[0].feedCooldown>0,"trust persists");
        bool challenged=false;
        for(unsigned meal=1;meal<goal;++meal){
            d.provoked=0;d.feedCooldown=0;
            check(mountWorld.UseDragon(d.id),"dragon accepts next meal");
            if(d.provoked>0){
                challenged=true;
                p.x=d.x;p.y=d.y;p.z=d.z-.8f;d.yaw=0;d.bite=0;
                int hp=p.health;mountWorld.StepDragons(.05f);
                check(p.health<hp&&d.gesture==DragonGesture::Bite,"wild dragon reacts with its melee attack");
            }
        }
        check(challenged&&d.tamed&&p.belt[0].amount==1&&!mountWorld.Mount(),"success after repeated feedings and resistance");
        p.health=100;
        d.age=4;check(!mountWorld.UseDragon(d.id),"hatchling cannot carry rider");d.age=300;
        d.breed=10;check(!mountWorld.UseDragon(d.id),"small adult cannot carry rider");d.breed=NightFury;
        check(mountWorld.UseDragon(d.id)&&mountWorld.Mount()==&d,"tamed adult accepts rider");
        p.yaw=d.yaw=0;
        for(float side:{-1.f,1.f}){
            float startX=d.x;
            mountWorld.riderInput={0,side};
            for(int i=0;i<125;++i)mountWorld.StepDragons(.02f);
            std::cout<<"Ground strafe "<<side<<" traveled "<<d.x-startX<<" m at yaw "<<d.yaw<<"\n";
            check((d.x-startX)*side>1&&-std::sin(d.yaw)*side>.9f,
                  "ground strafe turns the torso toward camera-relative travel");
        }
        mountWorld.riderInput={};
        mountWorld.riderInput.ascend=mountWorld.riderInput.launch=true;
        mountWorld.StepDragons(.05f);mountWorld.riderInput.launch=false;
        check(d.PreparingLaunch(),"mounted takeoff starts from planted wings");
        for(int i=0;i<125;++i)mountWorld.StepDragons(.05f);
        check(d.travel==DragonTravel::Cruising&&d.y>210,"rider can climb");
        mountWorld.riderInput={1,0};
        for(int i=0;i<25;++i)mountWorld.StepDragons(.05f);
        float slow=std::hypot(d.vx,d.vz);
        mountWorld.riderInput.fast=true;
        bool poweredStroke=false;
        for(int i=0;i<50;++i){
            mountWorld.StreamAround(d.x,d.z,2);
            const float previousBoost=d.flightBoost.angle,previousPower=d.wingPower;
            mountWorld.StepDragons(.05f);
            check(d.flightBoost.angle>=previousBoost&&d.flightBoost.angle-previousBoost<.06f,
                  "fast flight ramps the throttle without a step on key press");
            check(std::abs(d.wingPower-previousPower)<.11f,"beat frequency changes gradually within a stroke");
            poweredStroke|=d.motion==DragonMotion::Flap;
        }
        std::cout<<"Boost from "<<slow<<" to "<<std::hypot(d.vx,d.vz)<<" m/s, powered "<<poweredStroke<<"\n";
        check(std::hypot(d.vx,d.vz)>slow*1.5f&&poweredStroke,"boost builds speed with a powered wingbeat");
        {
            auto trial=[&](bool brake){
                VoxelWorld dive({"Dive",Mode::Survival,13,1,0,TerrainPreset::Superflat});
                dive.GenerateRows(Side);
                for(int x=46;x<=54;++x)for(int z=30;z<=55;++z)dive.Set({x,199,z},Block::Stone);
                dive.dragons.reserve(64);dive.dragons={d};auto& flyer=dive.dragons.front();
                flyer.x=50.5f;flyer.z=53.5f;flyer.y=242;flyer.yaw=0;flyer.pitch=0;flyer.groundY=200;
                flyer.vx=flyer.vy=flyer.vz=0;flyer.travel=DragonTravel::Cruising;flyer.steering={};
                dive.player.x=flyer.x;dive.player.y=flyer.y;dive.player.z=flyer.z;dive.player.yaw=0;dive.player.pitch=-1.46f;
                dive.mountedDragon=flyer.id;
                float early=0,late=0;bool spread=false;
                for(int i=0;i<200;++i){
                    if(brake&&flyer.y<220){dive.riderInput.brake=true;dive.riderInput.descend=true;}
                    dive.StepDragons(.04f);
                    if(i==12)early=-flyer.vy;
                    if(i==37)late=-flyer.vy;
                    spread|=flyer.motion==DragonMotion::Glide;
                    if(flyer.travel==DragonTravel::Ground)break;
                }
                check(late>early+7,"steep dive accelerates under gravity");
                if(brake)check(spread&&flyer.health==Dragon::MaxHealth&&dive.player.health==100,"spread wings brake before impact");
                else check(flyer.travel==DragonTravel::Ground&&flyer.y>=199.99f&&flyer.health<Dragon::MaxHealth&&dive.player.health<100,"swept dive impact damages dragon and rider");
            };
            trial(false);trial(true);
        }
        mountWorld.riderInput={0,1};
        bool inverted=false;float accumulated=0,last=d.bank;
        for(int i=0;i<60;++i){
            mountWorld.StepDragons(.05f);
            if(i==0)check(std::abs(d.riderRoll)>.001f&&d.wingRoll.Extent()<.001f,"mount rolls before wings respond to A/D");
            inverted|=std::cos(d.bank)<-.95f;
            accumulated+=std::remainder(d.bank-last,2*PI);last=d.bank;
        }
        check(inverted&&accumulated< -2*PI,"rider rolls continuously past inverted");
        // Faster mounts can reach the starting region boundary during the roll.
        mountWorld.StreamAround(d.x,d.z);
        mountWorld.riderInput={};p.belt[0]={DragonStaff,1};
        check(mountWorld.CommandDragon()&&!mountWorld.CommandDragon()&&p.belt[0].wear==1,"staff charge and cooldown");
        for(int i=0;i<75;++i)mountWorld.StepDragons(.045f);
        check(!mountWorld.plasmaBolts.empty(),"ridden Night Fury releases plasma without an AI target");
        check(std::abs(d.riderRoll)<.02f&&d.wingRoll.Extent()<.02f,"releasing ailerons levels the mount and opens both wings");
        for(float side:{-1.f,1.f}){
            mountWorld.riderInput={1,side};
            const float yaw=d.yaw;
            p.yaw=-yaw;p.pitch=0;d.vy=0;
            const float cruise=side<0?4.5f:18.f;
            d.steering={};d.vx=-cruise*std::sin(yaw);d.vz=-cruise*std::cos(yaw);
            const float level=d.y;
            for(int i=0;i<60;++i){
                mountWorld.StreamAround(d.x,d.z,2);mountWorld.StepDragons(.05f);
            }
            check(std::abs(std::remainder(d.yaw-yaw,2*PI))<.01f&&std::abs(d.y-level)<.35f&&std::abs(d.pitch)<.04f,
                  "a complete axial roll in level flight keeps height and pitch");
            p.yaw=-yaw+side*.8f;p.pitch=side*.45f;
            for(int i=0;i<28;++i){mountWorld.StreamAround(d.x,d.z,2);mountWorld.StepDragons(.05f);}
            check(side*std::remainder(yaw-d.yaw,2*PI)>.30f&&side*d.vy>1,
                  "the rider can steer and change pitch while still rolling");
            p.yaw=-d.yaw;p.pitch=0;
            check(d.wingRoll.tip.angle*side<-.85f&&d.motion==DragonMotion::Glide&&d.strokeRemaining==0,
                  "both roll directions tuck opposing wings and interrupt the powered stroke");
            bool beat=false;mountWorld.riderInput={1,0};
            for(int i=0;i<120;++i){
                mountWorld.StreamAround(d.x,d.z,2);mountWorld.StepDragons(.05f);
                if(d.Rolling())check(d.strokeRemaining==0,"wings finish the roll before driving again");
                beat|=d.motion==DragonMotion::Flap;
            }
            std::cout<<"Roll "<<side<<" finished: bank "<<d.riderRoll<<", wing "<<d.wingRoll.tip.angle
                     <<", position "<<d.x<<","<<d.y<<","<<d.z<<", speed "<<std::hypot(d.vx,d.vz)
                     <<", motion "<<int(d.motion)<<", stroke "<<beat<<"\n";
            check(std::abs(d.riderRoll)<.02f&&beat,"forward flight resumes its wingbeats after leveling");
        }
        auto save=dir/"mounted.realm";check(mountWorld.Save(save),"save riding in flight");
        VoxelWorld resumed({});check(resumed.Restore(save)&&resumed.Mount()&&resumed.Mount()->tamed,"restore mount and bond");
        check(std::abs(resumed.Mount()->bank-d.bank)<.001f&&resumed.DismountDragon()&&!resumed.Mount(),"bank persists and rider can get off");
    }
    {
        VoxelWorld companions({"Companion trials",Mode::Survival,13,1,0,TerrainPreset::Superflat});
        companions.GenerateRows(Side);
        auto& player=companions.player;player.x=55.5f;player.y=200;player.z=51.5f;
        for(int x=39;x<66;++x)for(int z=34;z<=65;++z)companions.Set({x,z>=47?199:198,z},Block::Stone);
        player.belt[0]={DragonSpawnItem(NightFury),1};
        check(companions.UseDragonEgg(player.belt[0].type,{51,200,51}),"companion spawn");
        companions.dragons.reserve(128);auto& d=companions.dragons.front();auto id=d.id;
        check(!companions.RecallDragon(id),"wild dragon cannot be recalled");
        d.tamed=true;d.hunger=69;d.yaw=player.yaw=0;
        check(companions.SetDragonOrder(id,DragonOrder::Sleep),"sleep order accepted");
        companions.StepDragons(.04f);check(d.motion==DragonMotion::Sleep,"sleep pose follows order");
        companions.SetDragonOrder(id,DragonOrder::Guard);
        companions.animals[15]={51.5f,200,49.7f,24};companions.DefendOwner(DragonFocus::Animal,15);
        companions.StepDragons(.04f);check(companions.animals[15].health<24,"guard retaliates against an animal");
        auto path=dir/"companion.realm";check(companions.Save(path),"companion saves");
        VoxelWorld loaded({});check(loaded.Restore(path)&&loaded.dragons.front().order==DragonOrder::Guard&&
            loaded.dragons.front().quarryId==15&&std::abs(loaded.dragons.front().hunger-69)<.1f,"orders and hunger survive reopening");
        companions.animals.clear();companions.SetDragonOrder(id,DragonOrder::Follow);
        d.x=650;check(companions.RecallDragon(id)&&companions.summonEffects.size()==2&&
            std::hypot(d.x-player.x,d.z-player.z)<14,"distant recall finds a safe arrival and emits effects");
        d.x=44.5f;d.z=51.5f;float oldX=d.x;
        check(companions.RecallDragon(id)&&d.x==oldX,"near recall does not teleport");
        auto called=dir/"dragon-returning.realm";check(companions.Save(called),"save an active recall");
        VoxelWorld reloaded({});check(reloaded.Restore(called)&&reloaded.FindDragon(id)&&reloaded.FindDragon(id)->returningToOwner,
              "active recall survives reopening the world");
        for(int k=0;k<180;++k)companions.StepDragons(.035f);
        check(std::hypot(d.x-player.x,d.z-player.z)<7,"nearby companion walks to owner");
        companions.mountedDragon=id;d.x=51.5f;d.z=49.5f;d.y=200;d.yaw=player.yaw=0;
        d.steering={};d.travel=DragonTravel::Ground;player.pitch=0;companions.riderInput.forward=1;
        bool tilted=false;
        for(int k=0;k<155;++k){companions.StepDragons(.035f);tilted|=d.pitch<-.06f;}
        check(d.z<46&&std::abs(d.y-199)<.02f&&tilted,"dragon descends a full block and tilts toward the lower foothold");
        for(int x=49;x<54;++x)for(int z=32;z<48;++z)companions.Set({x,201,z},Block::Stone);
        d.x=51.5f;d.z=44.5f;d.vx=d.vz=0;companions.riderInput.ascend=companions.riderInput.launch=true;
        companions.StepDragons(.05f);check(d.travel==DragonTravel::Ground&&d.y<200,"indoor dragon stays below the roof");
        companions.riderInput={};d.x=58.5f;d.z=58.5f;d.y=200;d.yaw=player.yaw=0;player.pitch=.35f;
        companions.riderInput.forward=1;companions.riderInput.fast=true;
        bool run=false,launch=false,airborneStride=false;
        for(int k=0;k<100;++k){
            const float wing=d.wing,stride=d.strideClock;
            companions.StepDragons(.035f);
            run|=d.motion==DragonMotion::Run;
            launch|=d.runningLaunch&&d.PreparingLaunch()&&d.wing!=wing&&std::hypot(d.vx,d.vz)>1;
            airborneStride|=d.runningLaunch&&d.y>d.landingY+.05f&&d.y<d.landingY+.35f*d.Size()
                &&d.strideClock>stride&&d.wing!=wing;
        }
        check(run&&launch&&airborneStride&&d.y>201&&d.z<55,"running launch carries both stride and wingbeat through liftoff");
    }
    {
        VoxelWorld sky({"Recall bearings",Mode::Creative,13,1,0,TerrainPreset::Superflat});
        sky.GenerateRows(Side);sky.dragons.reserve(128);
        auto& owner=sky.player;owner.x=-18.5f;owner.z=11.5f;owner.y=102;
        sky.StreamAround(owner.x,owner.z,256);
        auto start=[&](float dx,float dz,DragonTravel travel){
            Dragon d;d.id=81;d.breed=NightFury;d.tamed=true;d.order=DragonOrder::Roam;
            d.x=owner.x+dx;d.z=owner.z+dz;d.y=owner.y+3;
            d.yaw=std::atan2(-dx,-dz); // facing directly away from the owner
            d.travel=travel;d.travelTime=80;
            d.landingX=d.x+dx;d.landingZ=d.z+dz;d.landingY=-60;
            sky.dragons={d};sky.summonEffects.clear();
            check(sky.RecallDragon(d.id)&&sky.summonEffects.empty(),"within-range recall uses flight");
        };
        auto distance=[&](){auto& d=sky.dragons.front();return std::hypot(d.x-owner.x,d.z-owner.z);};
        for(auto offset:std::array<std::array<float,2>,5>{{{32,0},{-32,0},{0,32},{0,-32},{-24,24}}}){
            start(offset[0],offset[1],DragonTravel::Cruising);
            float initial=distance(),furthest=initial;
            for(int k=0;k<340;++k){sky.StepDragons(.04f);furthest=std::max(furthest,distance());}
            std::cout<<"Recall from ("<<offset[0]<<","<<offset[1]<<"): initial "<<initial<<", furthest "<<furthest<<", final "<<distance()<<" blocks\n";
            check(furthest<initial+.15f&&distance()<7.f,"a recalled dragon facing away turns toward the owner on every bearing");
        }
        start(24,2,DragonTravel::Approaching);
        for(int k=0;k<45;++k)sky.StepDragons(.04f);
        check(sky.dragons.front().travel==DragonTravel::Cruising&&distance()<24.1f,"recall abandons a previous landing target");
        owner.x+=27;owner.z-=23;
        for(int k=0;k<450;++k)sky.StepDragons(.04f);
        check(distance()<7&&std::abs(sky.dragons.front().y-owner.y)<7,"recall tracks a moving airborne owner");
        // A platform above the plain must be selected at the owner's elevation.
        for(int x=int(owner.x)-9;x<=int(owner.x)+9;++x)
            for(int z=int(owner.z)-9;z<=int(owner.z)+9;++z)sky.Set({x,101,z},Block::Stone);
        start(-30,0,DragonTravel::Cruising);
        for(int k=0;k<600;++k)sky.StepDragons(.04f);
        const auto& landed=sky.dragons.front();
        check(landed.travel==DragonTravel::Ground&&std::abs(landed.y-owner.y)<.1f&&distance()<7&&distance()>1.5f,
              "recall lands beside the owner on their elevated platform");
        start(-29,0,DragonTravel::Ground);
        auto& launch=sky.dragons.front();
        Block ground;
        launch.y=launch.groundY=sky.RainSurface(int(std::floor(launch.x)),int(std::floor(launch.z)),ground);
        owner.y=launch.y;
        bool tookOff=false;
        for(int k=0;k<500;++k){
            sky.StepDragons(.04f);
            tookOff|=launch.travel==DragonTravel::Climbing;
            check(distance()<29.15f,"takeoff from rest never propels a recalled dragon away from its owner");
        }
        check(tookOff&&distance()<7,"grounded dragon launches, turns and follows the call");
        start(20.f*Chunk-.1f,0,DragonTravel::Cruising);sky.dragons.front().vx=9;
        for(int k=0;k<1150;++k)sky.StepDragons(.04f);
        check(distance()<7&&sky.summonEffects.empty(),"outward momentum at the recall boundary cannot suspend the return flight");
    }
    auto old=restored.AirVelocity(50,202,50);
    restored.wakes.push_back({50,202,50,4,6,0});
    auto near=restored.AirVelocity(50,202,50),far=restored.AirVelocity(62,202,50);
    check(near[1]<old[1]-5&&far[1]==0,"local downwash");
    bool wingbeat=false,airborne=false,gliding=false,diving=false;
    float diveSpeed=0,glideSpeed=0,maxCruiseHeight=0,longestLeg=0;
    uint32_t lastLeg=0;int cruiseLegs=0;
    auto flyer=restored.dragons[0];
    flyer.x=flyer.homeX=92.5f;flyer.z=flyer.homeZ=92.5f;
    Block floor;flyer.y=flyer.groundY=restored.RainSurface(92,92,floor);
    float startingY=flyer.y;
    restored.player.x=92;restored.player.z=92;restored.dragons={flyer};
    int plantedFrames=0,landingStrokes=0;bool pushedOff=false;
    bool landing=false,landed=false,walked=false,tookOffAgain=false;
    bool bankedLeft=false,bankedRight=false,stationaryHover=false;
    for(int i=0;i<5800;++i){
        const auto& prev=restored.dragons[0];
        bool windup=prev.PreparingLaunch(),approaching=prev.travel==DragonTravel::Approaching;
        float prevY=prev.y,prevWing=prev.wing;
        restored.AdvanceClock(.04);restored.weatherTime+=.04;restored.StepDragons(.04f);
        const auto& d=restored.dragons[0];
        if(windup&&d.PreparingLaunch()){
            check(d.motion==DragonMotion::Takeoff&&d.y==prevY&&d.vy==0,"feet stay planted through the preparatory wingbeat");
            if(d.wing!=prevWing)++plantedFrames;
        }
        if(windup&&!d.PreparingLaunch()){
            check(d.vy>=0&&d.vy<.20f&&std::hypot(d.vx,d.vz)<.20f&&d.weights[size_t(DragonMotion::Takeoff)]>.8f,
                  "lift builds from rest after the preparatory downstroke");
            pushedOff=true;
        }
        if(approaching&&d.travel==DragonTravel::Approaching&&d.y-d.landingY<2){
            check(d.motion==DragonMotion::Land&&d.wing!=prevWing,"landing wingbeat keeps advancing before contact");
            if(d.wing<prevWing)++landingStrokes;
        }
        if(approaching&&d.travel==DragonTravel::Ground)
            check(d.y==d.landingY&&d.vy==0,"folding starts at contact with support");
        wingbeat|=(d.motion==DragonMotion::Flap||d.motion==DragonMotion::Climb)&&!restored.wakes.empty();airborne|=d.y>startingY+3;gliding|=d.motion==DragonMotion::Glide;diving|=d.motion==DragonMotion::Dive;
        if(d.travel==DragonTravel::Cruising){
            stationaryHover|=d.motion==DragonMotion::Hover&&std::hypot(d.vx,d.vz)<.45f&&std::abs(d.vy)<.9f;
            maxCruiseHeight=std::max(maxCruiseHeight,d.y-d.groundY);
            if(d.routeStep!=lastLeg){
                ++cruiseLegs;lastLeg=d.routeStep;
                longestLeg=std::max(longestLeg,std::hypot(d.waypointX-d.x,d.waypointZ-d.z));
            }
        }
        landing|=d.travel==DragonTravel::Approaching;
        landed|=landing&&d.travel==DragonTravel::Ground&&std::abs(d.y-d.landingY)<.08f;
        walked|=landed&&d.motion==DragonMotion::Walk&&std::hypot(d.x-d.landingX,d.z-d.landingZ)>.15f;
        tookOffAgain|=walked&&d.travel==DragonTravel::Climbing;
        if(d.travel==DragonTravel::Cruising&&std::abs(d.roll.velocity)<.35f){
            bankedLeft|=d.bank>.15f&&d.steering.angle>.25f;
            bankedRight|=d.bank<-.15f&&d.steering.angle<-.25f;
        }
        float speed=std::hypot(d.vx,d.vz);
        if(d.motion==DragonMotion::Dive)diveSpeed=std::max(diveSpeed,speed);
        if(d.motion==DragonMotion::Glide)glideSpeed=std::max(glideSpeed,speed);
    }
    std::cout<<"Flight: flap="<<wingbeat<<" airborne="<<airborne<<" glide="<<gliding<<" dive="<<diving<<" horizontal peak="<<glideSpeed<<"/"<<diveSpeed<<" y="<<restored.dragons.front().y<<" floor="<<restored.dragons.front().groundY<<'\n';
    check(wingbeat&&airborne&&gliding&&diving&&diveSpeed>glideSpeed&&glideSpeed>0,"dragon executes powered flight, glide and dive");
    std::cout<<"Cruise legs="<<cruiseLegs<<" longest="<<longestLeg<<" peak clearance="<<maxCruiseHeight<<'\n';
    check(cruiseLegs>=3&&longestLeg>=35&&maxCruiseHeight>=100&&stationaryHover,"dragon navigates long flight legs above the terrain");
    check(bankedLeft||bankedRight,"dragon leans into the moving turn");
    check(plantedFrames>=5&&pushedOff&&landingStrokes>0,"powered launch and touchdown were observed");
    check(landing&&landed&&walked&&tookOffAgain,"flyer lands on the terrain, walks, and takes off again");
    auto victim=restored.dragons.front();victim.x=restored.player.x=93.5f;victim.z=restored.player.z=92.5f;
    victim.y=restored.player.y=startingY+15;victim.vy=-2;victim.health=1;
    restored.dragons={victim};auto orbs=restored.experienceOrbs.size();
    check(restored.StrikeDragon(victim.id,StoneAxe)&&restored.dragonCorpses.size()==1&&restored.dragons.empty(),"lethal hit leaves a dragon body");
    check(restored.dragonCorpses[0].pose.id==victim.id&&restored.dragonCorpses[0].pose.vy==-2&&
          restored.experienceOrbs.size()==orbs+1&&!restored.StrikeDragon(victim.id,StoneAxe),"death retains motion and pays out once");
    for(int i=0;i<36;++i)restored.StepDragons(.1f);
    check(!restored.dragonCorpses.empty(),"airborne body has time to fall before sinking");
    for(int i=0;i<300;++i)restored.StepDragons(.1f);
    check(restored.dragonCorpses.empty(),"dragon corpse expires after the sink");
    std::cout<<"PASS: dragon life cycle, sex, age, legacy save migration, landing, walking and delayed death.\n";
}
}


