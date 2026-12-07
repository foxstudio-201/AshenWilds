#version 330
in vec2 leafUV;
flat in int plant;
in float canopyCoverage;
uniform sampler2D texture0;
uniform int tileAtlas;
uniform int playerCutout;
#include "cutout.glsl"
#include "minerals.glsl"
uniform float lodDissolve;
void main() {
    if(lodDissolve!=0.){
        float threshold=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
        if((lodDissolve>0. && threshold<lodDissolve)||(lodDissolve<0. && threshold>=1.+lodDissolve))discard;
    }
    if(canopyCoverage<1. && canopyCoverage<=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715)))))discard;
    if(playerCutout!=0 && texture(texture0,leafUV).a<.4)discard;
    if(plant!=0 && plant!=7 && cutoutSample(leafUV).a<.40)discard;
    if(tileAtlas!=0&&crystalGlass(mineralTile(leafUV))&&!crystalSample(.60))discard;
}
