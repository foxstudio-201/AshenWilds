#version 330
in vec2 fragTexCoord;
uniform float time;
out vec4 finalColor;

void main() {
    // Animate on the brazier's own texel grid, independent of the output resolution.
    vec2 cell=floor(fragTexCoord*vec2(26.,24.));
    vec2 p=(cell+.5)/vec2(26.,24.);
    p=vec2(p.x-.5,1.-p.y);
    float frame=floor(time*11.)/11.;
    float h=clamp((p.y-.09)/.82,0.,1.);
    float sway=sin(h*8.-frame*4.)*.085*h+sin(h*3.7+frame*2.)*.055*h;
    float width=.18*(1.-h)*(.93+.11*sin(h*13.+frame*5.));
    float mainTongue=width-abs(p.x-sway);
    float fork=.065*(1.-h)-abs(p.x+.09+.058*sin(frame*3.+h*9.));
    float shape=max(mainTongue,h<.59+.09*sin(frame*4.) ? fork : -1.);
    if(p.y<.09 || p.y>.88+.025*sin(frame*5.) || shape<0.) discard;
    vec3 flame=vec3(2.9,.32,.026);
    if(shape>.027 && h<.83) flame=vec3(4.6,.88,.055);
    if(shape>.058 && h<.64) flame=vec3(6.3,2.15,.16);
    if(abs(p.x-sway*.45)<.085*(1.-h*1.8) && h<.46) flame=vec3(7.8,4.4,.95);
    finalColor=vec4(flame,1.);
}
