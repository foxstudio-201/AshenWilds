#version 330
in vec4 fragColor;
in vec3 world;
uniform int volume,readDepth;
uniform vec3 funnel,eye,forward,airTint;
uniform float phase,day,power,flash,grade;
uniform int waterspout;
uniform vec3 fogColor;
uniform vec2 fogRange;
uniform vec2 cameraClip;
float air(float d){return smoothstep(fogRange.x,fogRange.y,d);}
uniform sampler2D terrainDepth;
out vec4 finalColor;
float hash(vec3 p){
    p=fract(p*.1031);p+=dot(p,p.yxz+33.33);
    return fract((p.x+p.y)*p.z);
}
float noise3(vec3 p){
    vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
    return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
               mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+1.),f.x),f.y),f.z);
}
vec4 funnelLight(){
    vec3 origin=eye-funnel,dir=normalize(world-eye);
    float height=40.+4.*grade;
    vec3 boxMin=vec3(-25.,0.,-25.),boxMax=vec3(25.,height,25.);
    bool inside=all(greaterThanEqual(origin,boxMin))&&all(lessThanEqual(origin,boxMax));
    if(gl_FrontFacing==inside)discard;
    vec3 inv=1./(sign(dir+vec3(1e-10))*max(abs(dir),vec3(.00001)));
    vec3 a=(boxMin-origin)*inv,b=(boxMax-origin)*inv,lo=min(a,b),hi=max(a,b);
    float near=max(0.,max(lo.x,max(lo.y,lo.z))),far=min(hi.x,min(hi.y,hi.z));
    if(readDepth!=0){
        float depth=texelFetch(terrainDepth,ivec2(gl_FragCoord.xy),0).r;
        float distance=cameraClip.x*cameraClip.y/(cameraClip.y-depth*(cameraClip.y-cameraClip.x));
        far=min(far,distance/max(dot(dir,forward),.01));
    }
    if(far<=near)discard;
    float stepSize=(far-near)/48.,trans=1.;
    vec3 light=vec3(0.);
    for(int i=0;i<48;++i){
        vec3 p=origin+dir*(near+(float(i)+.5)*stepSize);
        float h=p.y/height;
        float touchdown=smoothstep(.28,.78,power);
        float tip=.77*(1.-touchdown);
        vec2 axis=h*vec2(3.8*sin(phase*.34+4.1*h)+3.8*h,3.2*cos(phase*.27+5.3*h));
        vec2 v=p.xz-axis;float r=length(v),angle=atan(v.y,v.x);
        float u=clamp((h-tip)/max(.1,1.-tip),0.,1.);
        float sea=float(waterspout);
        float width=mix(.55+.43*grade,.66+.10*grade,sea)+u*(1.6+grade*.29)+12.*pow(u,3.8);
        float skirt=(2.6+grade*.72)*touchdown;
        float base=exp(-p.y*mix(.36,.29,sea))*exp(-pow(r/max(skirt,.4),2.))*touchdown;
        float spray=sea*touchdown*exp(-pow((r-.72*skirt)/max(.5,.27*skirt),2.))
                    *exp(-p.y*.40)*(.7+.3*sin(3.*angle-phase*2.+p.y));

        float spin=angle+u*(6.5-.4*grade)-phase*1.65+.75*sin(phase*.54+4.3*u);
        float crown=exp(-pow((h-.89)*9.,2.))*exp(-pow(r/15.,2.));
        if(r>width*1.85+1.2&&base+crown+spray<.015)continue;
        vec3 flow=vec3(vec2(cos(spin),sin(spin))*r*.43,p.y*.27-phase*.82);
        float grain=.59*noise3(flow)+.29*noise3(flow*2.17+2.1)+.12*noise3(flow*4.33);
        float bands=.5+.5*sin(spin*3.0+h*8.+grain*4.);
        float skin=width*(.79+.40*grain+.13*bands);
        float column=(1.-smoothstep(.35*skin,1.35*skin,r))*smoothstep(tip-.035,tip+.055,h);
        float tendril=exp(-pow((r/width-1.08)*4.6,2.))*pow(bands,2.8)*smoothstep(tip,tip+.08,h);
        float density=power*(column*(.32+1.08*grain+.35*bands)+.58*tendril+base*(.25+1.1*grain)+spray+crown*grain*1.35);
        density*=1.-smoothstep(.94,1.,h);
        float alpha=1.-exp(-density*stepSize*.72);
        float rim=clamp(r/max(width,.2),0.,1.);
        float shading=.51+.40*grain+.28*rim*cos(angle-.75)+.18*bands*rim;
        float edge=smoothstep(.53,1.36,r/max(.2,width))*max(0.,cos(angle-.9));
        vec3 cloud=mix(vec3(.014,.020,.034),vec3(.060,.075,.092),day);
        cloud+=vec3(.26,.28,.29)*day*edge*(.38+grain+.25*bands);
        vec3 plume=mix(vec3(.19,.135,.09),vec3(.56,.69,.73),sea)*mix(.24,1.,day);
        vec3 ink=mix(cloud,plume,clamp(base*2.5+sea*column*.28,0.,1.))*shading*airTint+vec3(flash*.75);
        ink+=vec3(.44,.56,.61)*day*spray*(.55+.45*grain);
        ink=mix(ink,fogColor,air(near+(float(i)+.5)*stepSize));
        light+=trans*alpha*ink;trans*=1.-alpha;
        if(trans<.025)break;
    }
    if(trans>.997)discard;
    return vec4(light/(1.-trans),1.-trans);
}
void main(){
    if(volume!=0){finalColor=funnelLight();return;}
    bool arc=fragColor.r>.94&&fragColor.b>.99;
    finalColor=vec4(mix(fragColor.rgb*(arc?6.5:1.),fogColor,air(distance(world,eye))*(arc?.76:1.)),fragColor.a);
}
