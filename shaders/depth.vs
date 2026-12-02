#version 330
in vec3 vertexPosition;
in vec4 vertexTangent;
in vec4 vertexColor;
in vec2 vertexTexCoord;
out vec2 leafUV;
uniform mat4 mvp;
uniform int foliage;
uniform int tileAtlas;
flat out int plant;
uniform float windTime,stormWind;
layout(location=8) in mat4 plantTransform;
uniform int instancedPlants;
uniform vec3 canopyEye;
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
    leafUV=vertexTexCoord;
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    plant=tileAtlas!=0 ? (id==7||id==8||id==56||id==59||id==62?1:id>=9&&id<=11?id-7:id==23?5:id==24?6:id>=26&&id<=36?2:0) : foliage;
    vec2 localUV=tileAtlas!=0?fract(vertexTexCoord*vec2(4.,32.)):vertexTexCoord;
    vec3 p=instancedPlants!=0?(plantTransform*vec4(vertexPosition,1.)).xyz:vertexPosition;
    bool proxy=plant==1 && vertexTangent.w < -1.;
    if(proxy){
        float tag=-vertexTangent.w;
        bool core=tag>32.;
        float radius=core?tag-32.:tag;
        vec3 delta=canopyEye-vertexTangent.xyz;
        if((dot(delta,delta)<radius*radius)!=core){gl_Position=vec4(2.,2.,2.,1.);return;}
    }else if(plant!=0)p=windPosition(p,localUV,plant);
    gl_Position=mvp*vec4(p,1.);
}
