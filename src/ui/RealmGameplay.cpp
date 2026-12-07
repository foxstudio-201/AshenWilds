#include "ui/TitleScreen.h"
#include "render/Genesis.h"
#include "world/Ecology.h"
#include <algorithm>
#include <cmath>

using namespace wilds;
namespace {
VoxelWorld::WeatherStrength weatherStrength(const GraphicsSettings& s){
    return {s.stormEffects*s.stormIntensity*.01f,s.tornadoEffects*s.tornadoIntensity*.01f,
            s.debrisEffects*.65f,s.debrisEffects*s.debrisThrow*.01f};
}
int rainFilmRadius(const GraphicsSettings& settings){
    return std::min(settings.puddleRadius,settings.viewDistance*Chunk);
}
bool placementModifier(const Controls& controls){
    return controls.GameInput(Controls::Descend,true)||IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);
}
}
void TitleScreen::EnterRealm(){
    scene_.SetAppearance(WornLook());
    dragonWheel_=dragonTargeting_=0;dragonRoster_=false;rideSlide_=0;ridePortrait_.reset();dragonPictures_={};
    chatOpen_=false;chatVisible_=0;chatInput_.clear();
    guardCursor_=false;
    itemLabelTime_=1.8f;
    audio_.ResetScene();
    pickupVisible_.clear();pickupSpacing_=0;
    currentRegion_.clear();candidateRegion_.clear();regionTime_=regionDwell_=0;
    realm_->weatherStrength=weatherStrength(graphics_);
    realmView_.EnterView(realm_->player.yaw);
    realmView_.UpdateWeather(*realm_,0,rainFilmRadius(graphics_),graphics_.floatingMist&&graphics_.mistDensity>0);
    scene_.ResetTravelerPose();
    miningTarget_.reset();miningProgress_=0;
    miningCooldown_=brushClock_=strokeClock_=0;wetBefore_=false;motion_={};waterClock_=saveClock_=swingTime_=equipTime_=damage_=heartbeat_=0;
    if(realm_->player.health==0){BeginDeath();}
    else if(loadingSaved_)ReturnToGame();else BeginArrival();
    TraceLog(LOG_INFO,"REALM: playable seed %lld, mode %d",static_cast<long long>(realm_->recipe.seed),int(realm_->recipe.mode));
}
void TitleScreen::BeginArrival(){
    passage_=0;damage_=0;scene_.ResetTravelerPose();Enter(Page::Arrival);
    DisableCursor();TraceLog(LOG_INFO,"PASSAGE: arrival, controls locked");
}
void TitleScreen::BeginDeath(){
    chatOpen_=false;DisableCursor();
    realm_->player.station.reset();realm_->mountedDragon=0;realm_->riderInput={};
    soulJourney_=returningSoul_=false;passage_=0;Enter(Page::Dying);realmView_.BeginDeath(scene_,*realm_);
    TraceLog(LOG_INFO,"PASSAGE: death, ragdoll active");
}
void TitleScreen::WalkRealm(float delta){
    auto& w=*realm_;auto& p=w.player;
    auto strikingAnvil=p.forging;
    bool impactDue=strikingAnvil&&strikingAnvil->pendingHit;
    w.StepCraft(delta);
    if(impactDue&&!strikingAnvil->pendingHit&&strikingAnvil->sparkAge==0){
        auto q=strikingAnvil->Contact();
        audio_.HammerStrike(strikingAnvil->onMark,{q[0],q[1],q[2]});
        realmView_.HammerImpact(strikingAnvil->onMark);
    }
    realmView_.StepPlacement(w,std::clamp(delta,0.f,.15f));
    w.StreamAround(p.x,p.z,1);float dt=std::clamp(delta,0.f,.09f);
    bool creative=w.recipe.mode==Mode::Creative,adventure=w.recipe.mode==Mode::Adventure;
    const bool playing=page_==Page::Playing&&!chatOpen_&&!dragonWheel_;
    const bool inputEnabled=playing&&!strikingAnvil;
    int pad=-1;for(int i=0;i<4;++i)if(IsGamepadAvailable(i)){pad=i;break;}
    auto axis=[&](int n){float a=!inputEnabled||pad<0?0:GetGamepadAxisMovement(pad,n);return std::abs(a)>controls_.deadzone*.01f?a:0.f;};
    auto key=[&](Controls::Gameplay action,bool hold=false){
        if((action==Controls::Break&&guiHeldAction_[0])||(action==Controls::Place&&guiHeldAction_[1]))return false;
        return inputEnabled&&controls_.GameInput(action,hold);
    };
    auto mouse=captureLook_||!inputEnabled?Vector2{}:GetMouseDelta();captureLook_=false;
    const float mouseGain=.0023f*graphics_.mouseSpeed*.01f,padGain=dt*graphics_.padSpeed*.01f;
    realmView_.Look(p,{mouse.x*mouseGain+axis(GAMEPAD_AXIS_RIGHT_X)*2.9f*padGain,
        mouse.y*mouseGain*(graphics_.invertMouse?1:-1)+axis(GAMEPAD_AXIS_RIGHT_Y)*2.4f*padGain*(graphics_.invertPad?1:-1)},key(Controls::Perspective),key(Controls::Orbit,true),dt);
    if(p.forging&&playing){
        auto q=p.forging->Contact();
        float dx=q[0]-p.x,dz=q[2]-p.z,turn=1.f-std::exp(-7.f*dt);
        p.yaw+=std::remainder(std::atan2(dx,-dz)-p.yaw,2*PI)*turn;
        p.pitch=std::lerp(p.pitch,std::atan2(q[1]-p.y-p.Eye(),std::max(.25f,std::hypot(dx,dz))),turn);
        auto forgeButton=[&](Controls::Gameplay action){
            return !guiHeldAction_[action==Controls::Place]&&controls_.GameInput(action);
        };
        if(forgeButton(Controls::Place)&&p.forging->stroke==0)p.forging.reset();
        else if(forgeButton(Controls::Break))p.SwingForge();
    }
    float f=float(key(Controls::Forward,true))-float(key(Controls::Reverse,true))-axis(GAMEPAD_AXIS_LEFT_Y);
    float s=float(key(Controls::StrafeRight,true))-float(key(Controls::StrafeLeft,true))+axis(GAMEPAD_AXIS_LEFT_X);
    const MoveInput input{f,s,key(Controls::Jump,true),key(Controls::Descend,true),key(Controls::Sprint,true),key(Controls::Jump),key(Controls::Forward)};
    const int health=p.health;
    audio_.Listen(realmView_.Camera(p),graphics_.surround,graphics_.surroundWidth,graphics_.headphoneAudio,graphics_.earStrength);
    const bool wasGrounded=motion_.Grounded();
    w.weatherStrength=weatherStrength(graphics_);
    w.StepWeather(dt);
    bool leftMount=w.mountedDragon&&key(Controls::Interact)&&w.DismountDragon();
    if(w.mountedDragon){
        w.riderInput={std::clamp(f,-1.f,1.f),std::clamp(s,-1.f,1.f),input.jump,input.sneak,input.sprint,input.jumpPressed,
                      key(Controls::Reverse,true)||axis(GAMEPAD_AXIS_LEFT_Y)>.18f,
                      key(Controls::Break,true)||key(Controls::Place,true),!inputEnabled};
        w.StepTemperature(dt);
    }else{
        if(leftMount)motion_={};
        motion_.Update(w,input,delta);
    }
    w.StepFallingTrees(dt);
    w.StepFish(dt);
    w.StepGoblins(dt,[&](const Goblin& g){return realmView_.GoblinEyes(g);});
    std::optional<std::array<float,3>> muzzle;
    if(auto mount=w.Mount();mount&&mount->chargeTime>0&&mount->chargeTime<=dt&&(!mount->chargingStaff||!w.riderInput.abilityHeld)){
        auto socket=realmView_.DragonMuzzle(*mount);
        muzzle=std::array<float,3>{socket.x,socket.y,socket.z};
    }
    w.StepDragons(dt,muzzle,[&](const Dragon& dragon,float x,float y,float z){return realmView_.DragonBodyFits(w,dragon,x,y,z);},
                  [&](const Dragon& dragon,bool second){return realmView_.DragonEyes(dragon,second);},
                  [&](const Dragon& dragon,auto p,auto dir){return realmView_.DragonRayDistance(dragon,p,dir);});
    realmView_.SyncRider(scene_,w);
    w.StepExperience(dt);
    if(wasGrounded&&!motion_.Grounded()&&input.jump)audio_.Play(GameAudio::Jump,.82f);
    damage_=std::max(0.f,damage_-dt*1.32f);heartbeat_+=dt;
    if(health>p.health){audio_.Play(GameAudio::Hurt);damage_=std::min(1.f,.55f+(health-p.health)*.018f);TraceLog(LOG_INFO,"HEALTH: %d -> %d",health,p.health);}
    if(!p.health){if(page_==Page::Inventory)StowCarried();BeginDeath();return;}
    w.AdvanceClock(std::max(0.f,delta));
    swingTime_=std::max(0.f,swingTime_-dt);equipTime_=std::max(0.f,equipTime_-dt);
    std::vector<Stack> collected;
    if(w.StepDrops(dt,&collected))itemLabelTime_=1.5f;
    UpdateTravelNotices(dt,collected,playing);
    w.StepDesert(dt);
    auto aim=inputEnabled?realmView_.Target(w):std::nullopt;
    int previous=p.selected;
    for(int i=0;i<int(p.belt.size());++i)if(inputEnabled&&IsKeyPressed(KEY_ONE+i))p.selected=i;
    int step=int(key(Controls::Material))-int(key(Controls::PreviousSlot));
    p.selected=(p.selected+step+9)%9;
    if(key(Controls::DropItem)&&w.TossSlot(p.selected,1))equipTime_=.18f;
    if(previous!=p.selected){itemLabelTime_=2;equipTime_=.24f;}
    itemLabelTime_=std::max(0.f,itemLabelTime_-dt);
    const bool nearShrine=std::hypot(p.x-w.beacon.x-.5f,p.z-w.beacon.z-.5f)<4 && std::abs(p.y-w.beacon.y)<5;
    BlockGesture gesture=BlockGesture::None;
    const Block usedItem=p.belt[p.selected].amount?p.belt[p.selected].type:Block::Air;
    const bool placeFirst=placementModifier(controls_)&&p.belt[p.selected].amount>0&&usedItem!=Block::Air&&KnownBlock(int(usedItem))&&
                          !IsDesertIngredient(usedItem)&&(creative||(usedItem!=Block::Water&&usedItem!=TerrainLava));
    const bool useShrine=!placeFirst&&nearShrine&&aim&&aim->tumbleweed<0&&w.Get(aim->solid.x,aim->solid.y,aim->solid.z)==Block::Shrine&&key(Controls::Place);
    miningCooldown_=std::max(0.f,miningCooldown_-dt);
    const bool mainSword=usedItem==IronShortSword;
    const bool offSword=p.Offhand().type==IronShortSword&&p.Offhand().amount&&!CarryBlock(usedItem);
    const bool sword=mainSword||offSword;
    const bool usable=IsWoodBucket(usedItem)||EggFor(usedItem)||IsDragonEgg(usedItem)||usedItem==DragonStaff;
    const bool itemGuard=usedItem!=Block::Air&&!CarryBlock(usedItem)&&(!KnownBlock(int(usedItem))||IsDesertIngredient(usedItem))&&(!usable||!aim)&&!(usedItem==CactusFruit&&!creative&&p.hunger<Traveler::MeterMax);
    const bool guard=key(Controls::Place,true)&&!useShrine&&!p.forging&&!w.mountedDragon&&
        (sword||itemGuard||(usedItem==Block::Air&&!CarryBlock(p.Offhand().type)&&(p.Offhand().amount||!aim)));
    guardCursor_=guard&&(usedItem!=Block::Air||p.Offhand().amount);
    const bool rightUse=!guard&&key(Controls::Place);
    bool dragonUse=leftMount;
    if(inputEnabled&&dragonTargeting_&&key(Controls::Break)){
        auto target=realmView_.AimedCreature(w,32,true);
        if(target&&w.SetDragonOrder(dragonTargeting_,DragonOrder::Attack,target->dragon?DragonFocus::Dragon:target->animal?DragonFocus::Animal:DragonFocus::Goblin,target->id))
            dragonTargeting_=0;
        dragonUse=true;
    }
    if(!leftMount&&!w.mountedDragon&&(rightUse||key(Controls::Interact))){
        bool companionMenu=rightUse&&(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT));
        if(auto target=realmView_.AimedCreature(w,companionMenu?10.f:4.f);target&&target->dragon){
            if(companionMenu&&target->tamed){
                dragonWheel_=target->id;dragonTargeting_=0;dragonWheelAge_=0;EnableCursor();
                auto view=graphics_.Viewport();SetMousePosition(int(view.x+Width()*.5f),int(view.y+Height()*.5f));dragonUse=true;
            }else if(w.UseDragon(target->id)){
                dragonUse=true;equipTime_=.2f;motion_={};
            }
        }
    }
    if(auto mount=w.Mount())ridePortrait_=*mount;
    rideSlide_=std::clamp(rideSlide_+dt*(w.mountedDragon?3.4f:-4.2f),0.f,1.f);
    if(!dragonUse&&w.mountedDragon&&usedItem==DragonStaff&&
       (rightUse||key(Controls::Break)))w.CommandDragon(true);
    bool onFoot=!w.mountedDragon&&!dragonUse&&!strikingAnvil;
    if(!onFoot)aim.reset();
    const bool pressedStrike=key(Controls::Break);
    const bool bareTree=onFoot&&!creative&&usedItem==Block::Air&&aim&&aim->tumbleweed<0&&[&]{
        const Cell c=aim->solid;
        const Block b=w.Get(c.x,c.y,c.z);
        return IsTrunk(b)||TreePart(b);
    }();
    // A fresh punch can make contact immediately. Holding repeats at the swing cadence.
    const bool repeatStrike=miningCooldown_<=0&&(pressedStrike||key(Controls::Break,true));
    const auto* tool=ToolFor(usedItem);
    const float exertion=tool?4.f*tool->mass:0.f;
    const bool striking=onFoot&&!guard&&!sword&&(repeatStrike||(bareTree&&pressedStrike))&&(creative||p.stamina>=exertion);
    if(striking){
        miningCooldown_=tool?1.f/tool->attacksPerSecond:.42f;
        if(!creative)p.stamina-=exertion;
    }
    if(sword&&onFoot&&!guard&&repeatStrike){
        const auto& weapon=*ToolFor(IronShortSword);
        float cost=4.f*weapon.mass;
        if(creative||p.stamina>=cost){
            const bool left=offSword&&(!mainSword||nextSwordLeft_);
            gesture=left?BlockGesture::SlashLeft:BlockGesture::SlashRight;
            nextSwordLeft_=!left;
            miningCooldown_=1.f/weapon.attacksPerSecond;
            if(!creative)p.stamina-=cost;
            audio_.Play(GameAudio::Strike,.55f);
        }
    }
    const bool useBench=onFoot&&rightUse&&!placeFirst&&aim&&aim->tumbleweed<0&&w.OpenBench(aim->solid);
    if(useBench){OpenPack();catalogue_=false;}
    const bool gathered=onFoot&&rightUse&&!adventure&&!placeFirst&&!useBench&&aim&&aim->tumbleweed<0&&w.GatherFragments(aim->solid);
    if(gathered){gesture=BlockGesture::Place;swingTime_=.30f;audio_.BlockSound(StoneFragments,GameAudio::BlockAction::Hit,aim->solid);}
    const bool building=onFoot&&rightUse&&!useBench&&!gathered;
    if(striking||building){gesture=striking?BlockGesture::Break:BlockGesture::Place;swingTime_=.3f;}
    const bool ate=building&&!creative&&!useShrine&&p.EatSelected();
    if(building&&!useShrine&&(EggFor(usedItem)||IsDragonEgg(usedItem))){
        bool aquatic=FishEgg(usedItem);
        auto target=aquatic?realmView_.Target(w,true):aim;
        if(target&&target->tumbleweed<0){
            Cell at=target->solid;
            if(!aquatic||!w.Water(at.x,at.y,at.z))at=target->adjacent;
            if(w.UseSpawnEgg(usedItem,at)){equipTime_=.2f;itemLabelTime_=1.5f;}
        }
    }
    if(building&&!adventure&&!useShrine&&IsWoodBucket(usedItem)){
        auto liquidAim=realmView_.Target(w,true);
        if(liquidAim&&liquidAim->tumbleweed<0&&w.UseWoodBucket(liquidAim->solid,liquidAim->adjacent)){
            audio_.Play(GameAudio::Splash,.65f);
            itemLabelTime_=1.5f;equipTime_=.15f;
        }
    }
    const bool digging=!sword&&(key(Controls::Break,true)||striking);
    if(onFoot&&digging)if(const auto mob=realmView_.AimedCreature(w,4)){
        if(striking&&usedItem==Block::Air){
            bool hit=mob->fish?w.StrikeFish(mob->id,usedItem):mob->dragon?w.StrikeDragon(mob->id,usedItem):w.StrikeGoblin(mob->id,usedItem);
            if(hit&&!creative&&ToolFor(usedItem))p.belt[p.selected].Wear();
        }
        aim.reset();
    }
    if(striking&&bareTree&&aim){
        const int before=p.health;
        p.health=std::max(0,before-1);
        if(!p.health)p.deathCause=Traveler::Cause::TreeImpact;
        damage_=std::max(damage_,.55f);audio_.Play(GameAudio::Hurt);
        TraceLog(LOG_INFO,"HEALTH: bare-hand tree impact %d -> %d",before,p.health);
        if(!p.health){BeginDeath();return;}
    }
    bool broken=creative&&striking;
    if(!creative&&!adventure&&!building&&aim&&aim->tumbleweed<0&&digging){
        auto c=aim->solid;Block b=w.Get(c.x,c.y,c.z);
        if(miningTarget_!=c||miningTool_!=usedItem){miningTarget_=c;miningTool_=usedItem;miningProgress_=0;}
        float duration=MiningSeconds(b,usedItem,w.At(c.x,c.z).height-c.y);
        if(CanMine(b,usedItem)){miningProgress_+=dt/duration;broken=miningProgress_>=1;}
        else miningTarget_.reset();
    }else{miningTarget_.reset();miningProgress_=0;}
    if(striking&&!aim)audio_.Play(GameAudio::Strike,.55f);
    if(!adventure&&aim&&aim->tumbleweed>=0&&striking){
        if(w.BreakTumbleweed(aim->tumbleweed)){audio_.BlockSound(Block::Leaves,GameAudio::BlockAction::Break,aim->solid);gesture=BlockGesture::Break;realmView_.BreakParticles(aim->solid,StickItem);}
    }
    if(!adventure && aim&&aim->tumbleweed<0){
        Cell target=aim->solid;
        if(key(Controls::Break)||key(Controls::Place))swingTime_=.30f;
        if(striking&&!broken)audio_.BlockSound(w.Get(target.x,target.y,target.z),GameAudio::BlockAction::Hit,target);
        if(broken&&w.Get(target.x,target.y,target.z)!=StoneFragments){
            Block item=w.Get(target.x,target.y,target.z);
            bool felled=false;
            if(graphics_.treeFelling!=0&&IsTrunk(item)){
                const float bearing=GetRandomValue(0,65535)*(2.f*PI/65536.f);
                felled=w.FellTree(target,std::cos(bearing),std::sin(bearing),graphics_.treeFelling==2);
            }
            if(felled||w.Set(target,TallGrass(item)?CutGrass(item):Block::Air)){
                int mineral=MineralIndex(item);
                if(!creative){p.GainExperience(mineral>=0?int(Minerals[mineral].hardness*2):1);if(ToolFor(usedItem))p.belt[p.selected].Wear();}
                gesture=BlockGesture::Break;
                realmView_.BreakParticles(target,item);
                audio_.BlockSound(item,GameAudio::BlockAction::Break,target);
                const bool cutReleasedByAnimation=felled&&w.fallingTrees.back().cells.front().cell==target;
                if(!cutReleasedByAnimation&&(felled||!creative||IsCactus(item)))w.DropMined(target,item,usedItem);
                miningTarget_.reset();miningProgress_=0;
            }
        }
        if(!ate&&!useShrine&&!IsWoodBucket(usedItem)&&KnownBlock(int(usedItem)) && building){
            auto& stack=p.belt[p.selected];Block item=stack.type;
            Cell q=aim->PlacementCell(w);
            const Cell support{target.x-aim->adjacent.x,target.y-aim->adjacent.y,target.z-aim->adjacent.z};
            const int facing=FacingDirection(p.yaw);
            auto placed=[&](Cell cell,Block state,Block previous=Block::Air){
                realmView_.Placed(cell,state,previous);
                audio_.BlockSound(state,GameAudio::BlockAction::Place,cell);
            };
            if(IsStair(item)){
                bool inverted=aim->adjacent.y<target.y||(aim->adjacent.y==target.y&&aim->hitY>.5f);
                item=w.JoinedStair(q,StairState(item,facing,inverted));
            }
            if(item==CactusArm){
                item=Block::Air;
                for(int direction=0;direction<4;++direction){
                    Block arm=Block(int(CactusArm)+direction);
                    if(CactusSupport(arm)==support){item=arm;break;}
                }
            }
            if(StationPart(item)){
                if((creative||stack.amount>0)&&w.PlaceBench(q,(facing+1)%4,item)){
                    placed(q,w.Get(q.x,q.y,q.z));
                    if(!creative&&!--stack.amount)stack={};
                }
            }else if(!placeFirst&&w.HarvestCactus(target)){gesture=BlockGesture::Place;}
            else if(IsSlab(item)){
                auto plan=w.PlanSlab(item,target,aim->adjacent,q,aim->hitX,aim->hitY,aim->hitZ);
                if(plan&&(creative||stack.amount>0)&&!PlayerMotion::Overlaps(p,plan->cell,plan->state)&&w.Set(plan->cell,plan->state)){
                    gesture=BlockGesture::Place;
                    placed(plan->cell,plan->state,plan->previous);
                    if(!creative&&!--stack.amount)stack={};
                }
            }
            else if(creative&&(item==Block::Water||item==TerrainLava)){
                if(IsTorch(w.Get(target.x,target.y,target.z)))q=target;
                if((item==TerrainLava?w.AddLava(q,Full):w.AddWater(q,Full))>0){gesture=BlockGesture::Place;placed(q,item);}
            }else if(AttachmentFor(item)&&(creative||stack.amount>0)&&q!=target&&
                     IsSolid(w.Get(target.x,target.y,target.z))&&!PlayerMotion::Overlaps(p,q)&&!IsSolid(w.Get(q.x,q.y,q.z))){
                Block oriented=MountItem(item,support);
                if(oriented!=Block::Air&&w.Set(q,oriented)){
                    gesture=BlockGesture::Place;
                    placed(q,oriented);
                    if(!creative&&--stack.amount==0)stack.type=Block::Air;
                }
            }else if(item!=Block::Air&&!AttachmentFor(item)&&(creative||stack.amount>0)&&(IsPlant(item)||!PlayerMotion::Overlaps(p,q,item,w.recipe.seed))&&!IsSolid(w.Get(q.x,q.y,q.z))&&
                     (TreePart(item)?w.PlaceTimber(q,target,item,facing):w.Set(q,item))){
                gesture=BlockGesture::Place;
                placed(q,w.Get(q.x,q.y,q.z));
                if(!creative&&--stack.amount==0)stack.type=Block::Air;
            }
        }
    }
    realmView_.MiningPose(w,miningTarget_,1.f-miningCooldown_/.42f);
    realmView_.StepTraveler(scene_,w,motion_,input,gesture,usedItem,dt,guard);
    realmView_.UpdateWeather(w,dt,rainFilmRadius(graphics_),graphics_.floatingMist&&graphics_.mistDensity>0);
    if(realmView_.Weather().thunder>0)audio_.Thunder(realmView_.Weather().thunder,realmView_.Weather().look.strike);
    for(auto surface:realmView_.Contacts())audio_.Footstep(surface,motion_.speed,{p.x,p.y+.14f,p.z});
    const bool wet=PlayerMotion::Underwater(w,p.x,p.y+.2f,p.z);
    if(wet&&!wetBefore_)audio_.Play(GameAudio::Splash);wetBefore_=wet;
    if(wet&&motion_.speed>.4f){strokeClock_-=dt;if(strokeClock_<=0){audio_.Play(GameAudio::Stroke,.73f);strokeClock_=motion_.Swimming()==WaterMotion::Fast?.43f:.78f;}}
    else strokeClock_=0;
    auto brush=w.Get(int(std::floor(p.x)),int(std::floor(p.y+.18f)),int(std::floor(p.z)));
    brushClock_-=dt;if(IsPlant(brush)&&motion_.speed>.55f&&brushClock_<=0){audio_.Play(brush==Block::Flower?GameAudio::Petals:GameAudio::Brush,.65f);brushClock_=.36f;}
    if(onFoot&&nearShrine && (key(Controls::Interact)||useShrine)){
        p.beacon=true;
        if(!creative&&!p.fieldPackAwarded){
            w.Drop({int(std::floor(p.x)),int(std::floor(p.y)),int(std::floor(p.z))},GearItem(Gear::FieldPack));
            p.fieldPackAwarded=true;
        }
    }
    for(const auto& cue:w.dragonSounds)audio_.DragonCue(cue);
    waterClock_+=dt;if(waterClock_>=.125f){waterClock_-=.125f;w.Flow();}
    realmView_.Build(w,2,true);saveClock_+=dt;if(saveClock_>=30&&!carried_.amount){saveClock_=0;if(!w.Save(realmFile_))worldError_="Could not save this world.";}
}
bool TitleScreen::BeginRealmFrame(float time){
    bool settings=page_==Page::Settings&&realm_;
    mapPrepareMs_=0;
    if(!OnRealmPage()&&!settings)return false;
    if(page_==Page::Load&&PrepareGallery(time))return true;
    auto prepareMap=[&](Rectangle bounds,Vector2 focus,float span){
        const double start=GetTime();
        realmView_.PrepareMap(*realm_,bounds,focus,span);
        mapPrepareMs_=(GetTime()-start)*1000;
    };
    if(realm_&&(page_==Page::Inventory||page_==Page::Playing))PrepareDragonCards(time);
    if(page_==Page::Map){
        if(InOrbitalChart()){BeginDrawing();ClearBackground({9,16,27,255});return true;}
        prepareMap(ChartBounds(),mapFocus_,realmView_.MapSpan(*realm_,mapZoom_));
        const auto view=graphics_.Viewport();
        realmView_.Landscape(scene_,*realm_,time,graphics_,false,{motion_.stride,motion_.speed,swingTime_,equipTime_});
        realmView_.CaptureMapBackdrop(view);
        return true;
    }
    if(page_==Page::Playing&&!InOrbitalChart()){float side=Height()*.195f;prepareMap({0,0,side,side},{realm_->player.x,realm_->player.z},80.f);}
    if(page_==Page::Arrival||page_==Page::Dying){
        bool dying=page_==Page::Dying;
        if(dying&&soulJourney_){
            realmView_.PrepareAfterlife(graphics_,passage_);
            BeginDrawing();ClearBackground(BLACK);
            realmView_.DrawAfterlife(graphics_.Viewport(),passage_);
        }else realmView_.Landscape(scene_,*realm_,time,graphics_,false,{},dying?-1:returningSoul_?2:1,passage_);
    }else if(page_==Page::Playing||page_==Page::Pause||page_==Page::Inventory||settings){
        int recipe=page_==Page::Inventory&&realm_->player.station?realm_->player.MatchingRecipe(recipePage_):-1;
        auto sceneSettings=graphics_;
        if(settings&&sliderGrab_>=0&&realmView_.ActiveViewDistance()>0)
            sceneSettings.viewDistance=realmView_.ActiveViewDistance();
        realmView_.Landscape(scene_,*realm_,time,sceneSettings,page_==Page::Playing,{motion_.stride,motion_.speed,swingTime_,equipTime_},0,0,!chatOpen_,
                             recipe>=0?CraftRecipes()[recipe].result:Block::Air,placementModifier(controls_));
    }else if(page_==Page::WorldLoading){
        BeginDrawing();ClearBackground(BLACK);
    }else{BeginDrawing();ClearBackground({14,22,26,255});}
    if(previewPending_&&(page_==Page::Playing||page_==Page::Pause||(page_==Page::Arrival&&passage_>1.58f))){
        SavePreview(realmFile_);previewPending_=false;
    }
    return true;
}
