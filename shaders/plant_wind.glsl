vec3 rotatePlant(vec3 v,vec3 axis,float angle){
    float c=cos(angle),s=sin(angle);
    return v*c+cross(axis,v)*s+axis*dot(axis,v)*(1.-c);
}
vec2 foliagePressure(){
    int packedTilt=int(plantTransform[3][3]+.5)-2;
    if(packedTilt<0)return vec2(0.);
    return (vec2(packedTilt%1024,packedTilt/1024)-512.)/400.;
}
vec3 windPosition(vec3 p,vec2 uv,int species,inout vec3 normal){
    float tip=tileAtlas!=0?vertexColor.a:clamp(1.-uv.y,0.,1.);
    if(instancedPlants!=0 && species<5 && vertexTangent.w==-.5){
        vec3 pivot=(plantTransform*vec4(vertexTangent.xyz,1.)).xyz;
        vec3 center=(plantTransform*vec4(.5,.5,.5,1.)).xyz;
        vec2 outwards=pivot.xz-center.xz;
        vec2 facing=normal.xz;
        if(dot(facing,facing)<.001)facing=dot(outwards,outwards)>.001?outwards:vec2(1.,0.);
        facing=normalize(facing);
        vec2 press=foliagePressure();
        float phase=dot(pivot,vec3(.73,1.9,.56));
        float wind=.075*(1.+stormWind)*sin(phase-windTime*1.55)+.045*stormWind;
        vec2 load=press+outwards*.75*length(press)+wind*vec2(1.,.48);
        float angle=clamp(dot(facing,load)*(species==1?.83:1.24),-1.38,1.38);
        vec3 axis=vec3(facing.y,0.,-facing.x);
        normal=rotatePlant(normal,axis,angle);
        return pivot+rotatePlant(p-pivot,axis,angle);
    }
    if(instancedPlants!=0 && (species==3||species==4)){
        vec3 root=(plantTransform*vec4(.5,0.,.5,1.)).xyz;
        float breeze=.075*(1.+stormWind)*sin(dot(root.xz,vec2(.43,.29))-windTime*1.55);
        vec2 tilt=foliagePressure()+vec2(breeze,.4*breeze);
        float angle=length(tilt);
        if(angle<.0001)return p;
        vec3 axis=vec3(tilt.y,0.,-tilt.x)/angle;
        normal=rotatePlant(normal,axis,angle);
        return root+rotatePlant(p-root,axis,angle);
    }
    if(instancedPlants!=0 && species>=5){
        vec3 root=(plantTransform*vec4(.5,0.,.5,1.)).xyz;
        vec2 away=root.xz-traveler.xz;
        float range=length(away);
        float press=(1.-smoothstep(.12,.85,range))*(1.-smoothstep(.9,1.65,abs(p.y-traveler.y)));
        p.xz+=away/max(.09,range)*press*tip*.51;p.y-=.29*press*tip;
        vec2 cell=(floor(p.xz)-flowOrigin+.5)/35.;
        vec2 current=all(greaterThan(cell,vec2(0)))&&all(lessThan(cell,vec2(1)))?(textureLod(flowMap,cell,0.).rg*255.-128.)/28.:vec2(0);
        p.xz+=(clamp(current,vec2(-3),vec2(3))*.14+vec2(sin(p.z*.82+windTime*1.9),cos(p.x*.7+windTime*1.57))*.06)*tip*tip;
        return p;
    }
    float front=dot(p.xz,vec2(.43,.29));
    float gust=(sin(front-windTime*1.55)+.34*sin(front*.52-windTime*.73))*(1.+.95*stormWind)+stormWind*(.50+.31*sin(front*1.4-windTime*3.9));
    if(species==1){
        float flutter=sin(p.y*3.8+p.z*1.9+windTime*3.8);
        return p+vec3(.074*gust+.026*flutter,.021*flutter,.037*gust)*(.14+.86*tip);
    }
    if(species==2)return p+vec3(.15*gust+.038*sin(2.4*front-windTime*3.1),-.018*abs(gust),.062*gust)*tip*tip;
    if(species==3)return p+vec3(.058*(1.+stormWind)*sin(front*.65-windTime*1.13)+.034*stormWind,-.008*abs(gust),.027*gust)*tip*tip;
    return p+vec3(.084*gust,.017*sin(front-windTime*2.),.036*gust)*tip*tip;
}
