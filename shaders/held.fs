#version 330
in vec2 uv;
in vec3 normal,worldPosition;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform float daylight;
uniform int tileAtlas;
#include "minerals.glsl"
uniform vec3 key;
uniform vec3 medium;
uniform mat4 cameraToWorld;
#include "shadow.glsl"
uniform float flash,stormDark;
out vec4 finalColor;
void main(){
    vec4 pigment=texture(texture0,uv)*colDiffuse;
    if(pigment.a<.40)discard;
    vec3 n=normalize(normal);
    vec3 fill=mix(vec3(.35,.43,.60)*mix(.45,1.,min(1.,length(key))),vec3(.76,.80,.84),daylight);
    vec3 direct=mix(vec3(.22,.30,.44),vec3(.42,.38,.31),daylight);
    vec3 lit=pigment.rgb*medium*(1.-stormDark)*(fill*(.86+.14*n.y)+direct*max(dot(n,key),0.));
    float pulse=0.;
    float opacity=1.;
    if(tileAtlas!=0){
        int tile=mineralTile(uv);
        vec3 v=vec3(0.,0.,1.);
        if(crystalGlass(tile))opacity=crystalCoverage(n,v);
        lit+=mineralFinish(tile,pigment.rgb,max(dot(n,normalize(v+key)),0.),.7*length(key));
    }
    if(plasmaLights[0].w>0.){
        vec3 worldNormal=normalize(mat3(cameraToWorld)*n);
        vec3 energy=plasmaRadiance(worldPosition,worldNormal,vec3(0.),0.);
        lit+=(1.-lit)*(1.-exp(-energy*pigment.rgb*medium));
    }
    if(flash>0.){
        vec3 toward,worldNormal=normalize(mat3(cameraToWorld)*n);
        float radiance=boltRadiance(worldPosition,worldNormal,toward);
        pulse=flash*radiance*max(dot(worldNormal,toward),0.);
    }
    finalColor=vec4(lit+(1.-lit)*(1.-exp(-pulse*pigment.rgb*medium)),opacity);
}
