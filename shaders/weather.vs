#version 330
in vec3 vertexPosition;
in vec4 vertexColor;
uniform mat4 mvp;
#include "perspective_depth.glsl"
out vec3 world;
out vec4 fragColor;
void main(){
    world=vertexPosition;
    fragColor=vertexColor;
    gl_Position=stableDepth(mvp*vec4(vertexPosition,1.));
}
