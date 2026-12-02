#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
uniform mat4 mvp;
uniform mat4 matNormal;
uniform mat4 matModel,cameraToWorld;
out vec3 normal,worldPosition;
out vec2 uv;
void main(){worldPosition=(cameraToWorld*matModel*vec4(vertexPosition,1.)).xyz;uv=vertexTexCoord;normal=mat3(matNormal)*vertexNormal;gl_Position=mvp*vec4(vertexPosition,1.);}
