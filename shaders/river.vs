#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec2 vertexTexCoord;
out vec2 poolUV;
flat out int poolEdges;
flat out int surfaceTile;
out float wetness;
uniform mat4 mvp;
#include "perspective_depth.glsl"
uniform int film;
uniform vec3 eye;
out vec3 pos,normal;
out vec3 eyeOffset;
flat out float basinLayer;
void main(){
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    surfaceTile=id;
    poolUV=vertexTexCoord;
    poolEdges=int(round(vertexColor.r*255.));
    wetness=vertexColor.a;
    pos=vertexPosition;
    basinLayer=floor(vertexPosition.y*2.);
    eyeOffset=vertexPosition-eye;
    normal=vertexNormal;
    gl_Position=stableDepth(mvp*vec4(pos,1.));
    if(film!=0||surfaceTile==64||surfaceTile==65)gl_Position.z-=0.0000003*gl_Position.w;
}
