#version 330
in vec2 leafUV;
flat in int plant;
uniform sampler2D texture0;
uniform int tileAtlas;
#include "cutout.glsl"
#include "minerals.glsl"
void main() {
    if(plant!=0 && cutoutSample(leafUV).a<.40)discard;
    if(tileAtlas!=0&&crystalGlass(mineralTile(leafUV))&&!crystalSample(.60))discard;
}
