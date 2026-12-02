#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 cellSize;
out vec4 finalColor;

void main() {
    vec3 radiance=vec3(0.);
    for(int y=0;y<6;++y) for(int x=0;x<6;++x) {
        vec2 offset=((vec2(x,y)+.5)/6.-.5)*cellSize;
        radiance+=min(texture(texture0,fragTexCoord+offset).rgb,vec3(1.8));
    }
    finalColor=vec4(radiance/36.,1.);
}
