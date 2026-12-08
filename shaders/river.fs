#version 330
in vec3 pos,normal;
in vec3 eyeOffset;
flat in float basinLayer;
out vec4 finalColor;
uniform sampler2D opaqueScene,opaqueDepth,mirrorScene,waves,shadowNear,shadowFar;
uniform sampler2D landscapeShadow;
uniform mat4 landscapeVP;
uniform float lightVisibility;
uniform mat4 mirrorVP,viewVP,inverseVP,lightNear,lightFar;
uniform vec3 eye,toLight;
uniform vec2 resolution;
uniform float time,daylight;
uniform int film,puddleReflection,waterReflection,cloudShadows;
uniform float puddleRadius,puddleSharpness,waterSharpness,cloudClock;
uniform vec2 basinOffset;
flat in int surfaceTile;
uniform sampler2D secondMirror;
uniform mat4 secondMirrorVP;
uniform vec2 mirrorLevels;
in float wetness;
in vec2 poolUV;
flat in int poolEdges;
float basinHash(vec2 p){
    vec3 q=fract(vec3(p.xyx)*.1031);
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
float basinNoise(vec2 p){
    vec2 cell=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(basinHash(cell),basinHash(cell+vec2(1,0)),f.x),
               mix(basinHash(cell+vec2(0,1)),basinHash(cell+1.),f.x),f.y);
}
float waterCoverage(){
    vec2 p=pos.xz+basinOffset+basinLayer*vec2(4.53,-2.91);
    vec2 warp=vec2(basinNoise(p*.29),basinNoise(p*.29+12.7));
    const mat2 twist=mat2(.80,.60,-.60,.80);
    p=twist*(p+warp*2.6);
    vec2 units=p*.27,id=floor(units),local=fract(units);
    float basin=2.;
    for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){
        vec2 off=vec2(dx,dz),key=id+off;
        vec2 center=.16+.68*vec2(basinHash(key),basinHash(key+37.9));
        vec2 v=(off+center-local)*mix(vec2(1.4,.81),vec2(.85,1.47),basinHash(key+19.3));
        basin=min(basin,length(v)*mix(.85,1.55,basinHash(key+91.7)));
    }
    float ground=.73*basin+.19*basinNoise(twist*p*.94)+.08*basinNoise(p*2.3)+.07;

    float water=wetness*clamp((puddleRadius-length(eyeOffset.xz))/3.,0.,1.);
    float level=mix(.09,.52,water);
    float barrier=2.;
    if((poolEdges&1)!=0)barrier=min(barrier,poolUV.x);
    if((poolEdges&2)!=0)barrier=min(barrier,1.-poolUV.x);
    if((poolEdges&4)!=0)barrier=min(barrier,poolUV.y);
    if((poolEdges&8)!=0)barrier=min(barrier,1.-poolUV.y);
    const vec2 corners[4]=vec2[4](vec2(0),vec2(1,0),vec2(1),vec2(0,1));
    for(int i=0;i<4;++i)if((poolEdges&(16<<i))!=0)barrier=min(barrier,length(poolUV-corners[i]));
    float margin=.10+.23*basinNoise(p*1.4);
    float shore=(1.-smoothstep(.0,margin+.25,barrier))*.49;
    float fringe=clamp(fwidth(ground+shore)*1.4,.025,.32);
    return smoothstep(-fringe,fringe,level-ground-shore)*smoothstep(.045,.14,water);

}
uniform vec3 fogColor,skyPigment;
uniform float terrainReveal;
uniform vec2 cameraFromPlayer;
uniform int horizontalFog;
uniform float fogNear,fogFar,overcast,lightning,stormDark;
uniform int submerged,hasDepth;
uniform vec4 flames[11];
#include "shadow.glsl"
#include "terrain_edge.glsl"
#include "caustics.glsl"
#include "cloud_density.glsl"
uniform vec2 cameraClip;
float viewDepth(float depth){return cameraClip.x*cameraClip.y/(cameraClip.y-depth*(cameraClip.y-cameraClip.x));}
vec2 ripple(vec2 uv){return texture(waves,uv).rg*2.-1.;}
float sunlight(vec3 offset,vec3 faceNormal){
    if(shadowsEnabled==0)return 1.;
    vec3 q=(mat3(lightNear)*offset+(lightNear*vec4(eye,1.)).xyz)*.5+.5;
    if(all(greaterThan(q,vec3(.003)))&&all(lessThan(q,vec3(.997))))return directVisibility(directionalShadow(shadowNear,lightNear,q,faceNormal,pcfRadius));
    q=(mat3(lightFar)*offset+(lightFar*vec4(eye,1.)).xyz)*.5+.5;
    vec3 wide=(mat3(landscapeVP)*offset+(landscapeVP*vec4(eye,1.)).xyz)*.5+.5;
    return directVisibility(landscapeVisibility(shadowFar,lightFar,q,landscapeShadow,landscapeVP,wide,faceNormal));
}
vec3 reflectionSample(sampler2D source,vec2 uv){
    float clarity=film!=0?puddleSharpness:(surfaceTile>=64&&surfaceTile<=66?1.:waterSharpness);
    if(clarity>=.995)return texture(source,uv).rgb;
    vec2 px=(1.-clarity)*8./vec2(textureSize(source,0));
    vec3 accum=texture(source,uv).rgb*4.;
    accum+=texture(source,clamp(uv+vec2(px.x,0),.002,.998)).rgb+texture(source,clamp(uv-vec2(px.x,0),.002,.998)).rgb;
    accum+=texture(source,clamp(uv+vec2(0,px.y),.002,.998)).rgb+texture(source,clamp(uv-vec2(0,px.y),.002,.998)).rgb;
    return accum*.125;
}
float reflectionEdge(vec2 uv){
    vec2 edge=min(uv,1.-uv);
    return smoothstep(.002,.018,min(edge.x,edge.y));
}
vec3 planarReflection(sampler2D mirror,mat4 projection,float level,vec2 slope,vec3 sky){
    vec4 h=projection*vec4(pos.x,level,pos.z,1.);
    if(h.w<=0.)return sky;
    vec2 uv=h.xy/h.w*.5+.5+slope*.071;
    return mix(sky,reflectionSample(mirror,clamp(uv,.002,.998)),reflectionEdge(uv));
}
vec3 reflectedScene(vec3 R,vec2 slope,vec3 sky){
    if(normal.y>.5){
        if(abs(pos.y-mirrorLevels.x)<.015)return planarReflection(mirrorScene,mirrorVP,mirrorLevels.x,slope,sky);
        if(abs(pos.y-mirrorLevels.y)<.015)return planarReflection(secondMirror,secondMirrorVP,mirrorLevels.y,slope,sky);
    }
    if(hasDepth==0)return sky;
    vec3 start=pos+normalize(normal)*.035;
    vec4 origin=viewVP*vec4(start,1.),ray=viewVP*vec4(R,0.);
    float nearT=0.,t=.15;
    for(int i=0;i<25;++i){
        vec4 q=origin+ray*t;
        if(q.w<=0.)break;
        vec2 uv=q.xy/q.w*.5+.5;
        if(reflectionEdge(uv)<=0.)break;
        float gap=q.w-viewDepth(texture(opaqueDepth,uv).r);
        if(gap>=0.){
            float farT=t;
            for(int j=0;j<5;++j){
                float mid=.5*(nearT+farT);
                q=origin+ray*mid;
                uv=q.xy/q.w*.5+.5;
                if(q.w<viewDepth(texture(opaqueDepth,uv).r))nearT=mid;
                else farT=mid;
            }
            q=origin+ray*farT;
            uv=q.xy/q.w*.5+.5;
            float hit=q.w-viewDepth(texture(opaqueDepth,uv).r);
            if(hit<min(.45,.12+farT*.013))return mix(sky,reflectionSample(opaqueScene,uv),reflectionEdge(uv));
            break;
        }
        nearT=t;
        t=t*1.19+.09;
    }
    return sky;
}
uniform float lodDissolve;
void main(){
    if(lodDissolve!=0.){
        float threshold=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
        if((lodDissolve>0. && threshold<lodDissolve)||(lodDissolve<0. && threshold>=1.+lodDissolve))discard;
    }
    float coverage=film!=0?waterCoverage():1.;
    if(coverage<=.002)discard;
    float fogDistance=horizontalFog!=0?length(eyeOffset.xz):length(eyeOffset);
    float edge=terrainEdge(terrainReveal,length(eyeOffset.xz+cameraFromPlayer));
    vec3 V=normalize(-eyeOffset);
    vec3 geometric=normalize(normal);
    bool top=abs(geometric.y)>.5;
    vec2 surfaceUV=top?pos.xz:vec2(pos.x+pos.z,-pos.y);
    if(film==0 && surfaceTile>=64 && surfaceTile<=66){
        vec2 facet=floor(surfaceUV*15.)/15.;
        vec2 slope=.046*vec2(basinNoise(facet*4.)-.5,basinNoise(facet*4.+14.)-.5);
        vec3 T=top?vec3(1,0,0):normalize(cross(vec3(0,1,0),geometric));
        vec3 N=normalize(geometric+slope.x*T+slope.y*cross(geometric,T));
        if(dot(V,N)<0.)N=-N;
        vec2 uv=gl_FragCoord.xy/resolution;
        vec3 ice=texture(opaqueScene,uv).rgb;
        if(surfaceTile==66){
            float z=viewDepth(gl_FragCoord.z);
            float thickness=hasDepth!=0?clamp((viewDepth(texture(opaqueDepth,uv).r)-z)*distance(eye,pos)/max(z,.01),.08,2.4):.9;
            vec3 ray=refract(-V,N,1./1.31);
            vec4 projected=viewVP*vec4(pos+ray*thickness*.82,1.);
            vec2 bent=clamp(projected.xy/max(.001,projected.w)*.5+.5,.002,.998);
            if(hasDepth!=0&&viewDepth(texture(opaqueDepth,bent).r)<z+.012)bent=uv;
            vec2 dispersion=(bent-uv)*.028;
            vec3 behind=vec3(texture(opaqueScene,bent+dispersion).r,texture(opaqueScene,bent).g,texture(opaqueScene,bent-dispersion).b);
            vec3 through=exp(-thickness*vec3(.24,.07,.036));
            ice=behind*through+(1.-through)*vec3(.15,.56,.71)*(.16+.84*daylight);
        }
        vec3 R=reflect(-V,N),sky=mix(vec3(.018,.04,.085),vec3(.46,.72,.89),daylight)*skyPigment*(1.-stormDark);
        float f0=surfaceTile==66?.12:surfaceTile==65?.11:.075;
        float fresnel=f0+(1.-f0)*pow(1.-clamp(dot(V,N),0.,1.),3.5);
        ice=mix(ice,reflectedScene(R,slope,mix(sky,fogColor,overcast)),fresnel);
        float rim=pow(1.-abs(dot(V,N)),3.);
        float cloudLight=cloudShadows!=0?cloudTransmission(pos,toLight,overcast,cloudClock,cloudShadowQuality):1.;
        ice+=cloudLight*sunlight(eyeOffset,geometric)*lightVisibility*daylight*pow(max(dot(reflect(-toLight,N),V),0.),145.)*vec3(1.6,1.77,1.85)*(1.-overcast);
        ice+=vec3(.68,.87,1.)*(.014+.12*rim)*(.18+daylight+lightning);
        ice+=.24*plasmaRadiance(pos,N,V,3.);
        finalColor=vec4(mix(ice,fogColor,max(edge,smoothstep(fogNear,fogFar,fogDistance))),1.);
        return;
    }
    vec2 a=ripple(surfaceUV*.155+time*vec2(.019,-.011));
    vec2 b=ripple(surfaceUV.yx*.483+time*vec2(-.029,.021)).yx;
    vec2 slope=.54*a+.25*b+.025*vec2(sin(dot(pos.xz,vec2(.77,.63))+time*.98),cos(pos.z*.72-time*.66));
    float spray=0.;
    if(film==0 && surfaceTile==17 && !top){
        vec2 sheet=vec2(surfaceUV.x*2.3,(pos.y+time*4.8)*.52);
        float ribs=basinNoise(sheet+.28*ripple(sheet*.33));
        spray=smoothstep(.53,.85,ribs)*(.45+.55*basinNoise(sheet*.42));
        slope+=.15*vec2(ribs-.5,spray);
    }
    if(film!=0){
        vec2 local=fract(pos.xz*2.)-.5;
        float phase=fract(time*.67+dot(floor(pos.xz*2.),vec2(.27,.73)));
        float ring=length(local)-phase*.53;
        slope=.09*slope+local*exp(-ring*ring*650.)*(1.-phase)*.16*overcast;
    }
    vec3 N=normalize(geometric+(top?vec3(slope.x,0.,slope.y):vec3(slope.x,slope.y,slope.x)));
    if(dot(N,V)<0.)N=-N;
    vec2 uv=gl_FragCoord.xy/resolution;
    float z=viewDepth(gl_FragCoord.z);
    float rayScale=distance(eye,pos)/max(z,.01);
    float thickness=hasDepth!=0?max(0.,viewDepth(texture(opaqueDepth,uv).r)-z)*rayScale:3.;
    vec4 h0=viewVP*vec4(pos,1.),h1=viewVP*vec4(pos+vec3(slope.x,0.,slope.y),1.);
    vec2 bend=(h1.xy/h1.w-h0.xy/h0.w)*.5;
    vec2 behind=clamp(uv+bend*min(thickness,2.)*.52,.001,.999);
    if(hasDepth!=0 && viewDepth(texture(opaqueDepth,behind).r)<z+.008)behind=uv;
    if(hasDepth!=0)thickness=max(0.,viewDepth(texture(opaqueDepth,behind).r)-z)*rayScale;
    float cloudLight=cloudShadows!=0?cloudTransmission(pos,toLight,overcast,cloudClock,cloudShadowQuality):1.;
    float visibility=sunlight(eyeOffset,geometric)*cloudLight;
    vec3 deep=mix(vec3(.004,.015,.029),vec3(.019,.164,.147),daylight)*mix(1.,mix(.61,1.,visibility),lightVisibility);
    vec3 trans=exp(-vec3(.52,.157,.109)*min(thickness,32.));
    vec3 bed=texture(opaqueScene,behind).rgb;
    if(film==0&&hasDepth!=0&&submerged==0&&top){
        float bedDepth=texture(opaqueDepth,behind).r;
        vec4 hit=inverseVP*vec4(behind*2.-1.,bedDepth*2.-1.,1.);
        vec3 floorPos=hit.xyz/hit.w;
        float sun=bedDepth<1.?sunlight(floorPos-eye,vec3(0.,1.,0.))*cloudLight*lightVisibility*daylight*(1.-stormDark):0.;
        bed+=bed*waterCaustics(floorPos,eye,pos.y,toLight,time,waves,sun);
    }
    vec3 transmission=film!=0?bed*.78:mix(deep,bed,submerged!=0?vec3(1.):trans);
    vec3 R=reflect(-V,N);
    vec3 sky=mix(vec3(.009,.021,.046),mix(vec3(.51,.70,.86),vec3(.08,.29,.60),max(R.y,0.)),daylight);
    sky=mix(sky*skyPigment*(1.-stormDark),fogColor,overcast*.85)+lightning*vec3(.52);
    bool reflectFilm=film==0?waterReflection!=0:puddleReflection!=0;
    vec3 reflected=transmission;
    if(reflectFilm)reflected=submerged!=0?deep:reflectedScene(R,slope,sky);
    float facing=clamp(dot(N,V),0.,1.);
    float fres=.034+.966*pow(1.-facing,4.6);
    if(submerged!=0)fres=mix(1.,fres,smoothstep(.61,.72,facing));
    float glint=pow(max(dot(reflect(-toLight,N),V),0.),148.)*visibility*lightVisibility*(1.-stormDark);
    if(film!=0){fres*=mix(.20,1.,puddleSharpness);glint*=reflectFilm?puddleSharpness:0.;}
    vec3 lit=mix(transmission,reflected,fres)+glint*mix(vec3(.34,.45,.69),vec3(3.3,2.7,1.69),daylight);
    if(lightning>0.){
        vec3 toward;
        float radiance=boltRadiance(pos,geometric,toward);
        float spec=pow(max(0.,dot(reflect(-toward,N),V)),26.);
        lit+=vec3(lightning*radiance*(.18*max(dot(N,toward),0.)+1.7*spec));
    }
    for(int slot=0;slot<11;++slot){
        vec4 source=flames[slot];
        if(source.w<=0.)continue;
        vec3 delta=(source.xyz-eye)-eyeOffset;
        float d2=dot(delta,delta);
        if(d2>=source.w*source.w||d2<.000001)continue;
        float d=sqrt(d2);
        vec3 L=delta/d;
        vec3 surface=dot(geometric,V)<0.?-geometric:geometric;
        if(dot(surface,L)<=0.)continue;
        float direct=directVisibility(pointShadowRay(source,-delta,surface,L,slot));
        float reflection=pow(max(dot(reflect(-L,N),V),0.),42.);
        lit+=flameLight*flameFalloff(d,source.w)*direct*(.025*max(dot(N,L),0.)+(reflectFilm?.62:0.)*reflection);
    }
    lit=mix(lit,vec3(.59,.78,.80)*(.18+.82*daylight)*(1.-.62*stormDark),spray*.66);
    lit+=.16*plasmaRadiance(pos,N,V,5.);
    if(submerged==0)lit=mix(lit,fogColor,max(edge,smoothstep(fogNear,max(fogNear+.1,fogFar),fogDistance)));
    if(film!=0)lit=mix(texture(opaqueScene,uv).rgb,lit,coverage);
    finalColor=vec4(lit,1.);
}
