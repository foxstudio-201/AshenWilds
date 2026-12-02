#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform sampler2D sceneTexture;
uniform sampler2D diffuseRadiance;
uniform sampler2D sceneDepth;
uniform float bloomStrength;
uniform float exposure;
uniform vec2 projectionScale;
uniform int aoEnabled;
uniform float aoRadius;
uniform int giSamples;
uniform int raySamples;
uniform int edgeFilter;
uniform float sharpness;
uniform mat4 inverseView, moonVP, moonNearVP;
uniform sampler2D moonShadow, moonNearShadow;
uniform vec3 moonDirection;
uniform vec3 shaftColor;
uniform int immersed,depthReadable;
uniform float daylight,windTime,waterTime,eyeDepth;
uniform float airFogFar;
uniform vec4 lensDrops[16],lensShape[16];
uniform int lensTiles[64];
uniform vec3 skyPigment;
uniform float overcast,lightning;
#include "cloud.glsl"
out vec4 finalColor;

// raylib desktop's default perspective clip range is 0.01 to 1000.
vec3 viewPosition(vec2 uv) {
    float depth = texture(sceneDepth,uv).r;
    float z = 10.0 / (1000.0-depth*999.99);
    return vec3((2.*uv-1.)*projectionScale*z,-z);
}
float contactOcclusion(vec2 uv) {
    vec3 center = viewPosition(uv);
    float reach=length(center);
    float footprint=aoRadius*float(textureSize(sceneDepth,0).y)/(-2.*center.z*projectionScale.y);
    float confidence=(1.-smoothstep(10.,34.,reach))*smoothstep(1.4,4.2,footprint);
    if(confidence<=.001)return 1.;
    vec2 texel=1./vec2(textureSize(sceneDepth,0));
    vec3 left=center-viewPosition(uv-vec2(texel.x,0.)),right=viewPosition(uv+vec2(texel.x,0.))-center;
    vec3 down=center-viewPosition(uv-vec2(0.,texel.y)),up=viewPosition(uv+vec2(0.,texel.y))-center;
    vec3 dx=abs(left.z)<abs(right.z)?left:right,dy=abs(down.z)<abs(up.z)?down:up;
    if(max(abs(dx.z),abs(dy.z))>.06-.015*center.z)return 1.;
    vec3 plane=cross(dx,dy),normal=plane/max(length(plane),.00000001);
    float radius = aoRadius;
    vec2 stepUV = vec2(radius) / (-2.*center.z*projectionScale);
    float blocked=0.;
    for (int i=0;i<16;++i) {
        float t=(float(i)+.5)/16.;
        float angle=float(i)*2.39996;
        vec3 delta=viewPosition(uv+vec2(cos(angle),sin(angle))*sqrt(t)*stepUV)-center;
        float d=max(length(delta),.0001);
        blocked+=max(dot(normal,delta/d)-.12,0.)*(1.-smoothstep(.04,radius*1.4,d));
    }
    return mix(1.,clamp(1.-blocked*.16,.40,1.),confidence);
}
float luminance(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }
vec3 antialias(vec2 uv) {
    vec2 inv=1./vec2(textureSize(sceneTexture,0));
    vec3 c=texture(sceneTexture,uv).rgb;
    vec3 n=texture(sceneTexture,uv+vec2(0,inv.y)).rgb, s=texture(sceneTexture,uv-vec2(0,inv.y)).rgb;
    vec3 e=texture(sceneTexture,uv+vec2(inv.x,0)).rgb, w=texture(sceneTexture,uv-vec2(inv.x,0)).rgb;
    float dx=abs(luminance(e)-luminance(w)), dy=abs(luminance(n)-luminance(s));
    float edge=smoothstep(.025,.18,max(dx,dy));
    vec3 filtered=mix(c,dx>dy ? (e+w)*.5 : (n+s)*.5,edge*.28*float(edgeFilter));
    vec3 residual=c-.25*(n+s+e+w);
    return clamp(filtered+sharpness*clamp(residual,-.12,.12),min(c,min(min(n,s),min(e,w))),max(c,max(max(n,s),max(e,w))));
}
// Gather direct radiance from nearby visible surfaces. Reject samples behind
// the receiving plane and attenuate distant geometry in view space.
vec3 indirectLight(vec2 uv) {
    vec3 center=viewPosition(uv);
    vec3 n=normalize(cross(dFdx(center),dFdy(center)));
    if(center.z < -45.) return vec3(0.);
    const float reach=.48;
    vec2 radius=vec2(reach)/(-2.*center.z*projectionScale);
    vec3 gathered=vec3(0.);
    for(int i=0;i<giSamples;++i) {
        float t=(float(i)+.5)/float(giSamples);
        float angle=float(i)*2.39996;
        vec2 p=uv+vec2(cos(angle),sin(angle))*sqrt(t)*radius;
        if(any(lessThan(p,vec2(0))) || any(greaterThan(p,vec2(1)))) continue;
        vec3 hit=viewPosition(p), delta=hit-center;
        float d=length(delta);
        vec2 pixel=1./vec2(textureSize(sceneDepth,0));
        vec3 sender=cross(viewPosition(p+vec2(pixel.x,0))-hit,viewPosition(p+vec2(0,pixel.y))-hit);
        vec3 dir=delta/max(.0001,d);
        float facing=max(0.,dot(n,dir))*max(0.,-dot(sender,dir)/max(.000001,length(sender)));
        float weight=facing*(1.-smoothstep(.06,reach,d));
        gathered+=texture(diffuseRadiance,p).rgb*weight;
    }
    return gathered*(1.6/float(giSamples));
}
float shadowVisibility(vec3 world) {
    vec3 q=(moonNearVP*vec4(world,1)).xyz*.5+.5;
    if(all(greaterThan(q,vec3(.003))) && all(lessThan(q,vec3(.997))))
        return smoothstep(-.00023,.00010,texture(moonNearShadow,q.xy).r-q.z+.0001);
    q=(moonVP*vec4(world,1)).xyz*.5+.5;
    if(any(lessThan(q,vec3(0))) || any(greaterThan(q,vec3(1)))) return 1.;
    return smoothstep(-.00045,.00018,texture(moonShadow,q.xy).r-q.z+.0002);
}
vec3 shafts(vec2 uv,out float transmission){
    vec3 view=viewPosition(uv);
    vec3 dir=normalize(mat3(inverseView)*normalize(view));
    float reach=min(length(view),immersed!=0?24.:105.);
    float phaseG=immersed!=0?.76:.69;
    float mu=dot(dir,moonDirection);
    float phase=(1.-phaseG*phaseG)/pow(max(.11,1.+phaseG*phaseG-2.*phaseG*mu),1.5);
    float jitter=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
    float scattered=0.,throughput=1.;
    float invCount=1./float(raySamples);
    for(int i=0;i<raySamples;++i){
        float a=float(i)*invCount,b=a+invCount;
        float t=reach*mix(a*a,b*b,.24+.52*jitter),dt=reach*(b*b-a*a);
        vec3 world=inverseView[3].xyz+dir*t;
        float density=immersed!=0?.065:.022*exp(-max(0.,world.y-inverseView[3].y+1.)*.064);
        float extinction=exp(-density*dt);
        float beam=shadowVisibility(world);
        if(daylight>=0. && immersed==0){
            vec2 cloud=(world.xz+moonDirection.xz*(85.-world.y)/max(.12,moonDirection.y))*.06+windTime*vec2(.012,.006);
            float gaps=sin(cloud.x+.7*sin(cloud.y))+sin(1.32*cloud.y+.6*cos(cloud.x*.8));
            beam*=mix(.25,1.,smoothstep(-.83,.52,gaps));
        }
        scattered+=throughput*(1.-extinction)*beam;throughput*=extinction;
    }
    transmission=throughput;
    float strength=daylight>=0.&&immersed==0 ? .34 : .225;
    return shaftColor*scattered*(.050+strength*min(phase,8.));
}
void main() {
    vec2 uv=fragTexCoord,offset=vec2(0.);
    vec2 dimensions=vec2(textureSize(sceneTexture,0));
    vec2 aspect=vec2(dimensions.x/dimensions.y,1.);
    ivec2 tile=clamp(ivec2(uv*8.),ivec2(0),ivec2(7));
    int mask=immersed==0?lensTiles[tile.y*8+tile.x]:0;
    for(int i=0;mask!=0;++i,mask>>=1){
        if((mask&1)==0)continue;
        vec4 drop=lensDrops[i];
        vec2 q=(uv-drop.xy)*aspect/drop.z;
        vec4 shape=lensShape[i];
        if(abs(q.x)>1.5||q.y < -1.4||q.y>shape.z*1.5)continue;
        vec2 bulb=vec2(q.x*1.18,(q.y-.12)/max(.72,shape.z));
        float head=dot(bulb,bulb);
        float body=max(0.,1.-head);
        offset+=drop.w*drop.z/aspect*bulb*(body*.90);
    }
    uv=clamp(uv+offset,.001,.999);
    vec3 scene=antialias(uv);
    float visible=1.;
    if(daylight>=0.&&immersed==0&&(aoEnabled!=0||giSamples>0||raySamples>0))
        visible=1.-smoothstep(.27*airFogFar,airFogFar,length(viewPosition(uv)));
    if (aoEnabled!=0&&visible>0.) scene*=mix(1.,contactOcclusion(uv),visible);
    if(giSamples>0&&visible>0.) scene+=visible*sqrt(max(scene,vec3(.004)))*indirectLight(uv);
    if(raySamples>0){
        float transmission;
        vec3 scattered=shafts(uv,transmission);
        // Attenuate incident radiance along the same visible segment as the in-scattered light.
        if(daylight>=0.&&immersed==0)
            scene*=mix(1.,transmission,.46*visible*(1.-smoothstep(.99985,1.,texture(sceneDepth,uv).r)));
        scene+=scattered;
    }
    vec3 glow=bloomStrength>0. ? texture(texture0,uv).rgb : vec3(0.);
    scene+=glow*bloomStrength;
    if(immersed==2){
        float distanceInMelt=depthReadable!=0?min(6.,length(viewPosition(fragTexCoord))):2.;
        vec3 transmission=exp(-vec3(1.45,2.25,3.8)*distanceInMelt);
        scene=mix(vec3(.32,.052,.009),scene,transmission);
    }else if(immersed==1){
        float travel=depthReadable!=0?min(48.,length(viewPosition(fragTexCoord))):5.;
        // Spectral extinction also colours a near wall immediately after the eye crosses the waterline.
        vec3 trans=exp(-vec3(.62,.232,.129)*(travel+.48));
        vec3 inscatter=mix(vec3(.006,.025,.049),vec3(.012,.177,.215),daylight);
        if(depthReadable!=0 && daylight>0.){
            vec3 hit=(inverseView*vec4(viewPosition(fragTexCoord),1.)).xyz;
            vec3 n=normalize(cross(dFdx(hit),dFdy(hit)));
            vec2 uv=hit.xz+hit.y*vec2(.31,.44);
            vec2 crest=sin(uv*vec2(3.43,4.1)+sin(uv.yx*2.18+waterTime*.56)+.29*sin(uv.yx*3.4-waterTime*.47));
            float focus=pow(max(0.,1.-abs(crest.x+crest.y)*1.75),4.);
            float sun=raySamples>0?shadowVisibility(hit+.023*n):1.;
            scene*=1.+vec3(1.3,1.08,.62)*focus*sun*daylight*max(0.,dot(n,moonDirection))*(1.-smoothstep(6.,16.,travel));
        }
        vec3 downLight=exp(-vec3(.13,.073,.055)*min(eyeDepth,45.));
        scene=mix(inscatter,scene,trans)*downLight;
    }
    if(cloudMode==2&&immersed==0&&depthReadable!=0){
        vec3 view=viewPosition(uv),ray=normalize(mat3(inverseView)*view);
        scene=marchClouds(scene,inverseView[3].xyz,ray,length(view),moonDirection,max(daylight,0.),overcast,lightning,skyPigment,windTime);
    }
    vec3 color=scene*exposure;
    color=color/(1.+color*.68);
    float vignette=1.-.22*pow(length((fragTexCoord-.5)*1.38),2.);
    finalColor=vec4(vignette*pow(max(color,vec3(0.)),vec3(1./2.2)),1.);
}
