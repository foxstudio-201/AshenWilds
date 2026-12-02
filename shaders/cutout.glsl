vec4 cutoutSample(vec2 uv){
    vec2 size=vec2(textureSize(texture0,0));
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    if(tileAtlas!=0){
        vec2 cell=floor(uv*vec2(4.,32.))*128.;
        float footprint=max(length(dx*size),length(dy*size));
        float inset=.5*min(128.,exp2(ceil(log2(max(footprint,1.)))));
        uv=clamp(uv*size,cell+inset,cell+128.-inset)/size;
    }
    return textureGrad(texture0,uv,dx,dy);
}
