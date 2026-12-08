#include "cloud_density.glsl"
uniform float stormDark;
uniform float lightVisibility;

float cloudPhase(float cosTheta){
    float g1=.62,g2=-.28;
    float p1=(1.-g1*g1)/pow(max(.08,1.+g1*g1-2.*g1*cosTheta),1.5);
    float p2=(1.-g2*g2)/pow(max(.08,1.+g2*g2-2.*g2*cosTheta),1.5);
    return .25*mix(p2,p1,.72);
}

vec4 cloudLayer(vec3 eye,vec3 ray,float surface,vec3 lamp,float day,float cover,float flash,vec3 pigment,float clock){
    if(cover<.035)return vec4(0.,0.,0.,1.);
    float base=mix(154.,102.,cover),thickness=mix(44.,84.,cover);
    vec2 bounds=cloudEnvelope(cover);
    float limit=min(surface,1480.),start=0.,end=limit;
    if(abs(ray.y)>.0001){
        vec2 hit=(bounds-eye.y)/ray.y;
        start=max(0.,min(hit.x,hit.y));end=min(limit,max(hit.x,hit.y));
    }else if(eye.y<=bounds.x||eye.y>=bounds.y)return vec4(0.,0.,0.,1.);
    if(end<=start)return vec4(0.,0.,0.,1.);
    int maxSteps=cloudMode==3?44:34;
    int steps=int(clamp(ceil((end-start)/6.5),6.,float(maxSteps)));
    float stride=(end-start)/float(steps),transmission=1.;
    float jitter=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
    vec3 scatter=vec3(0.);
    float twilight=1.-smoothstep(.02,.32,abs(lamp.y));
    vec3 skyBounce=mix(vec3(.013,.021,.043),vec3(.32,.44,.59),day)*(1.-.84*stormDark);
    vec3 topAmbient=mix(vec3(.022,.035,.068),vec3(.50,.62,.76),day)*(1.-.80*stormDark);
    vec3 sunTint=mix(vec3(.99,.92,.79),vec3(1.06,.62,.34),twilight*day);
    vec3 sun=mix(vec3(.07,.10,.17),sunTint,day)*(1.-.92*stormDark)*lightVisibility;
    float cosTheta=dot(ray,lamp);
    float phase=.75+1.35*min(cloudPhase(cosTheta),3.2);
    float extinction=cloudMode==3?mix(.020,.094,cover*cover):mix(.052,.096,cover);
    float dist=start+jitter*stride;
    bool inside=false;
    for(int i=0;i<maxSteps;++i){
        if(dist>=end)break;
        vec3 point=eye+ray*dist;
        float fade=1.-smoothstep(1050.,1480.,dist);
        float density=deckDensity(point,base,thickness,cover,clock)*fade;
        if(density>.002){
            if(!inside){
                inside=true;
                dist=max(start,dist-stride);
                point=eye+ray*dist;
                density=deckDensity(point,base,thickness,cover,clock)*(1.-smoothstep(1050.,1480.,dist));
            }
            if(density>.002){
                float shade=deckDensity(point+lamp*12.,base,thickness,cover,clock)+.65*deckDensity(point+lamp*30.,base,thickness,cover,clock);
                float fraction=1.-exp(-density*stride*extinction);
                float heightRatio=clamp((point.y-bounds.x)/max(1.,bounds.y-bounds.x),0.,1.);
                vec3 ambient=mix(skyBounce,topAmbient,heightRatio);
                float powder=1.-.52*exp(-density*3.6);
                float direct=exp(-2.6*shade)*mix(1.,powder,.7)+.16*exp(-.75*shade);
                vec3 lit=pigment*(ambient+sun*direct*phase)+vec3(.88*flash);
                scatter+=transmission*fraction*lit;
                transmission*=1.-fraction;
                if(transmission<.014)break;
            }
            dist+=stride;
        }else{
            inside=false;
            dist+=stride*2.;
        }
    }
    return vec4(scatter,transmission);
}

vec3 marchClouds(vec3 backdrop,vec3 eye,vec3 ray,float surface,vec3 lamp,float day,float cover,float flash,vec3 pigment,float clock){
    vec4 layer=cloudLayer(eye,ray,surface,lamp,day,cover,flash,pigment,clock);
    return backdrop*layer.a+layer.rgb;
}
