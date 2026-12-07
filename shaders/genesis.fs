#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 resolution;
uniform float time;
uniform float soul;
out vec4 finalColor;
vec2 flight(float t){
    return vec2(.50+.135*sin(t*7.9-.8)+.038*sin(t*17.),mix(.17,.80,t));
}
void main(){
    vec2 uv=fragTexCoord;
    float aspect=resolution.x/resolution.y;
    vec2 metric=vec2(aspect,1.);
    float panelHeight=min(1.,(941./1672.)/aspect);
    vec2 photo=vec2(uv.x,uv.y*panelHeight+smoothstep(0.,1.,soul)*(1.-panelHeight));
    vec3 base=texture(texture0,photo).rgb;
    vec2 pos=flight(soul),q=(uv-pos)*metric;
    float d=length(q),r=.042;
    float metal=smoothstep(.015,.27,base.r-base.b*.86)*smoothstep(.12,.64,base.r);
    float light=exp(-d*7.);
    vec3 col=base*(.80+.17*light)+vec3(1.,.70,.27)*metal*light*(.55+1.5*exp(-42.*abs(d-.10)));
    for(int i=1;i<=42;++i){
        float f=float(i)/42.,t=max(0.,soul-.21*f);
        vec2 v=(uv-flight(t))*metric;
        float a=float(i)*2.39996;
        v-=vec2(sin(a+time*2.),-1.)*.048*f;
        col+=vec3(.15,.68,1.)*(1.-f)*(.058*exp(-length(v)*105.)+.22*exp(-length(v*vec2(2.,.55))*360.));
    }
    col+=vec3(.12,.63,1.)*.55*exp(-d*36.);
    for(int i=0;i<3;++i){
        float a=.6+float(i)*1.05,c=cos(a),s=sin(a);
        vec2 v=mat2(c,-s,s,c)*q;
        v.y*=2.4;
        col+=vec3(.18,.83,1.)*exp(-710.*abs(length(v)-r*1.21))*
             (.2+.8*pow(.5+.5*cos(atan(v.y,v.x)-time*2.3-float(i)),4.));
    }
    if(d<r){
        vec2 xy=q/r;vec3 normal=vec3(xy,sqrt(max(0.,1.-dot(xy,xy))));
        vec3 glass=texture(texture0,photo-xy*.013*normal.z).rgb*.32+vec3(.012,.060,.14);
        glass+=vec3(.13,.65,.93)*pow(1.-normal.z,2.8);
        glass+=vec3(.55,.86,1.)*pow(max(dot(normal,normalize(vec3(-.45,-.54,.72))),0.),32.);
        col=mix(col,glass,.83);
    }
    vec2 star=q/r;
    float ray=exp(-abs(star.x)*24.-abs(star.y)*3.8)+exp(-abs(star.y)*24.-abs(star.x)*4.2);
    col+=vec3(.75,.94,1.)*(1.8*exp(-length(star)*7.)+.83*ray);
    finalColor=vec4(col,1.);
}
