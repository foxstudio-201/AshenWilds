#version 330
in vec4 fragColor;
in vec2 fragTexCoord;
uniform sampler2D texture0;
out vec4 finalColor;
void main(){
    vec4 tile=texture(texture0,fragTexCoord);
    float grain=dot(tile.rgb,vec3(.24,.60,.16))-.40;
    finalColor=vec4(fragColor.rgb*(1.+.21*tile.a*grain),1.);
}
