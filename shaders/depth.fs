#version 330
in vec2 leafUV;
flat in int plant;
uniform sampler2D texture0;
uniform int tileAtlas;
uniform int playerCutout;
#include "cutout.glsl"
#include "minerals.glsl"
void main() {
    if(playerCutout!=0 && texture(texture0,leafUV).a<.4)discard;
    if(plant!=0 && plant!=7 && cutoutSample(leafUV).a<.40)discard;
    if(tileAtlas!=0&&crystalGlass(mineralTile(leafUV))&&!crystalSample(.60))discard;
}
