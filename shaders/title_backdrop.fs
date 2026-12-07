#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;

void main() {
    vec3 encoded=texture(texture0,fragTexCoord).rgb*colDiffuse.rgb;
    vec3 linearColor=pow(max(encoded,vec3(0.)),vec3(2.2));
    vec3 highlight=pow(max(encoded-vec3(.62),vec3(0.)),vec3(2.))*1.15;
    finalColor=vec4(linearColor+highlight,1.);
}
