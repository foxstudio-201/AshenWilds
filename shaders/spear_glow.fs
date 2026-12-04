#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float strength;
out vec4 finalColor;
void main(){
    vec3 crystal=texture(texture0,fragTexCoord).rgb;
    finalColor=vec4(crystal*crystal*strength,1.);
}
