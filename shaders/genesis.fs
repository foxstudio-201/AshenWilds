#version 330
uniform vec2 resolution;
uniform float time;
uniform float flash;
uniform float remnant;
uniform float horizon;
uniform float soul;
out vec4 finalColor;
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float noise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);}
float fb(vec2 p){return .51*noise(p)+.26*noise(p*2.07+6.)+.14*noise(p*4.13)+.09*noise(p*9.1);}
float stars(vec2 p,float scale,float limit){p*=scale;vec2 c=floor(p),fp=fract(p)-vec2(hash(c+5.),hash(c+19.));return step(limit,hash(c))*exp(-dot(fp,fp)*155.)*(.68+.32*sin(time*1.4+hash(c)*31.));}
void main(){vec2 p=(gl_FragCoord.xy-.5*resolution)/resolution.y;
vec2 destination=vec2(.093,-.048);
p=mix(p,destination+p*.10,smoothstep(.32,.99,soul));
vec2 skyPosition=p;
float lens=horizon*.0042/(dot(p,p)+.008);
p+=normalize(p+vec2(.00001))*lens*.08;
float g=fb(p*4.+vec2(.6,3.));float band=exp(-abs(p.y-.46*p.x-.12-(g-.5)*.38)*7.);
float cloud=fb(p*11.+g*2.);float lane=1.-.78*exp(-abs(p.y-.46*p.x-.11-(g-.5)*.3)*45.);
vec3 c=vec3(.014,.022,.052)+band*lane*(.16+cloud*cloud*1.7)*mix(vec3(.17,.23,.43),vec3(.56,.34,.35),g);
c+=vec3(.79,.86,1.)*(stars(p,178.,.79)+stars(p+8.,67.,.86)*1.4)+vec3(.93,.67,.46)*stars(p+3.,39.,.95);
float fine=fb(p*48.+cloud*4.);
c+=band*lane*fine*cloud*mix(vec3(.055,.14,.21),vec3(.24,.11,.16),g);
c+=band*vec3(.72,.77,.98)*stars(p-9.,251.,.70)*.45;
vec2 q=(p+2.7)*17.,id=floor(q),delta=fract(q)-(.2+.6*vec2(hash(id+7.),hash(id+2.)));
float r=length(delta);
float rays=exp(-min(abs(delta.x),abs(delta.y))*90.-r*13.);
c+=step(.96,hash(id+3.))*mix(vec3(.64,.79,1.),vec3(1.,.72,.47),hash(id))*(exp(-r*22.)+.34*rays);
p=skyPosition;float d=length(p);c+=flash*(vec3(1.,.62,.22)*exp(-d*3.6)+vec3(1.,.94,.8)*exp(-d*19.));
float angle=atan(p.y,p.x);float travel=time-3.8;
vec2 dust=vec2(d*8.-travel*.14,cos(angle*2.+d*5.-travel*.13))+g*.8;
float gas=fb(dust*2.)*.75+.25*fb(dust*4.+7.);
float ring=exp(-abs(d-.24-.065*sin(2.*angle+travel*.12)-.11*(gas-.5))*13.);
c+=remnant*(ring*gas*mix(vec3(.49,.19,.09),vec3(.19,.25,.45),g)+vec3(.48,.27,.13)*exp(-d*9.)*(.6+.4*gas));
vec2 disk=mat2(.984,.178,-.178,.984)*p;
float torus=length(vec2(disk.x,disk.y*4.7));
float streak=.64+.36*sin(torus*294.-time*5.+sin(angle*3.)+fb(disk*45.)*7.);
vec3 plasma=mix(vec3(.79,.21,.06),vec3(1.,.86,.59),exp(-abs(torus-.093)*28.));
c+=horizon*plasma*streak*(1.75*exp(-abs(torus-.105)*49.)+.26*exp(-abs(torus-.13)*15.));
float arc=length(vec2(disk.x,(abs(disk.y)+.022)*1.36));
float ribbon=exp(-abs(arc-.085)*190.)*(.49+.51*smoothstep(.0,.04,disk.y));
c+=horizon*ribbon*mix(vec3(.84,.27,.085),vec3(1.,.82,.50),streak);
float blastAge=max(0.,time-3.8);
float shock=length(p*vec2(1.,1.14))-.34*blastAge;
float filaments=fb(vec2(angle*5.4+sin(angle*7.),d*17.-blastAge*2.));
c+=remnant*exp(-abs(shock+.041*(filaments-.5))*(40.+blastAge*8.))*exp(-blastAge*1.10)
   *mix(vec3(.71,.25,.12),vec3(1.,.83,.55),filaments)*1.8;
c=mix(c,vec3(.004,.003,.011),horizon*(1.-smoothstep(.052,.055,d)));
c+=horizon*vec3(1.,.67,.32)*exp(-abs(d-.056)*400.)*(.65+.35*cos(angle));
float flight=smoothstep(.27,.94,soul);
vec2 star=p-destination;
float ds=length(star),spread=.009+.23*pow(flight,4.);
c+=smoothstep(.01,.23,soul)*vec3(1.,.85,.57)*(exp(-ds/spread)*2.+exp(-ds/(spread*4.))*.31+
    exp(-min(abs(star.x),abs(star.y))/(.00085+spread*.027))*exp(-ds/(spread*5.))*.7);
finalColor=vec4(c,1.);}
