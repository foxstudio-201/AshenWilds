#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 feather;
out vec4 finalColor;
void main(){
    vec4 land=texture(texture0,fragTexCoord);
    if(land.a<.01){finalColor=vec4(0.);return;}
    // Probe the rendered silhouette, including interior unexplored holes. The feather
    // follows the projected relief so cliffs and shorelines dissolve into the overlay.
    const vec2 dirs[8]=vec2[8](vec2(1,0),vec2(0,1),vec2(-1,0),vec2(0,-1),
        vec2(.707,.707),vec2(-.707,.707),vec2(.707,-.707),vec2(-.707,-.707));
    float distanceToEdge=1.;
    for(int i=0;i<8;++i){
        vec2 ray=dirs[i]*feather;float coverage=0.;
        for(int s=1;s<=6;++s)coverage+=texture(texture0,clamp(fragTexCoord+ray*(float(s)/6.),.0001,.9999)).a;
        distanceToEdge=min(distanceToEdge,coverage/6.);
    }
    finalColor=vec4(land.rgb,land.a*smoothstep(-.12,.98,distanceToEdge));
}
