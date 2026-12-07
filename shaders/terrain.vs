#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexTangent;
out vec4 tint;
out float aoFactor;
out vec3 voxelRadiance;
flat out int bakedCave;
flat out int lodColumn;
layout(location=12) in float headWeight;
out float headMask;
uniform mat4 mvp;
#include "perspective_depth.glsl"
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPosition;
out vec3 relativePosition;
uniform vec3 viewPos;
out vec2 fragTexCoord;
out vec3 fragNormal;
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
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    plant=tileAtlas!=0 ? (id==7||id==8||id==56||id==59||id==62?1:id>=9&&id<=11?id-7:id==23?5:id==24?6:id>=26&&id<=36?2:0) : foliage;
    vec2 localUV=tileAtlas!=0?fract(vertexTexCoord*vec2(4.,32.)):vertexTexCoord;
    vec3 pos=instancedPlants!=0?(plantTransform*vec4(vertexPosition,1.)).xyz:vertexPosition;
    vec3 normal=normalize(instancedPlants!=0?mat3(plantTransform)*vertexNormal:(matNormal*vec4(vertexNormal,0.)).xyz);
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
    }else if(plant!=0)pos=windPosition(pos,localUV,plant,normal);
    tint = vertexColor;
    if(instancedPlants!=0 && (plant!=0||id==0||id==15))tint.rgb*=vec3(plantTransform[0][3],plantTransform[1][3],plantTransform[2][3]);
    lodColumn=vertexTangent.w==-6.?1:0;
    aoFactor=lodColumn!=0?1.-vertexTangent.x:(proxy||vertexTangent.w==-.5?1.:vertexTangent.w);
    bakedCave=tileAtlas!=0&&vertexTangent.x>.99&&vertexTangent.w>.70?1:0;
    voxelRadiance=tileAtlas!=0&&vertexTangent.w>.70?vec3(
        bakedCave!=0?max(0.,vertexTangent.x-1.):max(0.,-vertexTangent.x),
        vertexTangent.yz):vec3(0.);
    headMask = headWeight;
    vec4 world = instancedPlants!=0?vec4(pos,1.):matModel*vec4(pos, 1.0);
    fragPosition = world.xyz;
    // Keep sub-pixel differences on nearby triangles even thousands of blocks from spawn.
    relativePosition = instancedPlants!=0 ? pos-viewPos : mat3(matModel)*pos+(matModel[3].xyz-viewPos);
    fragTexCoord = vertexTexCoord;
    fragNormal = normal;
    gl_Position = stableDepth(mvp*vec4(pos, 1.0));
}
