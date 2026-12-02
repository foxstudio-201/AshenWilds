uniform int cloudMode;
uniform sampler3D cloudVolume;
uniform float stormDark;

float cloudDensity(vec3 p,float base,float thickness,float cover,float clock){
    float h=(p.y-base)/thickness;
    float profile=smoothstep(0.,.18,h)*(1.-smoothstep(.61,1.,h));
    vec3 uv=p*vec3(.0027,.0058,.0027)+vec3(.00065,0.,.00028)*clock;
    float masses=texture(cloudVolume,uv).r;
    float curls=texture(cloudVolume,uv*3.17+vec3(.43,.14,.36)).r;
    return profile*smoothstep(.42-.24*cover,.68-.21*cover,masses+.23*(curls-.5));
}

vec3 marchClouds(vec3 backdrop,vec3 eye,vec3 ray,float surface,vec3 lamp,float day,float cover,float flash,vec3 pigment,float clock){
    float base=mix(146.,104.,cover),thickness=mix(48.,78.,cover);
    float limit=min(surface,950.),start=0.,end=limit;
    if(abs(ray.y)>.0001){
        vec2 hit=(vec2(base,base+thickness)-eye.y)/ray.y;
        start=max(0.,min(hit.x,hit.y));end=min(limit,max(hit.x,hit.y));
    }else if(eye.y<=base||eye.y>=base+thickness)return backdrop;
    if(end<=start)return backdrop;
    int steps=int(clamp(ceil((end-start)/5.),6.,44.));
    float stride=(end-start)/float(steps),transmission=1.;
    vec3 scatter=vec3(0.);
    vec3 ambient=mix(vec3(.026,.040,.076),vec3(.37,.48,.61),day)*(1.-.86*stormDark);
    vec3 sun=mix(vec3(.10,.15,.25),vec3(.99,.91,.76),day)*(1.-.94*stormDark);
    float forwardGlow=1.+.5*pow(max(dot(ray,lamp),0.),8.);
    for(int i=0;i<steps;++i){
        float dist=start+(float(i)+.5)*stride;
        vec3 point=eye+ray*dist;
        float density=cloudDensity(point,base,thickness,cover,clock)*(1.-smoothstep(710.,950.,dist));
        if(density>.002){
            float shade=cloudDensity(point+lamp*11.,base,thickness,cover,clock)+.65*cloudDensity(point+lamp*26.,base,thickness,cover,clock);
            float fraction=1.-exp(-density*stride*.092);
            vec3 lit=pigment*(ambient+sun*exp(-2.8*shade)*forwardGlow)+vec3(.86*flash);
            scatter+=transmission*fraction*lit;transmission*=1.-fraction;
            if(transmission<.012)break;
        }
    }
    return backdrop*transmission+scatter;
}
