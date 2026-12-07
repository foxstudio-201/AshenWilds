#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 resolution;
uniform float time;
uniform float soul;
out vec4 finalColor;
vec2 flight(float t){
    return vec2(.50+.16*sin(t*7.9-.8)+.045*sin(t*17.3),mix(.15,.82,t));
}
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
void main(){
    vec2 uv=fragTexCoord;
    float aspect=resolution.x/resolution.y;
    vec2 metric=vec2(aspect,1.);
    float panelHeight=min(1.,(941./1672.)/aspect);
    vec2 photo=vec2(uv.x,uv.y*panelHeight+smoothstep(0.,1.,soul)*(1.-panelHeight));
    vec3 base=texture(texture0,photo).rgb;
    vec2 pos=flight(soul),q=(uv-pos)*metric;
    vec2 vel=(flight(min(1.,soul+.01))-flight(max(0.,soul-.01)))*metric;
    vec2 back=-normalize(vel+vec2(0.,1e-4));
    float d=length(q),r=.044;

    float metal=smoothstep(.015,.27,base.r-base.b*.86)*smoothstep(.12,.64,base.r);
    float light=exp(-d*6.);
    float sparkle=step(.985,hash(floor(photo*vec2(941.,1672.)*.5)+floor(time*9.)));
    vec3 gold=vec3(1.,.74,.30);
    vec3 col=base*(.70+.22*light);
    col+=gold*metal*(.18+.12*sin(time*1.7+photo.y*20.));
    col+=gold*metal*light*(.9+2.2*exp(-38.*abs(d-.11+.02*sin(time*3.))));
    col+=vec3(1.,.9,.6)*metal*sparkle*(.4+3.*light);
    vec2 g=vec2(dFdx(base.r),dFdy(base.r));
    col+=gold*metal*pow(max(0.,dot(normalize(g+1e-5),normalize(-q+1e-5))),6.)*light*1.4;

    for(int i=1;i<=48;++i){
        float f=float(i)/48.,t=max(0.,soul-.24*f);
        vec2 v=(uv-flight(t))*metric;
        float a=float(i)*2.39996;
        v-=vec2(sin(a+time*2.),cos(a*1.3+time))*.05*f;
        col+=vec3(.15,.62,1.)*(1.-f)*(.06*exp(-length(v)*95.)+.25*exp(-length(v*vec2(2.,.55))*340.));
    }
    float along=dot(q,back);vec2 side=vec2(-back.y,back.x);
    if(along>0.){
        for(int i=0;i<9;++i){
            float fi=float(i);
            float spread=(fi-4.)*.055+.02*sin(time*3.+fi*1.7);
            float across=dot(q,side)-along*spread;
            float len=.25+.18*hash(vec2(fi,floor(time*4.)));
            float flick=.6+.4*sin(time*11.+fi*2.3);
            col+=vec3(.35,.78,1.)*flick*exp(-abs(across)*(260./(1.+along*9.)))*exp(-along/len)*.22;
        }
        col+=vec3(.10,.45,.95)*exp(-abs(dot(q,side))*60./(1.+along*4.))*exp(-along*5.)*.35;
    }
    col+=vec3(.12,.60,1.)*.6*exp(-d*30.);
    for(int i=0;i<4;++i){
        float a=.6+float(i)*.8+time*.4,c=cos(a),s=sin(a);
        vec2 v=mat2(c,-s,s,c)*q;
        v.y*=2.6;
        col+=vec3(.20,.83,1.)*exp(-650.*abs(length(v)-r*(1.25+.12*float(i))))*
             (.15+.85*pow(.5+.5*cos(atan(v.y,v.x)-time*2.6-float(i)*1.4),6.));
    }
    if(d<r){
        vec2 xy=q/r;vec3 normal=vec3(xy,sqrt(max(0.,1.-dot(xy,xy))));
        vec3 glass=texture(texture0,photo-xy*.02*normal.z).rgb*.38+vec3(.010,.045,.12);
        glass+=vec3(.10,.55,.95)*pow(1.-normal.z,2.6);
        glass+=vec3(.6,.88,1.)*pow(max(dot(normal,normalize(vec3(-.45,-.54,.72))),0.),40.);
        float swirl=sin(atan(xy.y,xy.x)*3.+length(xy)*9.-time*2.);
        glass+=vec3(.05,.25,.55)*(.5+.5*swirl)*(1.-normal.z)*.5;
        col=mix(col,glass,.78);
    }
    vec2 star=q/r;
    float spin=time*.6,cs=cos(spin),sn=sin(spin);
    vec2 sr=mat2(cs,-sn,sn,cs)*star;
    float ray=exp(-abs(star.x)*24.-abs(star.y)*3.6)+exp(-abs(star.y)*24.-abs(star.x)*4.)
             +.45*(exp(-abs(sr.x+sr.y)*20.-abs(sr.x-sr.y)*6.)+exp(-abs(sr.x-sr.y)*20.-abs(sr.x+sr.y)*6.));
    float pulse=.85+.15*sin(time*5.);
    col+=vec3(.78,.95,1.)*pulse*(2.2*exp(-length(star)*7.)+.9*ray);
    col*=1.-.35*smoothstep(.45,1.1,length((uv-.5)*metric));
    finalColor=vec4(col,1.);
}
