#version 330
in vec2 uv;
in vec4 tint;
in float light;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 color;
void main() {
    vec4 base=texture(texture0,uv)*colDiffuse*tint;
    if(base.a<.4)discard;
    color=vec4(base.rgb*light,base.a);
}
