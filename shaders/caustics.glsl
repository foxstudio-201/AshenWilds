vec3 waterCaustics(vec3 hit,vec3 eye,float surfaceY,vec3 toSun,float time,
                  sampler2D waves,float sunlight){
    float depth=surfaceY-hit.y;
    vec3 normal=cross(dFdx(hit),dFdy(hit));
    float area=length(normal);
    if(depth<=.005||depth>=16.||sunlight<=0.||toSun.y<=0.||area<1e-9)return vec3(0.);
    normal/=area;
    if(dot(normal,eye-hit)<0.)normal=-normal;
    vec3 ray=refract(-toSun,vec3(0.,1.,0.),1./1.333);
    vec2 uv=hit.xz+ray.xz*(depth/ray.y);
    vec2 flow=textureLod(waves,uv*.21+time*.009,0.).rg*2.-1.;
    vec2 fold=sin(uv*vec2(3.43,4.1)+sin(uv.yx*2.18+time*.56)+flow*2.);
    float focus=pow(max(0.,1.-abs(fold.x+fold.y)*1.75),4.);
    float intensity=focus*max(dot(normal,-ray),0.)*sunlight*exp(-depth*.31);
    return vec3(1.3,1.08,.62)*intensity;
}
