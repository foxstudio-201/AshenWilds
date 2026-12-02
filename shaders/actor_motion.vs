#version 330
layout(location=0) in vec3 vertexPosition;
layout(location=8) in vec3 oldPosition;
uniform mat4 currentMVP,previousMVP;
out vec4 prior;
void main(){gl_Position=currentMVP*vec4(vertexPosition,1.);prior=previousMVP*vec4(oldPosition,1.);}
