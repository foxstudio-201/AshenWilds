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
uniform float windTime,stormWind;
layout(location=8) in mat4 plantTransform;
uniform int instancedPlants;
uniform int detailedCanopy;
uniform vec3 traveler;
uniform vec2 flowOrigin;
uniform sampler2D flowMap;
vec3 windPosition(vec3 p,vec2 uv,int species){
    float tip=tileAtlas!=0?vertexColor.a:clamp(1.-uv.y,0.,1.);
    if(instancedPlants!=0 && species!=1){
        vec2 away=p.xz-traveler.xz;float range=length(away);
        float press=(1.-smoothstep(.12,.85,range))*(1.-smoothstep(.9,1.65,abs(p.y-traveler.y)));
        p.xz+=away/max(.09,range)*press*tip*.51;p.y-=.29*press*tip;
        if(species>=5){
            vec2 cell=(floor(p.xz)-flowOrigin+.5)/35.;
            vec2 current=all(greaterThan(cell,vec2(0)))&&all(lessThan(cell,vec2(1)))?(textureLod(flowMap,cell,0.).rg*255.-128.)/28.:vec2(0);
            p.xz+=(clamp(current,vec2(-3),vec2(3))*.14+vec2(sin(p.z*.82+windTime*1.9),cos(p.x*.7+windTime*1.57))*.06)*tip*tip;
            return p;
        }
    }
    float front=dot(p.xz,vec2(.43,.29));
    float gust=(sin(front-windTime*1.55)+.34*sin(front*.52-windTime*.73))*(1.+.95*stormWind)+stormWind*(.50+.31*sin(front*1.4-windTime*3.9));
    if(species==1){
        float flutter=sin(p.y*3.8+p.z*1.9+windTime*3.8);
        return p+vec3(.074*gust+.026*flutter,.021*flutter,.037*gust)*(.14+.86*tip);
    }
    if(species==2)return p+vec3(.15*gust+.038*sin(2.4*front-windTime*3.1),-.018*abs(gust),.062*gust)*tip*tip;
    if(species==3)return p+vec3(.058*(1.+stormWind)*sin(front*.65-windTime*1.13)+.034*stormWind,-.008*abs(gust),.027*gust)*tip*tip;
    return p+vec3(.084*gust,.017*sin(front-windTime*2.),.036*gust)*tip*tip;
}
void main() {
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    plant=tileAtlas!=0 ? (id==7||id==8||id==56||id==59||id==62?1:id>=9&&id<=11?id-7:id==23?5:id==24?6:id>=26&&id<=36?2:0) : foliage;
    vec2 localUV=tileAtlas!=0?fract(vertexTexCoord*vec2(4.,32.)):vertexTexCoord;
    vec3 pos=instancedPlants!=0?(plantTransform*vec4(vertexPosition,1.)).xyz:vertexPosition;
    bool proxy=plant==1 && vertexTangent.w < -1.;
    if(proxy){
        bool core=vertexTangent.w==-3.;
        if((detailedCanopy!=0)!=core){gl_Position=vec4(2.,2.,2.,1.);return;}
    }else if(plant!=0)pos=windPosition(pos,localUV,plant);
    tint = vertexColor;
    if(instancedPlants!=0 && (plant!=0||id==0||id==15))tint.rgb*=vec3(plantTransform[0][3],plantTransform[1][3],plantTransform[2][3]);
    aoFactor=proxy?1.:vertexTangent.w;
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
    fragNormal = normalize(instancedPlants!=0?mat3(plantTransform)*vertexNormal:(matNormal*vec4(vertexNormal, 0.0)).xyz);
    gl_Position = stableDepth(mvp*vec4(pos, 1.0));
}
