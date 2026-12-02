#version 330
in vec3 worldPoint, normal, radial;
in vec2 uv;
out vec4 finalColor;
uniform sampler2D texture0, metalRough;
uniform vec3 starA, starB, eye;
uniform int glowing;
flat in int dustBelt;
const float pi=3.14159265;
vec3 sunlight(vec3 source,vec3 power,vec3 base,vec3 n,vec3 v,float rough,float metal){
    vec3 delta=source-worldPoint;
    float distance2=max(dot(delta,delta),.01);
    vec3 l=delta*inversesqrt(distance2), h=normalize(v+l);
    float nl=max(dot(n,l),0.), nv=max(dot(n,v),.001);
    float nh=max(dot(n,h),0.), vh=max(dot(v,h),0.);
    float a2=pow(max(.12,rough),4.), d=nh*nh*(a2-1.)+1.;
    float distribution=a2/(pi*d*d);
    float k=(rough+1.)*(rough+1.)*.125;
    float geometry=(nl/(nl*(1.-k)+k))*(nv/(nv*(1.-k)+k));
    vec3 f0=mix(vec3(.04),base,metal), fresnel=f0+(1.-f0)*pow(1.-vh,5.);
    vec3 diffuse=(1.-fresnel)*(1.-metal)*base/pi;
    return power*(diffuse+distribution*geometry*fresnel/max(.004,4.*nv*nl))*nl/(1.+.004*distance2);
}
void main(){
    vec3 texel=texture(texture0,uv).rgb;
    vec3 viewDir=normalize(eye-worldPoint);
    if(glowing!=0){
        float limb=pow(1.-abs(dot(normalize(radial),viewDir)),2.);
        vec3 rim=glowing==1?vec3(1.,.61,.24):vec3(.60,.82,1.);
        finalColor=vec4(min(vec3(1.),texel*(.93+.07*(1.-limb))+rim*(.18+.18*limb)),1.);
        return;
    }
    vec3 base=pow(texel,vec3(2.2)), packedMap=texture(metalRough,uv).rgb;
    vec3 n=dustBelt!=0?normalize(gl_FrontFacing?normal:-normal):normalize(mix(radial,normal,.23));
    vec3 color=base*vec3(.17,.20,.28);
    color+=sunlight(starA,vec3(4.5,3.6,2.65),base,n,viewDir,packedMap.g,packedMap.b);
    color+=sunlight(starB,vec3(1.95,2.7,3.6),base,n,viewDir,packedMap.g,packedMap.b);
    finalColor=vec4(pow(color/(1.+color*.50),vec3(1./2.2)),1.);
}
