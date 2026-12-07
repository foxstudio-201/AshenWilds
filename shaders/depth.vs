#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexTangent;
in vec4 vertexColor;
in vec2 vertexTexCoord;
out vec2 leafUV;
uniform mat4 mvp;
uniform int foliage;
uniform int tileAtlas;
flat out int plant;
out float canopyCoverage;
uniform float windTime,stormWind;
layout(location=8) in mat4 plantTransform;
uniform int instancedPlants;
uniform vec4 canopyLod;
uniform vec3 traveler;
uniform vec2 flowOrigin;
uniform sampler2D flowMap;
#include "plant_wind.glsl"
void main() {
    leafUV=vertexTexCoord;
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    plant=tileAtlas!=0 ? (id==7||id==8||id==56||id==59||id==62?1:id>=9&&id<=11?id-7:id==23?5:id==24?6:id>=26&&id<=36?2:0) : foliage;
    vec2 localUV=tileAtlas!=0?fract(vertexTexCoord*vec2(4.,32.)):vertexTexCoord;
    vec3 p=instancedPlants!=0?(plantTransform*vec4(vertexPosition,1.)).xyz:vertexPosition;
    vec3 unusedNormal=instancedPlants!=0?normalize(mat3(plantTransform)*vertexNormal):vertexNormal;
    canopyCoverage=1.;
    if(vertexTangent.w==-6.)plant=0;
    bool proxy=plant==1 && vertexTangent.w < -1.;
    if(proxy){
        bool core=vertexTangent.w==-3.;
        float d=distance(vertexTangent.xyz,canopyLod.xyz);
        float band=max(1.,min(18.,canopyLod.w*.25));
        float detail=canopyLod.w>0.?1.-smoothstep(canopyLod.w-band,canopyLod.w,d):0.;
        if(vertexTangent.w!=-4.)canopyCoverage=core?smoothstep(0.,.5,detail):1.-smoothstep(.15,1.,detail);
        if(canopyCoverage<=0.){gl_Position=vec4(2.,2.,2.,1.);return;}
        plant=7;
    }else if(plant!=0)p=windPosition(p,localUV,plant,unusedNormal);
    gl_Position=mvp*vec4(p,1.);
}
