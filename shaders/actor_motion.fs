#version 330
uniform sampler2D sceneDepth;
uniform vec2 jitterDelta;
in vec4 prior;
out vec2 motion;
void main(){
    if(abs(gl_FragCoord.z-texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r)>.0000025||prior.w<=0.)discard;
    vec2 size=vec2(textureSize(sceneDepth,0));
    motion=clamp((prior.xy/prior.w*.5+.5)*size-gl_FragCoord.xy+jitterDelta,-size,size);
}
