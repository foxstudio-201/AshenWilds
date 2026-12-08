uniform int cloudMode;
uniform sampler3D cloudVolume;
uniform int cloudShadowQuality;

vec2 cloudEnvelope(float cover){
    float base=mix(154.,102.,cover);
    float thickness=mix(44.,84.,cover);
    float top=base+thickness*(1.+.68*smoothstep(.22,.75,cover))+66.;
    if(cloudMode==3)return vec2(base-32.,max(top,base+108.+7.*cover));
    return vec2(base,top);
}

float cirrusDensity(vec3 p,float topBand,float cover,float clock){
    float h=(p.y-topBand)/18.;
    if(h<=0.||h>=1.)return 0.;
    float envelope=sin(3.14159265*h);
    vec3 shear=vec3(p.x+h*26.,p.y,p.z-h*14.);
    vec3 uvA=shear*vec3(.00092,.015,.0034)+vec3(.00095,0.,.00034)*clock;
    vec3 uvB=shear*vec3(.0026,.024,.0013)+vec3(.0014,.02,.0005)*clock;
    float streak=textureLod(cloudVolume,uvA,0.).r;
    float wisp=textureLod(cloudVolume,uvB+vec3(streak*.22,0.,-streak*.18),0.).r;
    float amount=smoothstep(.04,.22,cover)*(1.-.55*smoothstep(.65,.95,cover));
    return envelope*amount*.42*smoothstep(.58,.84,streak*.68+wisp*.42);
}

float cloudDensity(vec3 p,float base,float thickness,float cover,float clock){
    if(cover<.035||p.y<=base||p.y>=base+1.68*thickness)return 0.;
    vec2 drift=vec2(.00065,.00028)*clock;
    float macro=textureLod(cloudVolume,vec3(p.x*.00042+drift.x*.14,.27,p.z*.00042+drift.y*.14),0.).r;
    float tower=smoothstep(.50,.84,macro)*smoothstep(.18,.78,cover);
    float localSpan=thickness*(1.+.68*tower);
    float h=(p.y-base)/localSpan;
    if(h<=0.||h>=1.)return 0.;
    float flatBase=smoothstep(0.,.09,h);
    float crown=1.-smoothstep(mix(.58,.86,tower),1.,h);
    float anvil=tower*smoothstep(.66,.86,h)*(1.-smoothstep(.90,1.,h))*.17;
    float profile=flatBase*crown;
    if(profile<=.001)return 0.;
    float localCover=clamp(cover*1.12+(macro-.46)*mix(.42,.24,cover)-.05,0.,1.);
    if(localCover<=.01)return 0.;
    float style=textureLod(cloudVolume,vec3(p.x*.00056-drift.x*.11,.71,p.z*.00056+drift.y*.17),0.).r;
    vec3 uv=p*vec3(.0025,.0052,.0025)+vec3(drift.x,0.,drift.y);
    float masses=textureLod(cloudVolume,uv,0.).r;
    float streets=smoothstep(.58,.88,style)*(1.-.6*tower);
    if(streets>.001){
        float wave=.5+.5*sin(dot(p.xz,vec2(.84,-.54))*.034+clock*.065+(masses-.5)*3.8);
        masses=mix(masses,masses*.68+wave*.38,streets*.75);
    }
    float gap=cloudMode==3?.12*(1.-localCover):0.;
    float lowEdge=.66-.44*localCover+gap-anvil;
    if(masses+.14<lowEdge)return 0.;
    float curls=textureLod(cloudVolume,uv*3.23+vec3(.43,.14,.36)+vec3(drift.x,0.,drift.y)*1.4,0.).r;
    float billow=mix(curls,1.-abs(2.*curls-1.),.45*tower+.25*h);
    float shaped=masses+(.16+.16*h)*(billow-.48)+anvil;
    return profile*smoothstep(lowEdge,lowEdge+mix(.26,.19,localCover),shaped);
}

float deckDensity(vec3 point,float base,float thickness,float cover,float clock){
    if(cover<.035)return 0.;
    float highBand=base+thickness*(1.+.68*smoothstep(.22,.75,cover))+48.;
    if(point.y>=highBand&&point.y<highBand+18.)
        return cirrusDensity(point,highBand,cover,clock);
    if(cloudMode==3){
        if(point.y<base){
            float lowBase=base-32.,lowDepth=17.+4.*cover;
            if(point.y<=lowBase||point.y>=lowBase+lowDepth)return 0.;
            point.xz+=vec2(317.,-143.);
            return cloudDensity(point,lowBase,lowDepth,cover,clock);
        }
    }
    float d=cloudDensity(point,base,thickness,cover,clock);
    if(cloudMode==3&&point.y>=base+80.){
        float upperBase=base+80.,upperDepth=21.+7.*cover;
        if(point.y<upperBase+upperDepth){
            vec3 shifted=point;
            shifted.xz+=vec2(-214.,591.);
            d=max(d,cloudDensity(shifted,upperBase,upperDepth,cover,clock));
        }
    }
    return d;
}

float cloudTransmission(vec3 point,vec3 light,float cover,float clock,int quality){
    if(cloudMode<2||light.y<=.015||cover<.04)return 1.;
    float base=mix(154.,102.,cover),thickness=mix(44.,84.,cover);
    vec2 drift=vec2(.00065,.00028)*clock;
    float extinction=cloudMode==3?mix(.018,.092,cover*cover):mix(.045,.094,cover);
    float midY=base+thickness*.36;
    float t=(midY-point.y)/light.y;
    if(t<=0.||t>=1350.)return 1.;
    vec3 hit=point+light*t;
    float macro=textureLod(cloudVolume,vec3(hit.x*.00042+drift.x*.14,.27,hit.z*.00042+drift.y*.14),0.).r;
    float localCover=clamp(cover*1.12+(macro-.46)*mix(.42,.24,cover)-.05,0.,1.);
    if(localCover<=.01)return 1.;
    vec3 uv=hit*vec3(.0025,.0052,.0025)+vec3(drift.x,0.,drift.y);
    float masses=textureLod(cloudVolume,uv,0.).r;
    if(quality>0){
        vec3 hitHi=point+light*((base+thickness*.68-point.y)/light.y);
        masses=.62*masses+.38*textureLod(cloudVolume,hitHi*vec3(.0025,.0052,.0025)+vec3(drift.x,0.,drift.y),0.).r;
    }
    float gap=cloudMode==3?.12*(1.-localCover):0.;
    float lowEdge=.64-.44*localCover+gap;
    float dens=smoothstep(lowEdge,lowEdge+mix(.26,.19,localCover),masses);
    float path=(thickness/max(.12,light.y))*dens*(1.-smoothstep(980.,1350.,t))*.62;
    return exp(-path*extinction);
}
