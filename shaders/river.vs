#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec2 vertexTexCoord;
out vec2 poolUV;
flat out int poolEdges;
flat out int iceTile;
out float wetness;
uniform mat4 mvp;
out vec3 pos,normal;
void main(){
    ivec2 tile=ivec2(floor(vertexTexCoord*vec2(4.,32.)));
    int id=tile.x+4*tile.y;
    iceTile=id>=64&&id<=66?id:0;
    poolUV=vertexTexCoord;
    poolEdges=int(round(vertexColor.r*255.));
    wetness=vertexColor.a;
    pos=vertexPosition;
    normal=vertexNormal;
    gl_Position=mvp*vec4(pos,1.);
    if(iceTile==64||iceTile==65)gl_Position.z-=0.0000003*gl_Position.w;
}
