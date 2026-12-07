#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 rayDirection;
void main() {
    rayDirection = normalize(vertexPosition);
    vec4 clip = mvp*vec4(vertexPosition, 1.0);
    gl_Position = clip.xyww;
}
