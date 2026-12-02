#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform sampler2D depthMap;
uniform mat4 inverseVP, previousVP;
uniform vec2 resolution, previousJitter, jitter;
layout(location=0) out vec4 color;
layout(location=1) out vec4 packedDepth;
layout(location=2) out vec4 motion;
void main(){
    vec2 uv=fragTexCoord;
    color=texture(texture0,uv);
    float depth=texture(depthMap,uv).r;
    packedDepth=vec4(depth,0.,0.,1.);
    vec4 w=inverseVP*vec4(uv*2.-1.,depth*2.-1.,1.);
    vec4 prev=previousVP*w;
    vec2 before=prev.xy/max(.000001,prev.w)*.5+.5;
    motion=vec4(clamp((before-uv)*resolution+jitter-previousJitter,-resolution,resolution),0.,1.);
}
