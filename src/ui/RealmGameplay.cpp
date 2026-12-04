#include "ui/TitleScreen.h"
#include "render/Genesis.h"
#include "world/Ecology.h"
#include <algorithm>
#include <cmath>

using namespace wilds;
void TitleScreen::EnterRealm(){
    scene_.SetAppearance(WornLook());
    dragonWheel_=dragonTargeting_=0;dragonRoster_=false;rideSlide_=0;ridePortrait_.reset();dragonPictures_={};
    chatOpen_=false;chatVisible_=0;chatInput_.clear();
    itemLabelTime_=1.8f;
    realmView_.EnterView(realm_->player.yaw);
    realmView_.UpdateWeather(*realm_,0);
    scene_.ResetTravelerPose();
    miningTarget_.reset();miningProgress_=0;
    miningCooldown_=brushClock_=strokeClock_=0;wetBefore_=false;motion_={};waterClock_=saveClock_=swingTime_=equipTime_=damage_=heartbeat_=0;
    if(realm_->player.health==0){motion_.Respawn(*realm_);BeginArrival();}
    else if(loadingSaved_)ReturnToGame();else BeginArrival();
    TraceLog(LOG_INFO,"REALM: playable seed %lld, mode %d",static_cast<long long>(realm_->recipe.seed),int(realm_->recipe.mode));
}
void TitleScreen::BeginArrival(){
    passage_=0;damage_=0;scene_.ResetTravelerPose();Enter(Page::Arrival);
    DisableCursor();TraceLog(LOG_INFO,"PASSAGE: arrival, controls locked");
}
void TitleScreen::BeginDeath(){
    chatOpen_=false;DisableCursor();
    realm_->mountedDragon=0;realm_->riderInput={};
    passage_=0;Enter(Page::Dying);realmView_.BeginDeath(scene_,*realm_);
    TraceLog(LOG_INFO,"PASSAGE: death, ragdoll active");
}
void TitleScreen::WalkRealm(float delta){
    auto& w=*realm_;auto& p=w.player;
    p.craftRemaining=std::max(0.f,p.craftRemaining-std::clamp(delta,0.f,.15f));
    w.StreamAround(p.x,p.z,1);float dt=std::clamp(delta,0.f,.09f);
    bool creative=w.recipe.mode==Mode::Creative,adventure=w.recipe.mode==Mode::Adventure;
    const bool inputEnabled=page_==Page::Playing&&!chatOpen_&&!dragonWheel_;
    int pad=-1;for(int i=0;i<4;++i)if(IsGamepadAvailable(i)){pad=i;break;}
    auto axis=[&](int n){float a=!inputEnabled||pad<0?0:GetGamepadAxisMovement(pad,n);return std::abs(a)>controls_.deadzone*.01f?a:0.f;};
    auto key=[&](Controls::Gameplay action,bool hold=false){
        if((action==Controls::Break&&guiHeldAction_[0])||(action==Controls::Place&&guiHeldAction_[1]))return false;
        return inputEnabled&&controls_.GameInput(action,hold);
    };
    auto mouse=captureLook_||!inputEnabled?Vector2{}:GetMouseDelta();captureLook_=false;
    realmView_.Look(p,{mouse.x*.0023f+axis(GAMEPAD_AXIS_RIGHT_X)*2.9f*dt,-mouse.y*.0023f-axis(GAMEPAD_AXIS_RIGHT_Y)*2.4f*dt},key(Controls::Perspective),key(Controls::Orbit,true),dt);
    float f=float(key(Controls::Forward,true))-float(key(Controls::Reverse,true))-axis(GAMEPAD_AXIS_LEFT_Y);
    float s=float(key(Controls::StrafeRight,true))-float(key(Controls::StrafeLeft,true))+axis(GAMEPAD_AXIS_LEFT_X);
    const MoveInput input{f,s,key(Controls::Jump,true),key(Controls::Descend,true),key(Controls::Sprint,true),key(Controls::Jump),key(Controls::Forward)};
    auto clicked=[&](int button){return inputEnabled&&!guiHeldMouse_[button]&&IsMouseButtonPressed(button);};
    auto held=[&](int button){return inputEnabled&&!guiHeldMouse_[button]&&IsMouseButtonDown(button);};
    const int health=p.health;
    const bool wasGrounded=motion_.Grounded();
    w.StepWeather(dt);
    bool leftMount=w.mountedDragon&&key(Controls::Interact)&&w.DismountDragon();
    if(w.mountedDragon){
        w.riderInput={std::clamp(f,-1.f,1.f),std::clamp(s,-1.f,1.f),input.jump,input.sneak,input.sprint,input.jumpPressed,
                      key(Controls::Reverse,true)||axis(GAMEPAD_AXIS_LEFT_Y)>.18f,
                      held(MOUSE_BUTTON_LEFT)||held(MOUSE_BUTTON_RIGHT)||key(Controls::Break,true)||key(Controls::Place,true),!inputEnabled};
        w.StepTemperature(dt);
    }else{
        if(leftMount)motion_={};
        motion_.Update(w,input,delta);
    }
    w.StepFallingTrees(dt);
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
    if(w.StepDrops(dt))itemLabelTime_=1.5f;
    w.StepDesert(dt);
    auto aim=inputEnabled?realmView_.Target(w):std::nullopt;
    int previous=p.selected;
    for(int i=0;i<int(p.belt.size());++i)if(inputEnabled&&IsKeyPressed(KEY_ONE+i))p.selected=i;
    float wheel=!inputEnabled?0:GetMouseWheelMove();
    int step=wheel>0?-1:wheel<0||key(Controls::Material)?1:0;
    p.selected=(p.selected+step+9)%9;
    if(key(Controls::DropItem)&&w.TossSlot(p.selected,1))equipTime_=.18f;
    if(previous!=p.selected){itemLabelTime_=2;equipTime_=.24f;}
    itemLabelTime_=std::max(0.f,itemLabelTime_-dt);
    const bool nearShrine=std::hypot(p.x-w.beacon.x-.5f,p.z-w.beacon.z-.5f)<4 && std::abs(p.y-w.beacon.y)<5;
    const bool useShrine=nearShrine && aim && aim->tumbleweed<0 && w.Get(aim->solid.x,aim->solid.y,aim->solid.z)==Block::Shrine && clicked(MOUSE_BUTTON_RIGHT);
    BlockGesture gesture=BlockGesture::None;
    const Block usedItem=p.belt[p.selected].type;
    miningCooldown_=std::max(0.f,miningCooldown_-dt);
    const bool rightUse=clicked(MOUSE_BUTTON_RIGHT)||key(Controls::Place);
    bool dragonUse=leftMount;
    if(inputEnabled&&dragonTargeting_&&clicked(MOUSE_BUTTON_LEFT)){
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
       (clicked(MOUSE_BUTTON_LEFT)||rightUse||key(Controls::Break)))w.CommandDragon(true);
    bool onFoot=!w.mountedDragon&&!dragonUse;
    if(!onFoot)aim.reset();
    const bool striking=onFoot&&(clicked(MOUSE_BUTTON_LEFT)||key(Controls::Break)||
        (!miningCooldown_&&(held(MOUSE_BUTTON_LEFT)||key(Controls::Break,true))));
    if(striking)miningCooldown_=.42f;
    const bool building=onFoot&&rightUse;
    if(striking||building){gesture=striking?BlockGesture::Break:BlockGesture::Place;swingTime_=.3f;}
    const bool ate=building&&!creative&&!useShrine&&p.EatSelected();
    if(building&&!useShrine&&aim&&aim->tumbleweed<0&&(EggFor(usedItem)||IsDragonEgg(usedItem))&&w.UseSpawnEgg(usedItem,aim->adjacent)){
        equipTime_=.2f;itemLabelTime_=1.5f;
    }
    if(building&&!adventure&&!useShrine&&IsWoodBucket(usedItem)){
        auto liquidAim=realmView_.Target(w,true);
        if(liquidAim&&liquidAim->tumbleweed<0&&w.UseWoodBucket(liquidAim->solid,liquidAim->adjacent)){
            itemLabelTime_=1.5f;equipTime_=.15f;
        }
    }
    const bool digging=held(MOUSE_BUTTON_LEFT)||key(Controls::Break,true)||striking;
    if(onFoot&&digging)if(const auto mob=realmView_.AimedCreature(w,4)){
        if(striking&&(mob->dragon?w.StrikeDragon(mob->id,usedItem):w.StrikeGoblin(mob->id,usedItem))&&!creative&&ToolFor(usedItem))p.belt[p.selected].Wear();
        aim.reset();
    }
    bool broken=creative&&striking;
    if(!creative&&!adventure&&!building&&aim&&aim->tumbleweed<0&&digging){
        auto c=aim->solid;Block b=w.Get(c.x,c.y,c.z);
        if(miningTarget_!=c){miningTarget_=c;miningProgress_=0;miningCooldown_=.42f;}
        float duration=MiningSeconds(b,usedItem,w.At(c.x,c.z).height-c.y);
        if(b!=Block::Shrine&&BuildingMaterial(b)!=Block::Bedrock){miningProgress_+=dt/duration;broken=miningProgress_>=1;}
        else miningTarget_.reset();
    }else{miningTarget_.reset();miningProgress_=0;}
    if(!adventure&&aim&&aim->tumbleweed>=0&&striking){
        if(w.BreakTumbleweed(aim->tumbleweed)){gesture=BlockGesture::Break;realmView_.BreakParticles(aim->solid,StickItem);}
    }
    if(!adventure && aim&&aim->tumbleweed<0){
        Cell target=aim->solid;
        if(clicked(MOUSE_BUTTON_LEFT)||clicked(MOUSE_BUTTON_RIGHT)||key(Controls::Break)||key(Controls::Place))swingTime_=.30f;
        if(broken){
            Block item=w.Get(target.x,target.y,target.z);
            bool felled=w.FellTree(target,std::sin(p.yaw),-std::cos(p.yaw));
            if(felled||w.Set(target,Block::Air)){
                int mineral=MineralIndex(item);
                if(!creative){p.GainExperience(mineral>=0?int(Minerals[mineral].hardness*2):1);if(ToolFor(usedItem))p.belt[p.selected].Wear();}
                gesture=BlockGesture::Break;
                realmView_.BreakParticles(target,item);
                if(felled||!creative||IsCactus(item))w.DropMined(target,item,usedItem);
                miningTarget_.reset();miningProgress_=0;
            }
        }
        if(!ate&&!useShrine&&!IsWoodBucket(usedItem)&&KnownBlock(int(usedItem)) && building){
            auto& stack=p.belt[p.selected];Block item=stack.type;
            Cell q=IsPlant(w.Get(target.x,target.y,target.z))?target:aim->adjacent;
            const int facing=FacingDirection(p.yaw);
            if(IsStair(item)){
                bool inverted=aim->adjacent.y<target.y||(aim->adjacent.y==target.y&&aim->hitY>.5f);
                item=w.JoinedStair(q,StairState(item,facing,inverted));
            }
            if(item==CactusArm){
                item=Block::Air;
                for(int direction=0;direction<4;++direction){
                    Block arm=Block(int(CactusArm)+direction);
                    if(CactusSupport(arm)==Cell{target.x-q.x,target.y-q.y,target.z-q.z}){item=arm;break;}
                }
            }
            if(w.HarvestCactus(target)){gesture=BlockGesture::Place;}
            else if(creative&&(item==Block::Water||item==TerrainLava)){
                if(IsTorch(w.Get(target.x,target.y,target.z)))q=target;
                if((item==TerrainLava?w.AddLava(q,Full):w.AddWater(q,Full))>0){gesture=BlockGesture::Place;}
            }else if(AttachmentFor(item)&&(creative||stack.amount>0)&&q==aim->adjacent&&
                     IsSolid(w.Get(target.x,target.y,target.z))&&!PlayerMotion::Overlaps(p,q)&&!IsSolid(w.Get(q.x,q.y,q.z))){
                Block oriented=MountItem(item,{target.x-q.x,target.y-q.y,target.z-q.z});
                if(oriented!=Block::Air&&w.Set(q,oriented)){
                    gesture=BlockGesture::Place;
                    if(!creative&&--stack.amount==0)stack.type=Block::Air;
                }
            }else if(item!=Block::Air&&!AttachmentFor(item)&&(creative||stack.amount>0)&&(IsPlant(item)||!PlayerMotion::Overlaps(p,q,item))&&!IsSolid(w.Get(q.x,q.y,q.z))&&
                     (TreePart(item)?w.PlaceTimber(q,target,item,facing):w.Set(q,item))){
                gesture=BlockGesture::Place;
                if(!creative&&--stack.amount==0)stack.type=Block::Air;
            }
        }
    }
    realmView_.MiningPose(w,miningTarget_,1.f-miningCooldown_/.42f);
    realmView_.StepTraveler(scene_,w,motion_,input,gesture,usedItem,dt);
    realmView_.UpdateWeather(w,dt);
    if(realmView_.Weather().thunder>0)audio_.Thunder(realmView_.Weather().thunder);
    for(auto surface:realmView_.Contacts())audio_.Footstep(surface,motion_.speed);
    const bool wet=PlayerMotion::Underwater(w,p.x,p.y+.2f,p.z);
    if(wet&&!wetBefore_)audio_.Play(GameAudio::Splash);wetBefore_=wet;
    if(wet&&motion_.speed>.4f){strokeClock_-=dt;if(strokeClock_<=0){audio_.Play(GameAudio::Stroke,.73f);strokeClock_=motion_.Swimming()==WaterMotion::Fast?.43f:.78f;}}
    else strokeClock_=0;
    auto brush=w.Get(int(std::floor(p.x)),int(std::floor(p.y+.18f)),int(std::floor(p.z)));
    brushClock_-=dt;if(IsPlant(brush)&&motion_.speed>.55f&&brushClock_<=0){audio_.Play(brush==Block::Flower?GameAudio::Petals:GameAudio::Brush,.65f);brushClock_=.36f;}
    if(gesture!=BlockGesture::None)audio_.Play(GameAudio::Strike,.65f);
    if(onFoot&&nearShrine && (key(Controls::Interact)||useShrine)){
        p.beacon=true;
        if(!creative&&!p.fieldPackAwarded){
            w.Drop({int(std::floor(p.x)),int(std::floor(p.y)),int(std::floor(p.z))},GearItem(Gear::FieldPack));
            p.fieldPackAwarded=true;
        }
    }
    for(const auto& cue:w.dragonSounds)audio_.DragonCue(cue,p);
    waterClock_+=dt;if(waterClock_>=.125f){waterClock_-=.125f;w.Flow();}
    realmView_.Build(w,2);saveClock_+=dt;if(saveClock_>=30&&!carried_.amount){saveClock_=0;if(!w.Save(realmFile_))worldError_="Could not save this world.";}
}
bool TitleScreen::BeginRealmFrame(float time){
    bool settings=page_==Page::Settings&&realm_;
    mapPrepareMs_=0;
    if(page_!=Page::Map)nextMapBackdrop_=0;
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
        if(time>=nextMapBackdrop_||view.width!=mapBackdropSize_.x||view.height!=mapBackdropSize_.y){
            realmView_.Landscape(scene_,*realm_,time,graphics_,false,{});
            realmView_.CaptureMapBackdrop(view);
            nextMapBackdrop_=time+.125f;mapBackdropSize_={view.width,view.height};
        }else{BeginDrawing();ClearBackground(BLACK);}
        return true;
    }
    if(page_==Page::Playing&&!InOrbitalChart()){float side=Height()*.195f;prepareMap({0,0,side,side},{realm_->player.x,realm_->player.z},80.f);}
    if(page_==Page::Arrival||page_==Page::Dying){
        bool dying=page_==Page::Dying;
        if(dying && passage_>genesis::DeathSky-.85f)realmView_.PrepareAfterlife(graphics_,passage_);
        realmView_.Landscape(scene_,*realm_,time,graphics_,false,{},dying?-1:1,passage_);
        if(dying)realmView_.DrawAfterlife(graphics_.Viewport(),passage_);
    }else if(page_==Page::Playing||page_==Page::Pause||page_==Page::Inventory||settings)
        realmView_.Landscape(scene_,*realm_,time,graphics_,page_==Page::Playing,{motion_.stride,motion_.speed,swingTime_,equipTime_},0,0,!chatOpen_);
    else if(page_==Page::WorldLoading){
        if(recipe_.mode==Mode::Creative||(!loadingSaved_&&!realm_)){
            BeginDrawing();ClearBackground(BLACK);
        }else if(realmRead_.valid()){
            BeginDrawing();ClearBackground({10,17,27,255});
            DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{11,21,35,255},{24,33,42,255});
            return true;
        }else{
            auto view=graphics_.Viewport();realmView_.BeginFrame(view,graphics_);
            realmView_.Cosmos(orbit_,uint32_t(recipe_.seed),loadingSaved_);
            realmView_.Present(view);
        }
    }else{BeginDrawing();ClearBackground({14,22,26,255});}
    if(previewPending_&&(page_==Page::Playing||page_==Page::Pause||(page_==Page::Arrival&&passage_>1.58f))){
        SavePreview(realmFile_);previewPending_=false;
    }
    return true;
}
