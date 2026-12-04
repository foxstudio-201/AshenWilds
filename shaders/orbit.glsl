uniform vec4 stellarBodies[2]; // local, measured from the center of Eaturm
uniform vec4 systemPlanets[6]; // local, measured from the observer
uniform sampler2D systemSurface;
uniform float lunarGlow,siderealAngle;
uniform vec4 moonPoles[2];
uniform sampler2D planetSurface;
uniform sampler2D moonSurface;
uniform sampler2D outerMoonSurface;
uniform vec4 moonBodies[2]; // planet-centered positions in the local sky frame, with radius in w
uniform vec2 orbitalView; // visibility of the distant surface, fraction outside the atmosphere
const float planetRadius=8200.;
const float orbitPi=3.14159265;

vec2 sphereUV(vec3 n){
    return vec2(.5+atan(n.z,n.x)/(2.*orbitPi),.5-asin(clamp(n.y,-1.,1.))/orbitPi);
}

// A tangent frame connects the voxel world's east/north grid to the globe. Flying
// horizontally changes the sub-observer longitude and latitude even high above it.
vec3 geographicNormal(vec3 n){
    float lon=2.53+mirrorEye.x/planetRadius,lat=.42-mirrorEye.z/planetRadius;
    vec3 pole=vec3(cos(lon)*cos(lat),sin(lat),sin(lon)*cos(lat));
    vec3 east=vec3(-sin(lon),0.,cos(lon));
    return east*n.x+pole*n.y+cross(pole,east)*n.z;
}

vec3 orbitalSparks(vec3 ray,float frequency,float threshold){
    vec3 a=abs(ray);
    vec2 p=a.x>max(a.y,a.z)?ray.yz/a.x+vec2(sign(ray.x)*3.,1.):
           a.y>a.z?ray.xz/a.y+vec2(sign(ray.y)*7.,3.):ray.xy/a.z+vec2(sign(ray.z)*11.,5.);
    vec2 q=p*frequency,id=floor(q);
    float h=hash21(id+3.7);
    vec2 delta=fract(q)-(.16+.68*vec2(hash21(id+.31),hash21(id+.91)));
    float radius=.055+.05*hash21(id+5.3);
    float pixel=clamp(length(fwidth(q))*.33,.012,.20);
    float width=radius+pixel;
    float spark=exp(-dot(delta,delta)/(width*width))*radius/width;
    return step(threshold,h)*spark*mix(vec3(.62,.76,1.),vec3(1.,.79,.64),hash21(id+31.));
}

vec3 orbitalStars(vec3 d){
    // Continuous 3D direction for the dust lanes across the sky-map seams.
    vec2 g=vec2(dot(d,vec3(.84,0.,-.54)),dot(d,vec3(-.27,.86,-.43)));
    float fog=fbm(g*6.+4.);
    float lane=dot(d,normalize(vec3(.44,.52,.72)))+.12*(fog-.52);
    float band=exp(-lane*lane*13.);
    float dust=smoothstep(.005,.12,abs(lane+.045*(fbm(g*18.)-.48)));
    vec3 gas=mix(vec3(.021,.031,.081),vec3(.088,.055,.080),fog)*band*(.12+.88*dust)*(.20+fbm(g*36.));
    return vec3(.0006,.001,.003)+gas+orbitalSparks(d,76.,.961)+
        .58*orbitalSparks(d,152.,.978)+band*.38*orbitalSparks(d,205.,.950);
}

vec3 starsLight(vec3 ray){
    vec3 result=vec3(0.);
    vec3 eye=vec3(0.,planetRadius+mirrorEye.y,0.);
    for(int i=0;i<2;++i){
        vec3 offset=stellarBodies[i].xyz-eye;
        float r=stellarBodies[i].w/max(1.,length(offset));
        float s=length(ray-normalize(offset))/max(.00001,r);
        vec3 tint=i==0?vec3(1.,.75,.46):vec3(.54,.78,1.);
        result+=tint*((i==0?.38:.16)*exp(-2.7*max(0.,s-1.))+
            (i==0?3.:1.65)*(1.-smoothstep(.97,1.03,s))*(1.-.20*pow(min(s,1.),5.)));
    }
    return result;
}
vec3 inertialDirection(vec3 ray){
    vec3 fixedDirection=geographicNormal(ray);
    vec2 cs=vec2(cos(siderealAngle),sin(siderealAngle));
    fixedDirection.xz=vec2(dot(fixedDirection.xz,vec2(cs.x,-cs.y)),dot(fixedDirection.xz,cs.yx));
    return fixedDirection;
}
vec3 orbitalLights(vec3 ray){
    vec3 sky=orbitalStars(inertialDirection(ray))+starsLight(ray);
    vec3 primary=stellarBodies[0].xyz-vec3(0.,planetRadius+mirrorEye.y,0.);
    float nearest=1.e20;
    float minAngle=max(length(dFdx(ray)),length(dFdy(ray)))*.85;
    for(int i=0;i<6;++i){
        if(i==4)continue;
        vec3 delta=systemPlanets[i].xyz;
        float along=dot(delta,ray),distance=length(delta);
        if(along<=0.)continue;
        float radius=max(systemPlanets[i].w,distance*minAngle);
        vec3 radial=ray*along-delta;
        float rr=dot(radial,radial)/(radius*radius);
        if(rr>=1.)continue;
        float chord=radius*sqrt(1.-rr),hit=along-chord;
        if(hit>=nearest)continue;
        nearest=hit;
        vec3 n=normalize(radial-ray*chord);
        vec2 uv=clamp(sphereUV(inertialDirection(n)),vec2(.004),vec2(.996));
        vec3 rock=textureLod(systemSurface,vec2((float(i)+uv.x)/6.,uv.y),0.).rgb;
        float light=max(0.,dot(n,normalize(primary-delta)));
        sky=mix(sky,rock*(.11+1.35*light),1.-smoothstep(.79,1.,rr));
    }
    return sky;
}
float moonSunlight(vec3 point){
    vec3 delta=stellarBodies[0].xyz-point;
    float dist=length(delta);
    vec3 dir=delta/dist;
    float behind=-dot(point,dir);
    if(behind<=0.||behind>=dist)return 1.;
    float width=max(1.,stellarBodies[0].w*behind/dist);
    return smoothstep(planetRadius-width,planetRadius+width,length(cross(point,dir)));
}
vec3 innerMoonGlow(vec3 ray){
    vec3 delta=moonBodies[0].xyz-vec3(0.,planetRadius+mirrorEye.y,0.);
    if(dot(delta,ray)<=0.)return vec3(0.);
    float r=moonBodies[0].w;
    float dist=length(cross(delta,ray))/r;
    float edge=max(0.,dist-1.);
    return lunarGlow*vec3(.75,.85,1.)*(.20*exp(-5.8*edge)+.038*exp(-1.5*edge));
}
float nearestMoon(vec3 ray,out vec3 color){
    float nearest=1.e20;
    color=vec3(0.);
    for(int i=0;i<2;++i){
        vec3 delta=moonBodies[i].xyz-vec3(0.,planetRadius+mirrorEye.y,0.);
        float along=dot(delta,ray);
        vec3 radial=ray*along-delta;
        float chord2=moonBodies[i].w*moonBodies[i].w-dot(radial,radial);
        if(chord2<=0.)continue;
        float chord=sqrt(chord2);
        float hit=along>chord?along-chord:along+chord;
        if(hit<=0.||hit>=nearest)continue;
        nearest=hit;
        vec3 n=normalize(ray*hit-delta);
        // Tidal locking keeps the same lunar meridian facing Eaturm throughout its orbit.
        vec3 face=normalize(-moonBodies[i].xyz),pole=moonPoles[i].xyz;
        vec3 tangent=cross(face,pole);
        vec2 uv=sphereUV(vec3(dot(n,face),dot(n,pole),dot(n,tangent)));
        vec3 rock=i==0?textureLod(moonSurface,uv,0.).rgb:textureLod(outerMoonSurface,uv,0.).rgb;
        rock=pow(rock,vec3(2.2));
        vec3 point=moonBodies[i].xyz+n*moonBodies[i].w;
        float incident=max(0.,dot(n,normalize(stellarBodies[0].xyz-point)))*moonSunlight(point);
        color=(rock+vec3(.10))*(.018+(i==0?2.85:1.85)*incident);

    }
    return nearest;
}

float orbitalCloud(vec3 point){
    float radius=length(point);
    float h=clamp((radius-1.011)/.013,0.,1.);
    vec3 geo=geographicNormal(point/radius);
    // Two projections prevent pinching at the poles. Radial sampling gives
    // the cloud banks thickness and a longer optical path at the limb.
    vec2 shift=vec2(time*.00036,-time*.00014);
    vec2 p=geo.xz*1.8+geo.y*vec2(.74,-.47)+shift;
    float belt=.5+.5*sin(geo.y*11.+geo.x*2.6);
    float a=textureLod(texture0,p*.70,1.).r;
    float b=textureLod(texture0,p*3.1+h*.06,1.).r;
    return smoothstep(0.,.26,h)*(1.-smoothstep(.55,1.,h))*
        smoothstep(.54,.74,.68*a+.32*b+.09*belt);
}

vec3 orbitView(vec3 ray,vec3 lowSky){
    float vacuum=orbitalView.y;
    vec3 backdrop=vacuum>0.?mix(lowSky,orbitalLights(ray)+innerMoonGlow(ray),vacuum):lowSky;
    vec3 moonColor;
    float moonHit=nearestMoon(ray,moonColor);
    if(moonHit<1.e19)backdrop=mix(lowSky,moonColor,vacuum);
    vec3 eye=vec3(0.,1.+mirrorEye.y/planetRadius,0.);
    float closest=-dot(eye,ray);
    if(closest<=0.)return backdrop;
    vec3 axis=eye+closest*ray;
    float b2=dot(axis,axis);
    const float outer=1.047,cloudTop=1.024;
    if(b2>=outer*outer)return backdrop;
    if(moonHit<(closest-sqrt(outer*outer-b2))*planetRadius)return backdrop;
    float illumination=smoothstep(-.20,.50,dot(normalize(axis+vec3(0.,.0001,0.)),sunDir));
    vec3 color=backdrop;
    if(b2<1.){
        vec3 n=normalize(axis-ray*sqrt(1.-b2));
        float light=dot(n,sunDir);
        vec3 albedo=pow(texture(planetSurface,sphereUV(geographicNormal(n))).rgb,vec3(2.2));
        color=albedo*(.085+1.05*max(light,0.));
        illumination=smoothstep(-.18,.46,light);
        float haze=pow(1.-max(0.,dot(n,-ray)),2.8);
        color=mix(color,vec3(.19,.52,.92)*(.12+.88*illumination),.65*haze+.075);
    }
    if(b2<cloudTop*cloudTop&&cloudMode>=2){
        float halfChord=sqrt(cloudTop*cloudTop-b2);
        float end=b2<1.011*1.011?-sqrt(1.011*1.011-b2):halfChord;
        float stepSize=(end+halfChord)/8.;
        float optical=0.;
        for(int i=0;i<8;++i){
            vec3 p=axis+ray*(-halfChord+(float(i)+.5)*stepSize);
            optical+=orbitalCloud(p)*stepSize;
        }
        vec3 cloudColor=mix(vec3(.047,.069,.113),vec3(.87,.91,.98),illumination);
        color=mix(color,cloudColor,1.-exp(-146.*optical));
    }
    float rim=smoothstep(.965,1.,sqrt(b2))*(1.-smoothstep(1.,outer,sqrt(b2)));
    color=mix(color,vec3(.22,.57,1.)*(.12+.88*illumination),rim*.78);
    return mix(backdrop,color,orbitalView.x);
}
