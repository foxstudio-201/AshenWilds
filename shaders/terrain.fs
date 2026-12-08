#version 330
#include "minerals.glsl"
in vec3 fragPosition;
in vec3 relativePosition;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec4 tint;
in float aoFactor;
in vec3 voxelRadiance;
flat in int bakedCave;
flat in int lodColumn;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform int worldSurface;
uniform float surfaceRoughness;
uniform float actorRoughness;
flat in int plant;
in float canopyCoverage;
uniform float clipBelow;
uniform int tileAtlas;
uniform float windTime;
uniform float textureDetail;
uniform vec3 seasonTone;
uniform float springBloom;
uniform vec3 lightDir;
uniform float lightVisibility,lunarFill;
uniform float daylight;
uniform float solarElevation;
uniform vec3 emission;
uniform vec3 fireLeft;
uniform vec3 fireRight;
uniform int torchLightCount;
uniform vec4 torchLights[8];
uniform vec4 carriedLight;
uniform sampler2D oreGlowMap,dropGlowMap;
uniform ivec3 oreGlowExtent,dropGlowExtent;
uniform int distantTorchLight;
uniform int travelerSkin;
uniform int playerCutout;
uniform int titleAvatarLighting;
uniform int titleShadowOnly;
uniform vec3 titleLanternDirections[4];
uniform vec3 titleLanternColors[4];
uniform float dorsalCharge;
uniform vec3 viewPos;
uniform vec3 fogColor;
uniform float overcast,lightning,outdoorView,stormDark;
uniform vec3 strikePosition,skyPigment;
uniform int horizontalFog;
uniform float fogNear;
uniform float fogFar;
uniform float terrainReveal;
uniform vec2 cameraFromPlayer;
uniform mat4 lightVP0;
uniform mat4 lightVP1;
uniform sampler2D shadowMap0;
uniform sampler2D shadowMap1;
uniform sampler2D landscapeShadow;
uniform mat4 landscapeVP;
out vec4 finalColor;

#include "shadow.glsl"
#include "terrain_edge.glsl"
#include "cloud_density.glsl"
uniform int cloudShadows;
#include "cutout.glsl"

vec4 glowRecord(sampler2D field,int index){
    int width=textureSize(field,0).x;
    return texelFetch(field,ivec2(index%width,index/width),0);
}
vec3 localMineralGlow(sampler2D field,ivec3 extent,ivec3 cell,float radius,float strength){
    ivec3 bin=cell>>ivec3(1);
    if(extent.x==0||bin.y<extent.y||bin.y>extent.z)return vec3(0.);
    int lo=0,hi=extent.x;
    while(lo<hi){
        int mid=(lo+hi)/2;
        vec4 record=glowRecord(field,mid);
        ivec3 key=ivec3(record.xyz);
        if(all(equal(key,bin))){
            ivec3 part=cell&ivec3(1);
            int mask=1<<(part.x+2*part.y+4*part.z);
            vec3 glow=vec3(0.);
            vec4 sampleValue;
            int cursor=int(record.w);
            do{
                sampleValue=glowRecord(field,cursor++);
                int code=int(abs(sampleValue.w));
                if((code&mask)!=0){
                    vec3 delta=(fragPosition-sampleValue.xyz)/radius;
                    float falloff=max(0.,1.-dot(delta,delta));
                    ivec3 color=(ivec3(code)>>ivec3(8,12,16))&ivec3(15);
                    vec3 hue=vec3(color)/12.;
                    glow=max(glow,hue*hue*falloff*falloff*strength);
                }
            }while(sampleValue.w>0.);
            return glow;
        }
        if(key.x<bin.x||(key.x==bin.x&&(key.y<bin.y||(key.y==bin.y&&key.z<bin.z))))lo=mid+1;
        else hi=mid;
    }
    return vec3(0.);
}

vec3 shadowCoord(mat4 lightVP){
    return (mat3(lightVP)*relativePosition+(lightVP*vec4(viewPos,1.)).xyz)*.5+.5;
}
float shadowAmount(vec3 faceNormal,float distanceToCamera){
    vec3 nearCoord=shadowCoord(lightVP0);
    vec3 margin=min(nearCoord,1.-nearCoord);
    float nearWeight=(1.-smoothstep(8.,12.,distanceToCamera))*
        smoothstep(.006,.045,min(margin.x,min(margin.y,margin.z)));
    if(nearWeight>=1.)return directionalShadow(shadowMap0,lightVP0,nearCoord,faceNormal,pcfRadius);
    vec3 farCoord=shadowCoord(lightVP1);
    float farShadow=landscapeVisibility(shadowMap1,lightVP1,farCoord,landscapeShadow,landscapeVP,shadowCoord(landscapeVP),faceNormal);
    if(nearWeight<=0.)return farShadow;
    return mix(farShadow,directionalShadow(shadowMap0,lightVP0,nearCoord,faceNormal,pcfRadius),nearWeight);
}


vec3 pointLight(vec4 source,vec3 normal,int slot){
    vec3 delta=(source.xyz-viewPos)-relativePosition;
    float d2=dot(delta,delta),facing=dot(normal,delta);
    if(source.w<=0.||d2>=source.w*source.w||facing<=0.)return vec3(0.);
    float d=sqrt(max(.0001,d2));
    vec3 L=delta/d;
    return flameLight*max(dot(normal,L),0.)*flameFalloff(d,source.w)*directVisibility(pointShadowRay(source,-delta,normal,L,slot));
}
vec3 placedTorchLight(vec3 normal,float baked){
    vec3 sum=vec3(0.);
    float nearest=1.;
    for(int i=0;i<torchLightCount;++i){
        sum+=pointLight(torchLights[i],normal,i);
        nearest=min(nearest,distance(torchLights[i].xyz,fragPosition)/torchLights[i].w);
    }
    if(distantTorchLight!=0)sum+=flameLight*baked*smoothstep(.85,1.,nearest);
    return sum;
}

uniform int trackCount;
uniform vec4 trackBounds,trackPose[64],trackShape[64];
vec3 trackNormal(vec3 n,out float depth){
    depth=0.;
    if(trackCount==0||worldSurface==0||tileAtlas==0||n.y<.98||
       any(lessThan(fragPosition.xz,trackBounds.xy))||any(greaterThan(fragPosition.xz,trackBounds.zw)))return n;
    ivec2 tile=ivec2(floor(fragTexCoord*vec2(4.,32.)));int id=tile.y*4+tile.x;
    if(id!=4&&id!=5&&id!=21&&id!=22)return n;
    vec2 slope=vec2(0.);
    for(int i=0;i<trackCount;++i){
        vec4 shape=trackShape[i],pose=trackPose[i];
        if(int(shape.z)!=id||abs(pose.y-fragPosition.y)>.028)continue;
        vec2 delta=fragPosition.xz-pose.xz;
        if(max(abs(delta.x),abs(delta.y))>.5*(shape.x+shape.y))continue;
        vec2 side=vec2(cos(pose.w),sin(pose.w)),along=vec2(side.y,-side.x);
        vec2 uv=.5+vec2(dot(side,delta),dot(along,delta))/max(shape.xy,vec2(.01));
        if(any(lessThan(uv,vec2(0.)))||any(greaterThan(uv,vec2(1.))))continue;
        int stamp=id==5?68:67;
        vec2 atlas=(vec2(stamp%4,stamp/4)+(uv*127.+.5)/128.)/vec2(4.,32.);
        vec3 stampData=textureLod(texture0,atlas,0.).rgb;
        depth=max(depth,stampData.b*shape.w);
        vec2 normal=stampData.rg*2.-1.;
        vec2 s=(side*normal.x+along*normal.y)*shape.w;
        if(dot(s,s)>dot(slope,slope))slope=s;
    }
    return normalize(n+vec3(slope.x,0.,slope.y));
}
vec3 worldAlbedo() {
    if(lodColumn!=0){
        vec2 atlas=vec2(4.,32.);
        vec2 tile=floor(fragTexCoord*atlas);
        vec3 n=normalize(fragNormal);
        vec2 plane;
        if(n.y>.5)plane=fragPosition.xz;
        else if(n.y<-.5)plane=fragPosition.zx;
        else if(n.x>.5)plane=fragPosition.zy;
        else if(n.x<-.5)plane=fragPosition.yz;
        else plane=vec2(n.z>0.?-fragPosition.x:fragPosition.x,fragPosition.y);
        float footprint=max(length(dFdx(plane)),length(dFdy(plane)))*128.;
        float mip=clamp(log2(max(1.,footprint)),0.,7.);
        float margin=.5*exp2(ceil(mip))/128.;
        vec2 local=clamp(fract(vec2(plane.x,-plane.y)),vec2(margin),vec2(1.-margin));
        return textureLod(texture0,(tile+local)/atlas,mip).rgb;
    }
    vec3 pigment=texture(texture0,fragTexCoord).rgb;
    if(worldSurface==0 || textureDetail<=0. || plant!=0) return pigment;
    vec2 texels=fragTexCoord*vec2(textureSize(texture0,0));
    float footprint=max(length(dFdx(texels)),length(dFdy(texels)));
    if(footprint>=2.5)return pigment;
    vec3 neighbours=.25*(textureOffset(texture0,fragTexCoord,ivec2(-1,0)).rgb+
                         textureOffset(texture0,fragTexCoord,ivec2(1,0)).rgb+
                         textureOffset(texture0,fragTexCoord,ivec2(0,-1)).rgb+
                         textureOffset(texture0,fragTexCoord,ivec2(0,1)).rgb);
    float gain=textureDetail*(1.-smoothstep(.8,2.5,footprint));
    return clamp(pigment+gain*clamp(pigment-neighbours,-.12,.12),0.,1.);
}

uniform int insideBody;
in float headMask;
uniform float lodDissolve;
void main() {
    if(lodDissolve!=0.){
        float threshold=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
        if((lodDissolve>0. && threshold<lodDissolve)||(lodDissolve<0. && threshold>=1.+lodDissolve))discard;
    }
    if(canopyCoverage<1. && canopyCoverage<=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715)))))discard;
    vec3 receiverNormal=cross(dFdx(relativePosition),dFdy(relativePosition));
    receiverNormal=dot(receiverNormal,receiverNormal)>1e-18?normalize(receiverNormal):normalize(fragNormal);
    if(playerCutout!=0 && texture(texture0,fragTexCoord).a<.4)discard;
    if(insideBody!=0){
        if(headMask>.48 || (travelerSkin==0 && length(relativePosition)<.16))discard;
    }
    if(fragPosition.y<clipBelow)discard;
    vec4 leaf=vec4(1.);
    if(plant!=0){leaf=cutoutSample(fragTexCoord);if(leaf.a<.40){if(plant!=7)discard;leaf.rgb=mineralTile(fragTexCoord)==62?vec3(.47,.31,.37):vec3(.19,.30,.14);}}
    float distanceToCamera=length(viewPos-fragPosition);
    float fogDistance=horizontalFog!=0?length(relativePosition.xz):distanceToCamera;
    float edge=terrainEdge(terrainReveal,length(relativePosition.xz+cameraFromPlayer));
    if(fogDistance>=fogFar&&(bakedCave==0||outdoorView>=1.)&&
       (tileAtlas==0||!crystalGlass(mineralTile(fragTexCoord)))){
        finalColor=vec4(fogColor,1.);
        return;
    }
    float trackDepth;
    vec3 N = trackNormal(normalize(fragNormal),trackDepth);
    if(plant!=0 && !gl_FrontFacing) N=-N;
    vec3 L = normalize(-lightDir);
    float diffuse = max(dot(N, L), 0.0);
    bool caveFace=bakedCave!=0;
    vec3 dye=colDiffuse.rgb*(caveFace?vec3(1.):tint.rgb);
    if(worldSurface!=0) dye=mix(vec3(1.),dye,.50);
    vec3 albedo=(plant!=0?leaf.rgb:worldAlbedo())*dye;
    if(worldSurface!=0 && tileAtlas!=0 && seasonTone.g>0.){
        ivec2 cell=ivec2(floor(fragTexCoord*vec2(4.,32.)));int id=cell.y*4+cell.x;
        if(id==36){
            float frost=1.-smoothstep(.18,.88,fract(fragTexCoord.y*32.));
            albedo=mix(albedo,vec3(.78,.86,.87),.69*frost);
        }
        bool grass=id==0||id==15;
        if((grass||plant!=0)&&id!=34&&id!=36){
            float green=smoothstep(-.015,.085,albedo.g-max(albedo.r,albedo.b));
            float weight=id==8||id==56?.35:.85;
            if(id==62){
                green=1.;
                weight=.94*(1.-springBloom);
                albedo*=mix(vec3(1.),vec3(1.28,1.02,1.13),springBloom);
            }
            albedo=mix(albedo,vec3(dot(albedo,vec3(.25,.60,.15)))*seasonTone,green*weight);
        }
    }
    // Axis-aligned block faces already carry their exact plane normal.
    // Derivatives are still needed for animated and deformed triangles.
    vec3 axes=abs(fragNormal);
    if(tileAtlas!=0&&plant==0&&max(axes.x,max(axes.y,axes.z))==1.&&dot(axes,vec3(1.))==1.)
        receiverNormal=fragNormal;
    float distCam=length(relativePosition);
    float shadow=shadowsEnabled==0?0.:shadowAmount(receiverNormal,distCam);
    if(shadowsEnabled!=0&&worldSurface!=0&&distCam>560.){
        float horizonRange=smoothstep(560.,3200.,distCam);
        float sunHeight=smoothstep(.02,.32,L.y);
        float leeward=smoothstep(.44,-.10,dot(N,L))*sunHeight;
        float valley=(1.-clamp(aoFactor>.01?aoFactor:1.,.76,1.))*2.6*smoothstep(.04,.68,1.-dot(N,L));
        float ridgeShade=smoothstep(.92,.45,N.y)*smoothstep(.35,-.05,dot(normalize(vec3(N.x,0.,N.z)+vec3(1e-5)),normalize(vec3(L.x,0.,L.z)+vec3(1e-5))))*sunHeight;
        float macroShadow=clamp(.68*leeward+.56*valley+.24*ridgeShade,0.,.82);
        shadow=max(shadow,macroShadow*horizonRange);
    }
    if(titleShadowOnly!=0){
        float strength=smoothstep(.012,.72,shadow);
        if(strength<=.005)discard;
        finalColor=vec4(vec3(strength),1.);
        return;
    }
    vec3 hemi = mix(vec3(.31,.26,.22),vec3(.58,.65,.75), N.y*.5+.5);
    hemi+=vec3(.19,.22,.26)*(.35+.65*max(0.,dot(N,normalize(vec3(-.25,.42,1.)))));
    vec3 key=vec3(1.02,1.07,1.15);
    if(daylight>=0.){
        hemi*=mix(vec3(.049,.077,.145)*mix(.34,1.,lunarFill),vec3(1.08,1.12,1.16),daylight);
        vec3 solar=mix(vec3(1.42,.56,.22),vec3(1.24,1.18,1.05),smoothstep(.04,.56,solarElevation));
        key=mix(vec3(.12,.19,.35),solar,daylight)*(.36+.64*smoothstep(.015,.20,abs(solarElevation)));
    }
    float caveTransmission = caveFace ? clamp(tint.a,.02,1.) : 1.;
    hemi*=mix(vec3(1.),vec3(.67,.73,.8),trackDepth);
    hemi*=mix(vec3(1.),skyPigment,overcast)*(1.-stormDark);
    float cloudLight=cloudShadows!=0?cloudTransmission(fragPosition,L,overcast,windTime,cloudShadowQuality):1.;
    key*=cloudLight*(1.-.84*overcast)*(1.-.75*stormDark)*lightVisibility;
    vec3 light = (hemi*(1.-shadow*.32*lightVisibility) + key*diffuse*directVisibility(shadow))*caveTransmission;
    if(lightning>0.){
        vec3 toward;
        float radiance=boltRadiance(fragPosition,N,toward);
        light+=vec3(lightning*radiance*max(dot(N,toward),0.));
    }
    if(caveFace)light+=tint.r*tint.r*flameLight*.21;
    light+=placedTorchLight(N,caveFace?4.*tint.g*tint.g:0.);
    light+=pointLight(vec4(fireLeft,10.),N,9)+pointLight(vec4(fireRight,10.),N,10);
    light+=pointLight(carriedLight,N,8);
    light+=plasmaRadiance(fragPosition,N,normalize(viewPos-fragPosition),0.);
    light*=clamp(aoFactor>.01?aoFactor:1.,.76,1.);
    if(titleAvatarLighting!=0&&travelerSkin!=0){
        // Keep skin albedo warm while borrowing the moon and lantern colors from the title image.
        vec3 moonDir=normalize(-lightDir);
        float moon=max(dot(N,moonDir),0.);
        float occlusion=clamp(aoFactor>.01?aoFactor:1.,.76,1.);
        vec3 imageLight=vec3(.34,.32,.30)+vec3(.20,.24,.34)*moon;
        for(int i=0;i<4;++i)
            imageLight+=titleLanternColors[i]*max(dot(N,normalize(titleLanternDirections[i])),0.);
        light=imageLight*occlusion;
    }
    if(plant!=0) light+=vec3(.16,.21,.13)*(1.-stormDark)*(daylight<0.?1.:mix(.12,1.,daylight));
    vec3 V = normalize(viewPos-fragPosition);
    vec3 H = normalize(V+L);
    float finish=tileAtlas!=0?0.:1.-(worldSurface!=0?surfaceRoughness:actorRoughness);
    if(titleAvatarLighting!=0&&travelerSkin!=0)finish*=.30;
    float albedoCurve=titleAvatarLighting!=0&&travelerSkin!=0?1.70:1.85;
    vec3 lit=pow(albedo,vec3(albedoCurve))*light;
    if(finish>0.){
        float gloss=pow(max(dot(N,H),0.),28.)*diffuse*(1.-shadow)*lightVisibility*cloudLight;
        float rim=pow(1.-max(0.,dot(V,N)),3.);
        lit+=finish*(vec3(.026,.030,.035)*rim+vec3(.05,.045,.037)*gloss)*(1.-stormDark)*caveTransmission;
    }
    if(travelerSkin!=0)lit/=1.+.9*max(lit.r,max(lit.g,lit.b));
    if(tileAtlas!=0 && fragTexCoord.y>=.15625 && fragTexCoord.y<.1875 && fragTexCoord.x<.25){
        vec2 local=fract(fragTexCoord*vec2(4.,32.));
        if(all(lessThan(abs(local-.5),vec2(.235))))lit+=vec3(2.3,.63,.09)*smoothstep(.3,.8,albedo.r);
    }
    lit+=albedo*voxelRadiance*1.85;
    if(oreGlowExtent.x!=0||dropGlowExtent.x!=0){
        ivec3 cell=ivec3(floor(fragPosition+.012*normalize(fragNormal)));
        lit+=albedo*max(localMineralGlow(oreGlowMap,oreGlowExtent,cell,2.,.14),
                        localMineralGlow(dropGlowMap,dropGlowExtent,cell,.85,.031));
    }
    if(tileAtlas!=0&&ivec2(floor(fragTexCoord*vec2(4.,32.)))==ivec2(1,17)){
        vec2 uv=fract(fragTexCoord*vec2(4.,32.)+vec2(.008,-.024)*windTime);
        vec3 melt=texture(texture0,(vec2(1,17)+clamp(uv,.006,.994))/vec2(4.,32.)).rgb;
        lit=melt*melt*vec3(2.1,1.7,1.1);
    }
    float opacity=1.;
    if(tileAtlas!=0){
        int tile=mineralTile(fragTexCoord);
        if(crystalGlass(tile)){
            opacity=crystalCoverage(N,V);
            float rim=pow(1.-max(0.,dot(V,N)),3.);
            lit+=albedo*(.08+.30*rim)*caveTransmission;
        }
        lit+=mineralFinish(tile,albedo,max(dot(N,H),0.),caveTransmission*(1.-shadow)*lightVisibility*cloudLight);
    }
    lit += emission;
    if(dorsalCharge!=0. && tint.a<.90){
        float strength=abs(dorsalCharge);
        float wave=dorsalCharge<0. ? 1. : smoothstep(tint.a,tint.a+.12,strength);
        float detail=.76+.24*clamp(dot(albedo,vec3(.3,.55,.15))*4.,0.,1.);
        lit+=wave*strength*detail*mix(vec3(.34,.13,1.85),vec3(1.18,1.48,4.8),strength);
    }
    float fog = smoothstep(fogNear, fogFar, fogDistance);
    if(caveFace)fog*=mix(caveTransmission,1.,outdoorView);
    fog=max(fog,edge);
    finalColor = vec4(mix(lit, fogColor, fog),opacity);
}
