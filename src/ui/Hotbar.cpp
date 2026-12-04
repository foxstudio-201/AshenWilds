#include "ui/TitleScreen.h"
#include "world/Weather.h"
#include "world/Atmosphere.h"
#include "world/LunarOrbits.h"
#include <algorithm>
#include <cmath>

using namespace wilds;
void TitleScreen::DrawClimate(Rectangle area){
    const auto& world=*realm_;const auto& p=world.player;
    const int minutes=eaturm::localSolarMinutes({p.x,p.y,p.z},world.OrbitalDay());
    const char* labels[]={"","clear","","","Clear night","Cloudy","rain","Snowfall","thunder","tornado"};
    auto row=[&](int line,int first,const std::string& a,int second,const std::string& b){
        float icon=area.height*.37f,fs=icon*.94f,gap=icon*.24f,space=icon*.76f;
        float total=2*(icon+gap)+space+MeasureTextEx(nameFont_,a.c_str(),fs,.16f).x+MeasureTextEx(nameFont_,b.c_str(),fs,.16f).x;
        float fit=std::min(1.f,(area.width-4)/std::max(1.f,total));
        fs*=fit;icon*=fit;gap*=fit;space*=fit;
        float x=area.x+(area.width-total*fit)*.5f,y=area.y+area.height*(.25f+line*.5f);
        auto entry=[&](int id,const std::string& value,Color tint){
            DrawTexturePro(climateIcons_,{id*48.f,0,48,48},{x,y-icon*.5f,icon,icon},{},0,tint);
            x+=icon+gap;DrawTextEx(nameFont_,value.c_str(),{x,y-fs*.5f},fs,.16f,tint);
            x+=MeasureTextEx(nameFont_,value.c_str(),fs,.16f).x+space;
        };
        entry(first,a,{237,211,153,255});entry(second,b,{208,227,226,255});
    };
    const float space=atmosphere::spaceFraction(p.y);
    if(space>0){
        row(0,4,"Eaturm-12",11,TextFormat("%02d:%02d",minutes/60,minutes%60));
        const char* gravity=TextFormat("%.2f g",atmosphere::gravityFraction(p.y));
        float font=area.height*.35f;
        DrawTextEx(nameFont_,gravity,{area.x+(area.width-MeasureTextEx(nameFont_,gravity,font,.16f).x)*.5f,area.y+area.height*.56f},font,.16f,{208,227,226,255});
        return;
    }
    auto front=world.WeatherAt(p.x,p.z);
    auto local=ClimateAt(world,p.x,p.y,p.z,front);
    int weather=front.vortex>.28f?9:front.storm>.43f?8:front.precipitation>.19f?(local.snow>.5f?7:6):front.cloud>.32f?5:eaturm::solarDirection({p.x,p.y,p.z},world.OrbitalDay()).y<0?4:1;
    row(0,world.SeasonIndex(),Tr(SeasonNames[world.SeasonIndex()]),weather,Tr(labels[weather]));
    std::string temperature=std::to_string(int(std::round(local.celsius)))+" °C";
    if(page_==Page::Map){
        const char* band=local.celsius<=0?"Freezing":local.celsius<12?"Cold":local.celsius<25?"Mild":local.celsius<33?"Warm":"Hot";
        temperature+=" · ";temperature+=Tr(band);
    }
    row(1,11,TextFormat("%02d:%02d",minutes/60,minutes%60),10,temperature);
}
void TitleScreen::DrawHotbar(){
    const auto& p=realm_->player;
    float w=Width(),h=Height(),size=std::min(h*.075f,w*.089f),gap=size*.075f;
    float span=size*9+gap*8,x=(w-span)*.5f,y=h-size-h*.036f;
    constexpr Color gold{232,193,126,255},paper{246,239,219,255};
    auto text=[&](const char* s,Vector2 at,float px,Color color,bool center=false){
        if(center)at.x-=MeasureTextEx(nameFont_,s,px,.2f).x*.5f;
        DrawTextEx(nameFont_,s,{at.x+1,at.y+1},px,.2f,{12,16,19,220});DrawTextEx(nameFont_,s,at,px,.2f,color);
    };
    bool creative=realm_->recipe.mode==Mode::Creative;
    const int firstSlot=p.Offhand().amount>0?-1:0;
    for(int i=firstSlot;i<BeltSlots;++i){
        const bool offhand=i<0;
        float left=x+i*(size+gap)-(offhand?gap:0);Rectangle box{left,y,size,size};bool active=i==p.selected;
        DrawRectangleRec({left+2,y+3,size,size},Color{6,10,13,130});
        DrawRectangleRec(box,active?Color{52,48,40,233}:Color{17,26,31,213});
        DrawRectangleLinesEx(box,active?2.f:1.f,active?gold:Color{117,126,122,222});
        DrawRectangleLinesEx({left+3,y+3,size-6,size-6},1,active?Color{139,111,72,200}:Color{62,72,72,170});
        if(active)DrawRectangleRec({left+size*.28f,y-2,size*.44f,3},gold);
        const auto& stack=offhand?p.Offhand():p.belt[i];
        Block item=stack.type;
        if(item!=Block::Air)realmView_.DrawItem(item,{left+size*.20f,y+size*.14f,size*.64f,size*.68f});
        if(i>=0)text(TextFormat("%d",i+1),{left+size*.07f,y+size*.025f},size*.23f,active?gold:Color{169,177,171,255});
        if(!creative&&stack.amount>0){const char* n=TextFormat("%d",stack.amount);float fs=size*.27f;
            text(n,{left+size*.94f-MeasureTextEx(nameFont_,n,fs,.2f).x,y+size*.67f},fs,paper);}
    }
    float metersTop=y;
    if(!creative){
        float meterFont=std::max(10.f,size*.228f),row=meterFont+7.f;
        metersTop=y-2*row-5.f;
        auto meter=[&](int index,const char* caption,int value,int maximum,Color tint){
            float column=span/3, left=x+index%3*column, top=metersTop+(index/3)*row;
            Rectangle box{left,top,column-3,row-1};
            DrawRectangleRec(box,{13,21,25,210});
            text(Tr(caption),{left+4,top},meterFont,paper);
            const char* n=TextFormat("%d/%d",value,maximum);
            text(n,{left+box.width-4-MeasureTextEx(nameFont_,n,meterFont,.2f).x,top},meterFont,tint);
            Rectangle track{left+3,top+meterFont+1,box.width-6,3};
            DrawRectangleRec(track,{72,73,67,220});
            track.width*=std::clamp(float(value)/maximum,0.f,1.f);DrawRectangleRec(track,tint);
        };
        meter(0,"Health",p.health,100,{225,99,86,255});
        meter(1,"Mana",int(std::round(p.mana)),Traveler::MeterMax,{112,180,240,255});
        meter(2,"Stamina",int(std::round(p.stamina)),Traveler::MeterMax,{119,204,147,255});
        meter(3,"Hunger",int(std::round(p.hunger)),Traveler::MeterMax,{230,175,99,255});
        meter(4,"Armor",p.Armor(),Traveler::ArmorMax,{172,194,211,255});
        meter(5,TextFormat(Tr("XP · Lv %d"),p.Level()),p.experience%Traveler::XpPerLevel,Traveler::XpPerLevel,{198,162,233,255});
    }
    if(auto mount=realm_->Mount()){
        auto key=[&](Controls::Gameplay action){return controls_.Binding(action,false);};
        std::string hint=key(Controls::Interact)+" "+Tr("Dismount");
        if(DragonBreeds[mount->breed].flies){
            const bool canLift=mount->travel==DragonTravel::Cruising||mount->travel==DragonTravel::Approaching;
            hint+=canLift&&(mount->flare.angle>.25f||mount->liftingStroke)?
                "    "+key(Controls::Descend)+" "+Tr("Upward wingbeat")+"    "+key(Controls::Reverse)+" "+Tr("Spread wings / brake"):
                "    "+key(Controls::Jump)+" / "+key(Controls::Descend)+" "+Tr("Ascend / descend")+
                "    "+key(Controls::Reverse)+" "+Tr("Spread wings / brake");
        }
        hint+="    "+key(Controls::Sprint)+" "+Tr("Fast");
        text(hint.c_str(),{w*.5f,metersTop-size*.85f},size*.25f,paper,true);
    }
    if(!creative&&p.ThermalStress()>.02f){
        bool cold=p.bodyTemperature<36.f;
        text(TextFormat("%s  %.1f °C",Tr(cold?"Cold":"Hot"),p.bodyTemperature),
             {x,metersTop-size*.29f},size*.25f,cold?Color{155,211,255,255}:Color{255,156,98,255});
    }
    if(p.air<14.95f && !creative){
        for(int i=0;i<int(std::ceil(p.air/1.5f));++i){
            Vector2 bubble{x+span-i*size*.22f-size*.10f,metersTop-size*.20f};DrawCircleV(bubble,size*.077f,{74,145,174,230});DrawCircleLinesV(bubble,size*.079f,{186,230,235,255});
        }
    }
    for(const auto& hit:realm_->damageNumbers){
        auto anchor=realmView_.DamageLabel(*realm_,hit,int(w),int(h));
        if(!anchor)continue;
        float life=hit.age/DamageNumberLifetime;
        Color color=hit.critical?Color{255,207,65,255}:hit.amount>=9?Color{255,104,84,255}:
                    hit.amount>=6?Color{255,163,98,255}:Color{247,238,211,255};
        float opacity=std::clamp((1-life)*3.f,0.f,1.f);
        float font=h*(hit.critical?.043f:.034f)*(1.f+.17f*std::max(0.f,1.f-life*5));
        const char* label=TextFormat(hit.critical?"%d!":"%d",hit.amount);
        float x=anchor->x-.5f*MeasureTextEx(nameFont_,label,font,.2f).x;
        DrawTextEx(nameFont_,label,{x+1,anchor->y+2},font,.2f,Fade(BLACK,opacity));
        DrawTextEx(nameFont_,label,{x,anchor->y},font,.2f,Fade(color,opacity));
    }
    auto drops=realmView_.InspectDrops(*realm_,int(w),int(h));
    for(const auto& stack:drops.stacks){
        const char* count=TextFormat("×%d",stack.amount);
        float font=h*.021f,halfWidth=MeasureTextEx(nameFont_,count,font,.2f).x*.5f+5.f;
        Vector2 top{stack.anchor.x,stack.anchor.y-font-4.f};
        DrawRectangleRec({top.x-halfWidth,top.y-2.f,halfWidth*2.f,font+4.f},{15,23,25,210});
        text(count,top,font,paper,true);
    }
    auto placeCard=[&](Vector2 anchor,float width,float height){
        float left=anchor.x+32.f;
        if(left+width>w-8)left=anchor.x-32.f-width;
        return Rectangle{std::clamp(left,8.f,w-width-8),std::clamp(anchor.y-height-10.f,h*.092f,h-height-8),width,height};
    };
    auto leader=[&](Vector2 anchor,Rectangle card){
        float edge=anchor.x<card.x?card.x:card.x+card.width;
        DrawLineEx(anchor,{edge,card.y+card.height*.73f},1.4f,gold);DrawCircleV(anchor,2,gold);
    };
    auto mob=realmView_.AimedCreature(*realm_,10.f);
    if(mob&&(!drops.aimed||mob->distance<drops.aimed->distance)){
        auto anchor=realmView_.CreatureLabel(mob->label,int(w),int(h));
        anchor.x=std::clamp(anchor.x,8.f,w-8);anchor.y=std::clamp(anchor.y,8.f,h-8);
        float width=std::min(w*.40f,h*.46f),row=width*.065f;
        auto card=placeCard(anchor,width,row*(mob->tamed?12.f:mob->dragon?11.1f:6.2f));
        leader(anchor,card);PanelSurface(card);
        float pad=row*.55f,left=card.x+pad,top=card.y+pad,right=card.x+width-pad;
        auto line=[&](const char* s,float x,float y,float font,Color tint){
            float span=MeasureTextEx(nameFont_,s,font,.2f).x;
            text(s,{x,y},font*std::min(1.f,(right-x)/std::max(span,1.f)),tint);
        };
        Rectangle icon{left,top,2.12f*row,2.12f*row};
        DrawRectangleRec(icon,{23,35,36,242});DrawRectangleLinesEx(icon,1,{162,135,92,240});
        realmView_.DrawItem(mob->icon,icon);
        float titleX=left+icon.width+pad;
        line(Tr(mob->name),titleX,top,row,paper);
        line(TextFormat("%s  %d / %d",Tr("Health"),mob->health,mob->maximum),titleX,top+1.03f*row,row*.71f,paper);
        Rectangle hp{titleX,top+1.94f*row,right-titleX,row*.21f};
        DrawRectangleRec(hp,{77,42,40,255});hp.width*=float(mob->health)/mob->maximum;DrawRectangleRec(hp,{206,85,67,255});
        top+=2.64f*row;DrawLineEx({left,top},{right,top},1,{116,99,73,215});top+=.36f*row;
        if(mob->dragon){
            auto field=[&](int idx,const char* label,float column=0){
                float start=left+column*(right-left);
                auto image=dragonStatIcons_[idx];
                if(image.id)DrawTexturePro(image,{0,0,float(image.width),float(image.height)},{start,top,.91f*row,.91f*row},{},0,WHITE);
                line(label,start+1.16f*row,top,row*.78f,paper);
            };
            field(0,Tr(mob->female?"Female dragon":"Male dragon"));field(2,Tr(mob->stage),.50f);top+=1.12f*row;
            auto minutes=static_cast<long long>(mob->age*1440./DaySeconds);
            field(1,TextFormat(Tr("Age  %lld d  %02d h %02d m"),minutes/1440,int(minutes/60%24),int(minutes%60)));top+=1.12f*row;
            field(4,TextFormat("%s %.2f m/s",Tr("Walk"),mob->speeds.walk));field(5,TextFormat("%s %.2f m/s",Tr("Run"),mob->speeds.run),.50f);top+=1.12f*row;
            field(6,FlightSpeedText(mob->speeds));top+=1.12f*row;
            field(3,mob->tamed?Tr(mob->rideable?"Tamed - mount available":"Tamed"):TextFormat(Tr("Wild - trust %u/%u"),mob->trust,mob->meals));top+=1.12f*row;
            field(7,Tr(mob->disposition));field(8,Tr(mob->activity),.50f);
            if(mob->tamed)line(Tr("Shift + right click: commands"),left,top+1.16f*row,row*.72f,gold);
        }else{
            line(TextFormat("%s  ·  %s",Tr("Equipment"),Tr(mob->weapon==Block::Air?"Unarmed":BlockName(mob->weapon))),left,top,row*.8f,paper);
            top+=1.15f*row;
            line(TextFormat("%s  ·  %s",Tr(mob->disposition),Tr(mob->activity)),left,top,row*.80f,gold);
        }
    }else if(const auto& hit=drops.aimed){
        float width=std::min(.31f*w,320.f),height=h*.146f;
        Vector2 anchor=hit->anchor;
        auto card=placeCard(anchor,width,height);
        auto b=hit->kind;
        if(hit->amount>1){
            float halfWidth=MeasureTextEx(nameFont_,TextFormat("×%d",hit->amount),h*.021f,.2f).x*.5f+6.f;
            anchor.x+=anchor.x<card.x?halfWidth:-halfWidth;
            anchor.y-=h*.0105f+4.f;
        }
        leader(anchor,card);
        DrawItemCard(card,{b,hit->amount,hit->wear});
    }
    if(miningTarget_){float length=h*.082f;Rectangle bar{(w-length)*.5f,h*.53f,length,3};DrawRectangleRec(bar,{28,25,22,205});bar.width*=std::clamp(miningProgress_,0.f,1.f);DrawRectangleRec(bar,gold);}
    const Block selected=p.belt[p.selected].type;
    if(itemLabelTime_>0 && selected!=Block::Air)text(Tr(BlockName(selected)),{w*.5f,metersTop-size*.44f},size*.34f,Fade(paper,std::min(itemLabelTime_*2,1.f)),true);
    DrawCircleV({w*.5f,h*.5f},2.5f,{19,24,26,175});DrawCircleV({w*.5f,h*.5f},1.3f,paper);
    float mid=w*.5f,cy=h*.053f,half=std::min(w*.235f,h*.46f),height=h*.052f;
    int left=int(mid-half),top=int(cy-height*.77f);
    Color ribbon{12,21,31,210};
    DrawRectangleGradientH(left,top,int(half)+1,int(height),BLANK,ribbon);
    DrawRectangleGradientH(int(mid),top,int(half),int(height),ribbon,BLANK);
    constexpr const char* directions[]={"N","NE","E","SE","S","SW","W","NW"};
    constexpr float limit=65.f*DEG2RAD;
    for(int i=0;i<72;++i){
        float angle=std::remainder(i*5*DEG2RAD-p.yaw,2*PI);
        if(std::abs(angle)>=limit)continue;
        float tickX=mid+angle/limit*half;
        float fade=std::min(1.f,(limit-std::abs(angle))/.22f);
        DrawLineEx({tickX,cy},{tickX,cy+h*(i%3?.005f:.010f)},1.3f,Fade(paper,fade*.72f));
        if(i%9==0)text(directions[i/9],{tickX,cy-h*.027f},h*(i%18?.019f:.025f),Fade(paper,fade),true);
    }
    float bearing=std::remainder(std::atan2(realm_->beacon.x+.5f-p.x,p.z-realm_->beacon.z-.5f)-p.yaw,2*PI);
    const bool orbital=InOrbitalChart();
    if(!orbital&&std::abs(bearing)<limit){
        Vector2 mark{mid+bearing/limit*half,cy+h*.009f};
        DrawPoly(mark,4,h*.008f,0,p.beacon?Color{150,203,182,255}:gold);DrawPoly(mark,4,h*.003f,0,ribbon);
    }
    DrawTriangle({mid,cy-h*.031f},{mid+h*.007f,cy-h*.041f},{mid-h*.007f,cy-h*.041f},gold);
    DrawLineEx({mid,cy+.5f},{mid,cy+h*.014f},1.7f,gold);
    const float mapSide=std::min(h*.224f,w*.23f),padding=std::max(3.f,mapSide*.026f);
    const float label=std::max(10.f,mapSide*.078f),footer=label*5.1f;
    Rectangle frame{w-mapSide-2*padding-h*.023f,h*.030f,mapSide+2*padding,mapSide+2*padding+footer};
    Rectangle map{frame.x+padding,frame.y+padding,mapSide,mapSide};
    DrawRectangleRec({frame.x+2,frame.y+3,frame.width,frame.height},{8,13,16,128});
    DrawRectangleRec(frame,{18,29,32,231});
    DrawRectangleLinesEx(frame,1,{132,114,82,242});
    if(orbital)DrawOrbitalMap(map,{},2.25f*eaturm::planets.back().radius*eaturm::orbitUnit,true);
    else realmView_.DrawMap(*realm_,map,{p.x,p.z},80.f);
    for(int i=0;i<4;++i){
        float dx=(i&1)?-1.f:1.f,dy=(i&2)?-1.f:1.f;
        Vector2 corner{frame.x+((i&1)?frame.width-2:2),frame.y+((i&2)?frame.height-2:2)};
        DrawLineEx(corner,{corner.x+dx*mapSide*.075f,corner.y},2,gold);
        DrawLineEx(corner,{corner.x,corner.y+dy*mapSide*.075f},2,gold);
    }
    float center=map.x+mapSide*.5f;
    if(!orbital){
        DrawRectangleRec({center-label*.72f,map.y,label*1.44f,label*1.35f},{23,34,36,218});
        text("N",{center,map.y},label,paper,true);
    }
    const Cell location{int(std::floor(p.x)),int(std::floor(p.y)),int(std::floor(p.z))};
    const char* biome=Tr(p.y>=atmosphere::vacuum?"Outer space":p.y>=atmosphere::upper?"Upper atmosphere":
        p.y>=atmosphere::lower?"Lower atmosphere":realm_->BiomeNameAt(location));
    float font=label*1.15f,available=mapSide-padding*2;
    font*=std::min(1.f,available/std::max(1.f,MeasureTextEx(nameFont_,biome,font,.2f).x));
    float baseline=map.y+map.height+padding*.55f;
    text(biome,{center,baseline},font,gold,true);
    const char* coordinates=TextFormat("X %d   Y %d   Z %d",location.x,location.y,location.z);
    float coordFont=label*std::min(1.f,available/std::max(1.f,MeasureTextEx(nameFont_,coordinates,label,.2f).x));
    text(coordinates,{center,baseline+label*1.33f},coordFont,paper,true);
    DrawClimate({frame.x+padding,baseline+label*2.48f,mapSide,label*2.48f});
    const char* msg=p.beacon?Tr("Shrine rekindled"):TextFormat("%d m",int(std::hypot(p.x-realm_->beacon.x,p.z-realm_->beacon.z)));
    if(!orbital)text(msg,{mid,cy+h*.014f},h*.021f,paper,true);
}

void TitleScreen::DrawItemCard(Rectangle r,Stack stack){
    const Block b=stack.type;
    const float u=r.height;
    constexpr Color paper{246,239,219,255},gold{226,192,135,255};
    PanelSurface(r);
    Rectangle icon{r.x+u*.10f,r.y+u*.09f,u*.49f,u*.49f};
    DrawRectangleRec(icon,{23,35,36,242});DrawRectangleLinesEx(icon,1,{162,135,92,240});
    realmView_.DrawPreview(b,icon,float(GetTime())*1.4f);
    auto line=[&](const char* value,float x,float y,float maxWidth,float font,Color color){
        float width=MeasureTextEx(nameFont_,value,font,.2f).x;
        font*=std::min(1.f,maxWidth/std::max(1.f,width));
        DrawTextEx(nameFont_,value,{x,y},font,.2f,color);
    };
    float left=icon.x+icon.width+u*.10f,right=r.x+r.width-u*.09f;
    line(Tr(BlockName(b)),left,r.y+.12f*u,right-left,u*.205f,paper);
    const bool material=b==StickItem,food=b==CactusFruit;
    const char* info=food?Tr("Restores 24 hunger"):material?Tr("Collected from tumbleweeds"):IsGear(b)?Tr("Equipment"):TextFormat(Tr("Mining  %.2f s"),MiningSeconds(b));
    if(IsWoodBucket(b))info=TextFormat(Tr("Water  %d / %d"),int(b)-int(WoodBucket),Full);
    else if(ToolFor(b))info=TextFormat(Tr("Damage %d   ·   Crit %d (%u%%)"),MeleeDamage(b),MeleeDamage(b,true),CriticalChance);
    else if(EggFor(b)||IsDragonEgg(b))info=Tr("Creature egg");
    else if((RawIndex(b)>=0||ChipIndex(b)>=0))info=Tr("Crafting ingredient");
    line(info,left,r.y+.39f*u,right-left,u*.148f,gold);
    const char* detail=food?"Food":material?"Crafting ingredient":IsGear(b)?"Wearable item":b==TorchItem?"Light source":IsStair(b)?"Building stairs":b==WoodPlanks?"Building material":(IsPlant(b)||IsCactus(b))?"Plantable vegetation":TreePart(b)||IsTrunk(b)?"Timber from a tree":
        b==Block::Sand||b==Block::Gravel||b==Block::Mud||b==Block::Soil?"Loose terrain material":IsCanopy(b)?"Tree canopy":b==Block::Ore?"Mineral deposit":"Terrain block";
    if(EggFor(b)||DragonSpawnIndex(b)>=0)detail="Use on open ground";
    if(DragonHatchIndex(b)>=0)detail="Place on open ground to incubate";
    else if(MineralIndex(b)>=0)detail="Mineral deposit";
    else if(b==DragonStaff)detail="Use while riding to command an attack";
    else if(b==DragonTreat)detail="Use on a wild dragon to tame it";
    else if(IsWoodBucket(b))detail="Use to scoop or pour";
    else if(auto tool=ToolFor(b))detail=tool->kind==ToolKind::Pickaxe?"Breaks rock and ore faster":
        tool->kind==ToolKind::Axe?"Cuts timber faster":tool->kind==ToolKind::Club?"Melee weapon":"Digs loose ground faster";
    else if((RawIndex(b)>=0||ChipIndex(b)>=0))detail=ChipIndex(b)>=0?"Mineral-bearing stone":"Raw mineral";
    const int limit=MaxStackFor(b);
    const int life=Durability(b);
    const char* quantity=life?TextFormat(Tr("Durability %d/%d"),life-stack.wear,life):TextFormat("×%d / %d",stack.amount,limit);
    float numberWidth=MeasureTextEx(nameFont_,quantity,u*.15f,.2f).x;
    DrawLineEx({icon.x,r.y+u*.65f},{right,r.y+u*.65f},1,{115,103,79,190});
    line(Tr(detail),icon.x,r.y+.73f*u,right-icon.x-numberWidth-8,u*.15f,gold);
    line(quantity,right-numberWidth,r.y+.73f*u,numberWidth,u*.15f,paper);
}
void TitleScreen::DrawItemTooltip(Stack stack,Vector2 cursor){
    if(stack.type==Block::Air||stack.amount<=0)return;
    float w=Width(),h=Height(),width=std::min(w*.38f,std::clamp(h*.43f,224.f,372.f)),height=width*.34f;
    float gap=std::max(12.f,h*.018f),x=cursor.x+gap;
    if(x+width>w-5)x=cursor.x-gap-width;
    DrawItemCard({std::clamp(x,5.f,w-width-5),std::clamp(cursor.y+gap,5.f,h-height-5),width,height},stack);
}
