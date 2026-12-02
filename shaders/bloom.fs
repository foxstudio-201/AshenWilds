#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texelSize;
uniform int stage; // 0 extracts HDR highlights, 1 downsamples, 2 accumulates on the way up.
out vec4 finalColor;

vec3 tap(vec2 offset) {
    vec3 c=texture(texture0,fragTexCoord+offset*texelSize).rgb;
    if(stage!=0) return c;
    float peak=max(c.r,max(c.g,c.b));
    float knee=clamp(peak-.66,0.,.48);
    float bright=max(peak-.90,knee*knee/.96);
    return c*(bright/max(peak,.0001));
}
void main() {
    float r=stage==2 ? 1.18 : 1.;
    vec3 sum=tap(vec2(0.))*4.;
    sum+=2.*(tap(vec2(r,0.))+tap(vec2(-r,0.))+tap(vec2(0.,r))+tap(vec2(0.,-r)));
    sum+=tap(vec2(r,r))+tap(vec2(-r,r))+tap(vec2(r,-r))+tap(vec2(-r,-r));
    finalColor=vec4(sum*(stage==2 ? .87/16. : 1./16.),1.);
}
