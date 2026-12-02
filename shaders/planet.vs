#version 330
in vec3 vertexPosition, vertexNormal;
in vec2 vertexTexCoord;
uniform mat4 mvp, matModel;
out vec3 worldPoint, normal, radial;
out vec2 uv;
uniform int ringedPlanet;
flat out int dustBelt;
void main(){
    worldPoint=(matModel*vec4(vertexPosition,1.)).xyz;
    radial=normalize(mat3(matModel)*vertexPosition);
    normal=normalize(mat3(matModel)*vertexNormal);
    dustBelt=int(ringedPlanet!=0 && length(vertexPosition)>1.17);
    uv=vertexTexCoord;
    gl_Position=mvp*vec4(vertexPosition,1.);
}
