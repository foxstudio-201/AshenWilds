#version 330
uniform vec2 resolution;
uniform float time, explosionAge, hole, galaxy, systemView, skySeed;
uniform vec3 forward,right,up;
out vec4 finalColor;

mat2 turn(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
float hash(vec2 p){
    vec3 h=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yzx+33.33);
    return fract((h.x+h.y)*h.z);
}
float noise(vec2 p){
    vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
float fb(vec2 p){
    float a=.52,s=0.;
    for(int i=0;i<5;++i){s+=a*noise(p);p=turn(.56)*p*2.04+7.1;a*=.5;}
    return s;
}
vec3 sparks(vec2 p,float scale,float chance){
    vec2 q=p*scale,id=floor(q);float h=hash(id);
    vec2 d=fract(q)-(.16+.68*vec2(hash(id+19.),hash(id+71.)));
    float sigma=max(.041,min(.28,scale/resolution.y*.55));
    float core=exp(-dot(d,d)/(sigma*sigma));
    float glint=exp(-min(abs(d.x),abs(d.y))*70.-length(d)*11.);
    return step(chance,h)*(core+.3*glint)*mix(vec3(.52,.74,1.),vec3(1.,.78,.52),hash(id+5.));
}
vec3 stars(vec2 p){
    p+=skySeed;
    float n=fb(p*4.);
    float lane=exp(-abs(p.y+.34*p.x-.17+(n-.5)*.34)*8.);
    return vec3(.009,.014,.034)+vec3(.094,.105,.22)*lane*(.15+1.7*fb(p*13.+n))+
        sparks(p,46.,.87)*.93+sparks(p+4.,117.,.74)*.80+sparks(p-5.,197.,.84)*.38;
}
vec3 spiral(vec2 p,float clock){
    vec2 q=turn(-.29)*p;q.y/= .53;
    float r=length(q),a=atan(q.y,q.x);
    vec2 grain=q*19.+vec2(.17*clock,0);
    float f=fb(grain),dust=fb(q*69.+f*3.);
    float phase=a-3.65*log(1.+r*8.)-clock*.075;
    float arm=.5+.5*cos(2.*phase+1.1*(f-.5));
    float lace=pow(arm,3.)+.22*pow(.5+.5*cos(4.*phase+.8),6.);
    float disc=exp(-3.9*r)*(1.-smoothstep(.18,.88,r));
    vec3 gas=mix(vec3(.21,.23,.53),vec3(.43,.72,.87),dust);
    gas=mix(gas,vec3(.96,.65,.40),exp(-r*7.));
    vec3 lit=gas*disc*(.13+lace*(.40+2.6*f*f))*mix(.33,1.35,dust);
    lit+=vec3(.9,.51,.28)*exp(-r*10.)*.70+vec3(1.,.87,.68)*exp(-r*34.)*1.9;
    lit+=disc*lace*(sparks(q,156.,.48)+sparks(q+11.,275.,.6))*(.5+2.*dust);
    return lit;
}
void main(){
    vec2 p=(gl_FragCoord.xy-.5*resolution)/resolution.y;
    if(systemView>.5){
        vec3 ray=normalize(forward+.72794*(p.x*right+p.y*up));
        vec2 skyUV=vec2(atan(ray.x,-ray.z),asin(ray.y));
        vec3 sky=stars(skyUV*1.18+vec2(.24,.57))*.67+spiral(skyUV*2.9+vec2(.73,1.56),time)*.19;
        finalColor=vec4(1.-exp(-sky*1.26),1.);return;
    }
    vec2 center=vec2(.018,.037);
    vec2 local=p-center;
    float radius=length(local),r=max(.0001,radius);
    vec2 dir=local/r;
    float a=atan(local.y,local.x);
    float radiusBH=.095*hole;
    float lens=radiusBH*radiusBH*1.7/max(r,.014);
    vec2 bent=center+turn(-hole*.11*exp(-r*4.))*dir*(r-lens);
    vec3 c=stars(bent+vec2(time*.001,0));
    float age=max(0.,explosionAge),shock=.018+.36*age;
    vec2 ejecta=bent-center;
    float er=length(ejecta);
    vec2 jet=turn(.62)*ejecta;
    float turb=fb(ejecta*16./(.32+age*.45)+vec2(.2*age,-age*.16));
    float shell=exp(-abs(er-shock*(.89+.17*turb)) / (.013+.025*age));
    float wisps=fb(ejecta*40./(.45+age)+turb*3.);
    float start=smoothstep(-.65,0.,explosionAge);
    float light=start*exp(-1.4*age);
    c+=start*exp(-age*.50)*(shell*mix(vec3(.33,.54,1.),vec3(1.,.41,.15),turb)*(.65+2.7*wisps)
       +mix(vec3(.53,.13,.22),vec3(1.,.55,.25),turb)*exp(-er/(.08+age*.21))*wisps*2.);
    c+=vec3(1.,.80,.51)*light*(3.8*exp(-er*15.)+.72*exp(-abs(jet.y)*130.-abs(jet.x)*3.));
    float core=(1.-smoothstep(-.2,.9,explosionAge))*exp(-er*105.)*4.;
    c+=vec3(1.,.95,.78)*core;
    if(hole>.001){
        vec2 q=turn(.16)*local/max(hole,.002);
        float d=length(q);
        float orbit=length(vec2(q.x,q.y*5.1));
        float theta=atan(q.y*5.1,q.x);
        float stream=fb(vec2(orbit*74.-time*.75,cos(theta)*3.+sin(theta)*2.));
        float lines=.45+.55*noise(vec2(orbit*390.-time*.8,theta*2.));
        float disk=exp(-abs(orbit-.164)*23.)*smoothstep(.101,.123,orbit);
        vec3 plasma=mix(vec3(.70,.16,.036),vec3(1.,.84,.52),stream*.6+.4*exp(-abs(orbit-.13)*13.));
        vec2 arc=q;arc.y=(arc.y-.010)*1.42;
        float arch=exp(-abs(length(arc)-.118)*148.)*smoothstep(-.015,.052,q.y);
        c+=hole*plasma*(1.6*arch+.48*exp(-abs(d-.106)*51.));
        c=mix(c,vec3(.003,.002,.009),hole*(1.-smoothstep(.091,.096,d)));
        float front=1.-smoothstep(-.015,.016,q.y);
        float beam=.94-.29*cos(theta);
        c+=hole*plasma*(beam*disk*lines*(.55+1.9*stream)*mix(.15,1.,front)+(1.+.35*cos(a))*exp(-abs(d-.096)*640.));
    }
    if(galaxy>.001)c+=galaxy*spiral(local*(1.48-.47*galaxy),time);
    c*=1.-.19*smoothstep(.40,1.16,length(p));
    finalColor=vec4(1.-exp(-max(c,vec3(0.))*1.26),1.);
}
