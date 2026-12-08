#version 330
in vec3 rayDirection;
uniform float time;
uniform vec3 lunarDir;
uniform vec3 sunDir;
uniform float daylight;
uniform vec3 skyPigment;
uniform float overcast,lightning;
uniform vec4 cloudBanks;
uniform int mirrorClouds;
uniform sampler2D texture0;
uniform vec3 mirrorEye;
#include "cloud.glsl"
out vec4 finalColor;
float hash21(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7)))*43758.5453); }
float noise(vec2 p) {
    vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
    return mix(mix(hash21(i),hash21(i+vec2(1,0)),f.x),mix(hash21(i+vec2(0,1)),hash21(i+vec2(1,1)),f.x),f.y);
}
float fbm(vec2 p) {
    float v=0.0, a=0.55;
    for(int i=0;i<5;i++){v+=noise(p)*a;p=p*2.03+vec2(13.4,7.1);a*=0.5;}
    return v;
}
float cloudField(vec2 p){
    return texture(texture0,p/32.).r*1.065625;
}
// Octahedral projection gives stable star coordinates in every viewing direction.
vec2 starCoords(vec3 n) {
    n/=abs(n.x)+abs(n.y)+abs(n.z);
    return n.y>=0.?n.xz:(1.-abs(n.zx))*sign(n.xz);
}
vec3 constellations(vec2 p,float scale,float threshold) {
    vec2 q=p*scale,cell=floor(q);
    float h=hash21(cell+19.);
    vec2 center=.18+.64*vec2(hash21(cell+.12),hash21(cell+.72));
    float dist=length(fract(q)-center);
    float aa=clamp(length(fwidth(q))*.44,.04,.28);
    float radius=mix(.045,.135,h);
    float core=1.-smoothstep(max(0.,radius-aa),radius+aa,dist);
    float halo=.18*exp(-dist*9.)*smoothstep(.95,1.,h);
    vec3 colour=mix(vec3(.58,.74,1.),vec3(1.,.82,.62),hash21(cell+2.));
    return step(threshold,h)*colour*(core+halo)*(.88+.12*sin(time*.65+80.*h));
}
#include "orbit.glsl"
void main() {
    vec3 d=normalize(rayDirection);
    if(orbitalView.y>=1.){finalColor=vec4(orbitView(d,vec3(0.)),1.);return;}
    vec3 sky=vec3(0.);
    vec2 p=vec2(0.);
    float density=.5;
    if(daylight<0.){
        float altitude = max(d.y, 0.0);
        vec3 horizon = vec3(.51,.39,.31);
        sky = mix(horizon, vec3(.031,.079,.115), 1.0-exp(-altitude*5.5));
        vec2 angles=vec2(atan(d.x,-d.z),asin(clamp(d.y,-1.,1.)));
        angles=(floor(angles*250.)+.5)/250.;
        vec3 pixelDir=vec3(sin(angles.x)*cos(angles.y),sin(angles.y),-cos(angles.x)*cos(angles.y));
        p = pixelDir.xz / max(.20, pixelDir.y + .31);
        p = p*vec2(1.7,1.9) + vec2(time*.008,-time*.003);
        density = cloudField(p + cloudField(p*.56)*1.7);
        float clouds = float(cloudMode==1)*floor(smoothstep(.33,.71,density)*12.+.5)/12.;
        vec3 cloudColor = mix(vec3(.35,.29,.26),vec3(.063,.094,.128),smoothstep(.28,.72,density));
        sky = mix(sky,cloudColor, clouds*.77*smoothstep(-.02,.17,d.y));
        float dist = length(d-lunarDir);
        float disk = 1.0-step(.044,length(pixelDir-lunarDir));
        float cut = smoothstep(.037,.039,length(pixelDir-normalize(lunarDir+vec3(.019,.011,0))));
        sky += vec3(.45,.30,.18)*exp(-dist*12.) + vec3(.75,.62,.42)*disk*(.24+.76*cut)*(1.-.60*clouds);
        vec2 starGrid = d.xy*390.0;
        float stars = step(.996,hash21(floor(starGrid))) * (1.-smoothstep(.08,.38,length(fract(starGrid)-.5)));
        sky += vec3(.6,.75,.86)*stars*smoothstep(.10,.35,altitude)*(1.-clouds);
    }else{
        vec3 horizonDay=vec3(.56,.74,.94),zenithDay=vec3(.073,.27,.61);
        float high=1.-exp(-max(d.y,0.)*3.6);
        sky=mix(mix(vec3(.019,.031,.056),vec3(.004,.009,.025),high),mix(horizonDay,zenithDay,high),daylight);
        float twilight=1.-smoothstep(.01,.35,abs(sunDir.y));
        float toward=max(dot(d,sunDir),0.);
        sky+=vec3(.58,.155,.043)*twilight*pow(1.-high,1.4)*(.22+.78*toward*toward);
        if(d.y>-.06||orbitalView.x>0.){
            sky+=starsLight(d)*smoothstep(-.05,.025,d.y);
            if(daylight<.9999&&d.y>-.02){
                vec3 fixedRay=inertialDirection(d);
                vec2 sp=starCoords(fixedRay);
                float belt=dot(fixedRay,normalize(vec3(.45,.54,.72)));
                float gas=fbm(sp*10.+vec2(17.,8.)),filaments=fbm(sp*39.+gas*2.);
                float mist=exp(-pow((belt+.09*(gas-.5))/.24,2.));
                float dust=1.-.80*exp(-abs(belt+.15*(gas-.5))*35.);
                vec3 galaxy=mist*dust*(.45+filaments*filaments*1.5)*mix(vec3(.063,.091,.172),vec3(.18,.095,.105),gas);
                vec3 lights=constellations(sp,97.,.90)+constellations(sp+6.7,215.,.92)*.68;
                lights+=mist*constellations(sp-2.5,271.,.78)*.47;
                sky+=(lights+galaxy)*(1.-daylight)*smoothstep(-.02,.22,d.y);
            }
            if(d.y>-.015){
                sky+=innerMoonGlow(d)*smoothstep(-.015,.025,d.y)*mix(1.,.62,daylight);
                vec3 moonColor;
                if(nearestMoon(d,moonColor)<1.e19)
                    sky=mix(sky,moonColor+sky*.52*daylight,smoothstep(-.015,.025,d.y));
            }
        }
        float lowCloud=1.-smoothstep(1050.,1850.,mirrorEye.y);
        if(lowCloud>0.){
            vec3 clearSky=sky;
            vec2 horiz=d.xz*d.xz;
            float horizonCloud=dot(horiz,vec2(d.x<0.?cloudBanks.x:cloudBanks.y,d.z<0.?cloudBanks.z:cloudBanks.w))/max(.001,horiz.x+horiz.y);
            float cover=mix(overcast,horizonCloud,.48*(1.-smoothstep(.12,.65,d.y))*smoothstep(.015,.13,d.y));
            if((cloudMode==1||cover>.005)&&d.y>-.08){
                vec2 angles=vec2(atan(d.x,-d.z),asin(clamp(d.y,-1.,1.)));
                angles=(floor(angles*250.)+.5)/250.;
                vec3 pixelDir=vec3(sin(angles.x)*cos(angles.y),sin(angles.y),-cos(angles.x)*cos(angles.y));
                p=pixelDir.xz/max(.20,pixelDir.y+.31);
                p=p*vec2(1.7,1.9)+vec2(time*.008,-time*.003);
                density=cloudField(p+cloudField(p*.56)*1.7);
            }
            if(cloudMode==1&&d.y>-.06){
                vec3 skyLamp=sunDir.y>=0.?sunDir:lunarDir;
                vec2 aheadCoord=p+skyLamp.xz*.16;
                float ahead=cloudField(aheadCoord+cloudField(aheadCoord*.56)*1.7);
                float relief=clamp(.57+3.1*(density-ahead),.14,1.);
                float silver=pow(max(dot(d,skyLamp),0.),12.)*(1.-smoothstep(.44,.75,density));
                vec3 cloudsNight=mix(vec3(.031,.046,.076),vec3(.012,.019,.038),density);
                vec3 cloudsDay=mix(vec3(.96,.96,.97),vec3(.40,.51,.68),smoothstep(.40,.75,density));
                vec3 cloudPigment=mix(cloudsNight*(1.2+relief*1.5*lightVisibility),cloudsDay*(.56+.64*relief),daylight);
                cloudPigment+=lightVisibility*silver*mix(vec3(.15,.21,.35),vec3(.81,.70,.52),daylight)+vec3(.32,.13,.044)*twilight*toward;
                cloudPigment*=mix(vec3(1.),skyPigment,.75);
                float shape=smoothstep(.30,.67,density)*smoothstep(-.06,.13,d.y);
                sky=mix(sky,cloudPigment,shape*(.83+.12*overcast));
            }
            float bank=smoothstep(.61-.52*cover,.85-.4*cover,density+.14*cover);
            vec3 stormLayer=mix(vec3(.016,.024,.046),vec3(.15,.19,.24),daylight)*(.65+.57*(1.-density));
            sky=mix(sky,stormLayer*(1.-.65*stormDark),cover*(.53+.46*(cloudMode==1?bank:.65)));
            sky*=mix(skyPigment,vec3(1.),high*.40);
            vec3 haze=mix(vec3(.016,.026,.047),vec3(.095,.117,.145),daylight)*skyPigment*(1.-.45*stormDark);
            sky=mix(sky,haze,overcast*(1.-smoothstep(.0,.27,d.y)));
            sky+=lightning*vec3(.77)*(.65+.55*bank);
            sky=mix(clearSky,sky,lowCloud);
        }
    }
    if(cloudMode>=2&&mirrorClouds!=0)
        sky=marchClouds(sky,mirrorEye,d,950.,daylight>=0.&&sunDir.y>=0.?sunDir:lunarDir,max(0.,daylight),overcast,lightning,skyPigment,time);
    if(orbitalView.x>0.){
        // At altitude the visible horizon is the limb of the sphere, below eye level.
        float radiusRatio=planetRadius/(planetRadius+mirrorEye.y);
        float limbY=-sqrt(max(0.,1.-radiusRatio*radiusRatio));
        float aboveLimb=smoothstep(.01,.58,d.y-limbY);
        float thin=smoothstep(1500.,2700.,mirrorEye.y);
        vec3 highSky=mix(vec3(.79,.84,.93),vec3(.17,.29,.53),aboveLimb);
        sky*=mix(vec3(1.),highSky,thin);
        float clearing=smoothstep(1500.,3000.,mirrorEye.y)*(.60+.40*aboveLimb);
        sky*=exp(-vec3(4.8,3.2,1.55)*clearing);
        sky=orbitView(d,sky);
    }
    finalColor=vec4(sky,1);
}
