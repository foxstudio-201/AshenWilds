#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 sampleStep;
out vec4 finalColor;
void main(){
    // Bilinear pairs cover all nine adjacent texels with equal weight.
    vec3 sum=texture(texture0,fragTexCoord).rgb;
    for(int i=1;i<=3;i+=2){
        vec2 offset=(float(i)+0.5)*sampleStep;
        sum+=2.0*(texture(texture0,fragTexCoord-offset).rgb+
                  texture(texture0,fragTexCoord+offset).rgb);
    }
    finalColor=vec4(sum/9.0,1.0);
}
