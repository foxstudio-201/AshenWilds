#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;

void main(){
    vec4 puff=texture(texture0,fragTexCoord)*fragColor;
    // Transparent billboard corners must not become the nearest smoke depth.
    if(puff.a<1./255.)discard;
    finalColor=vec4(puff.rgb*puff.a,puff.a);
}
