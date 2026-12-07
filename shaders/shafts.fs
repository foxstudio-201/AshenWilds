#version 330
in vec2 fragTexCoord;
out vec4 finalColor;
uniform sampler2D texture0,moonShadow,moonNearShadow;
uniform mat4 inverseView,moonVP,moonNearVP;
uniform vec2 cameraClip,projectionScale;
uniform int raySamples,immersed,hasBeamShadows;
uniform float windTime,overcast,daylight;
uniform vec3 moonDirection;
uniform int cloudPass;
uniform float lightning;
uniform vec3 skyPigment;
#include "cloud.glsl"
#include "beam_visibility.glsl"
uniform float atmosphereDensity;
float shafts(vec3 view,out float transmission){
    vec3 dir=normalize(mat3(inverseView)*normalize(view));
    float reach=min(length(view),immersed!=0?24.:105.);
    float phaseG=immersed!=0?.76:.69;
    float mu=dot(dir,moonDirection);
    float phase=(1.-phaseG*phaseG)/pow(max(.11,1.+phaseG*phaseG-2.*phaseG*mu),1.5);
    float jitter=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
    float scattered=0.,throughput=1.;
    float invCount=1./float(raySamples);
    // Sample the cloud beam at the beginning, midpoint and end of the
    // visible segment. Interpolate between these with the local shadow samples.
    vec3 eye=inverseView[3].xyz;
    vec3 beamSamples=vec3(1.);
    if(cloudMode>=2&&immersed==0)
        for(int j=0;j<3;++j)beamSamples[j]=cloudTransmission(eye+dir*(reach*.5*float(j)),moonDirection,overcast,windTime,cloudShadowQuality);
    for(int i=0;i<raySamples;++i){
        float a=float(i)*invCount,b=a+invCount;
        float t=reach*mix(a*a,b*b,.24+.52*jitter),dt=reach*(b*b-a*a);
        vec3 world=inverseView[3].xyz+dir*t;
        float density=immersed!=0?.065:.022*atmosphereDensity*exp(-max(0.,world.y-inverseView[3].y+1.)*.064);
        float extinction=exp(-density*dt);
        float beam=hasBeamShadows!=0?shadowVisibility(world):1.;
        float tCloud=t/max(.001,reach)*2.;
        beam*=tCloud<1.?mix(beamSamples.x,beamSamples.y,tCloud):mix(beamSamples.y,beamSamples.z,tCloud-1.);
        scattered+=throughput*(1.-extinction)*beam;throughput*=extinction;
    }
    transmission=throughput;
    float strength=daylight>=0.&&immersed==0 ? .34 : .225;
    return scattered*(.050+strength*min(phase,8.));
}
void main(){
    float depth=textureLod(texture0,fragTexCoord,0.).r;
    float z=cameraClip.x*cameraClip.y/(cameraClip.y-depth*(cameraClip.y-cameraClip.x));
    vec3 view=vec3((2.*fragTexCoord-1.)*projectionScale*z,-z);
    if(cloudPass!=0){
        vec3 ray=normalize(mat3(inverseView)*view);
        finalColor=cloudLayer(inverseView[3].xyz,ray,length(view),moonDirection,max(daylight,0.),overcast,lightning,skyPigment,windTime);
        return;
    }
    float transmission;
    float scatter=shafts(view,transmission);
    finalColor=vec4(scatter,transmission,min(length(view),immersed!=0?24.:105.),1.);
}
