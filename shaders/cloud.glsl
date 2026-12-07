#include "cloud_density.glsl"
uniform float stormDark;
uniform float lightVisibility;

vec4 cloudLayer(vec3 eye,vec3 ray,float surface,vec3 lamp,float day,float cover,float flash,vec3 pigment,float clock){
    float base=mix(146.,104.,cover),thickness=mix(48.,78.,cover);
    vec2 bounds=cloudMode==3?vec2(base-32.,base+80.+21.+7.*cover):vec2(base,base+thickness);
    float limit=min(surface,950.),start=0.,end=limit;
    if(abs(ray.y)>.0001){
        vec2 hit=(bounds-eye.y)/ray.y;
        start=max(0.,min(hit.x,hit.y));end=min(limit,max(hit.x,hit.y));
    }else if(eye.y<=bounds.x||eye.y>=bounds.y)return vec4(0.,0.,0.,1.);
    if(end<=start)return vec4(0.,0.,0.,1.);
    int steps=int(clamp(ceil((end-start)/5.),6.,cloudMode==3?56.:44.));
    float stride=(end-start)/float(steps),transmission=1.;
    vec3 scatter=vec3(0.);
    vec3 ambient=mix(vec3(.014,.022,.044),vec3(.37,.48,.61),day)*(1.-.86*stormDark);
    vec3 sun=mix(vec3(.065,.095,.16),vec3(.99,.91,.76),day)*(1.-.94*stormDark)*lightVisibility;
    float forwardGlow=1.+.5*pow(max(dot(ray,lamp),0.),8.);
    float extinction=cloudMode==3?mix(.018,.092,cover*cover):.092;
    for(int i=0;i<steps;++i){
        float dist=start+(float(i)+.5)*stride;
        vec3 point=eye+ray*dist;
        float density=deckDensity(point,base,thickness,cover,clock)*(1.-smoothstep(710.,950.,dist));
        if(density>.002){
            float shade=deckDensity(point+lamp*11.,base,thickness,cover,clock)+.65*deckDensity(point+lamp*26.,base,thickness,cover,clock);
            float fraction=1.-exp(-density*stride*extinction);
            vec3 lit=pigment*(ambient+sun*exp(-2.8*shade)*forwardGlow)+vec3(.86*flash);
            scatter+=transmission*fraction*lit;transmission*=1.-fraction;
            if(transmission<.012)break;
        }
    }
    return vec4(scatter,transmission);
}
vec3 marchClouds(vec3 backdrop,vec3 eye,vec3 ray,float surface,vec3 lamp,float day,float cover,float flash,vec3 pigment,float clock){
    vec4 layer=cloudLayer(eye,ray,surface,lamp,day,cover,flash,pigment,clock);
    return backdrop*layer.a+layer.rgb;
}
