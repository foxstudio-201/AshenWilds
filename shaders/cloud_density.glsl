uniform int cloudMode;
uniform sampler3D cloudVolume;
uniform int cloudShadowQuality;

float cloudDensity(vec3 p,float base,float thickness,float cover,float clock){
    float h=(p.y-base)/thickness;
    float profile=smoothstep(0.,.18,h)*(1.-smoothstep(.61,1.,h));
    vec3 uv=p*vec3(.0027,.0058,.0027)+vec3(.00065,0.,.00028)*clock;
    float masses=textureLod(cloudVolume,uv,0.).r;
    float curls=textureLod(cloudVolume,uv*3.17+vec3(.43,.14,.36),0.).r;
    // Leave navigable gaps around the islands in fair weather. Storms can close them.
    float gap=cloudMode==3?.13*(1.-cover):0.;
    return profile*smoothstep(.42-.24*cover+gap,.68-.21*cover+gap,masses+.23*(curls-.5));
}

float deckDensity(vec3 point,float base,float thickness,float cover,float clock){
    if(cloudMode==3){
        if(point.y<base){
            base-=32.;thickness=17.+4.*cover;
            point.xz+=vec2(317.,-143.);
        }else if(point.y>=base+80.){
            base+=80.;thickness=21.+7.*cover;
            point.xz+=vec2(-214.,591.);
        }
    }
    if(point.y<=base||point.y>=base+thickness)return 0.;
    return cloudDensity(point,base,thickness,cover,clock);
}

// March each occupied altitude band separately, so gaps between island decks
// do not dilute the optical depth or waste samples.
float cloudTransmission(vec3 point,vec3 light,float cover,float clock,int quality){
    if(cloudMode<2||light.y<=.015)return 1.;
    float base=mix(146.,104.,cover),thickness=mix(48.,78.,cover);
    int samples=2+2*quality;
    float optical=0.;
    for(int layer=0;layer<(cloudMode==3?3:1);++layer){
        float bottom=base,depth=thickness;
        if(layer==1){bottom-=32.;depth=17.+4.*cover;}
        if(layer==2){bottom+=80.;depth=21.+7.*cover;}
        float start=max(0.,(bottom-point.y)/light.y);
        float end=min(950.,(bottom+depth-point.y)/light.y);
        if(end<=start)continue;
        float stepSize=(end-start)/float(samples);
        for(int i=0;i<samples;++i){
            float t=start+(float(i)+.5)*stepSize;
            optical+=deckDensity(point+light*t,base,thickness,cover,clock)*stepSize*(1.-smoothstep(710.,950.,t));
        }
    }
    float extinction=cloudMode==3?mix(.018,.092,cover*cover):.092;
    return exp(-optical*extinction);
}
