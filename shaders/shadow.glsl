uniform sampler2D pointShadowAtlas;
uniform int pointShadowPixels,localShadows;
uniform int shadowsEnabled;
uniform int pcfRadius;

float filteredShadow(sampler2D depthMap,vec2 uv,float compareDepth,vec2 gradient,int radius){
    vec2 size=vec2(textureSize(depthMap,0));
    vec2 pixel=uv*size-.5,base=floor(pixel+.5),fraction=pixel-base;
    if(radius==0)return step(texelFetch(depthMap,ivec2(clamp(base,vec2(0.),size-1.)),0).r,compareDepth-dot(fraction,gradient));
    float blocked=0.,weights=0.;
    for(int x=-radius;x<=radius;++x)for(int y=-radius;y<=radius;++y){
        vec2 offset=vec2(x,y);
        vec2 kernel=max(vec2(0.),1.-abs(offset-fraction)/(float(radius)+.5));
        float weight=kernel.x*kernel.y;
        float depth=texelFetch(depthMap,ivec2(clamp(base+offset,vec2(0.),size-1.)),0).r;
        blocked+=weight*step(depth,compareDepth+dot(offset-fraction,gradient));
        weights+=weight;
    }
    return blocked/max(weights,.001);
}

float directionalShadow(sampler2D depthMap,mat4 lightVP,vec3 projected,vec3 faceNormal,int radius){
    mat3 axes=transpose(mat3(lightVP));
    vec3 u=axes[0],v=axes[1],z=axes[2];
    float nz=dot(faceNormal,z);
    if(abs(nz)<length(z)*.0001)return 0.;
    vec2 size=vec2(textureSize(depthMap,0));
    vec2 slope=vec2(dot(faceNormal,u)/dot(u,u),dot(faceNormal,v)/dot(v,v));
    vec2 gradient=-slope*(dot(z,z)/nz)/size;
    float bias=.00001+.006*(abs(gradient.x)+abs(gradient.y));
    return filteredShadow(depthMap,projected.xy,projected.z-bias,gradient,radius);
}

float softWideShadow(sampler2D depthMap,mat4 lightVP,vec3 projected,vec3 faceNormal,float spread){
    mat3 axes=transpose(mat3(lightVP));
    vec3 u=axes[0],v=axes[1],z=axes[2];
    float nz=dot(faceNormal,z);
    if(abs(nz)<length(z)*.0001)return 0.;
    vec2 size=vec2(textureSize(depthMap,0));
    vec2 invSize=1./size;
    vec2 slope=vec2(dot(faceNormal,u)/dot(u,u),dot(faceNormal,v)/dot(v,v));
    vec2 gradient=-slope*(dot(z,z)/nz)*invSize;
    float bias=.000018+.0055*(abs(gradient.x)+abs(gradient.y))*spread;
    float refDepth=projected.z-bias;
    vec2 pixel=projected.xy*size-.5;
    const vec2 taps[4]=vec2[4](vec2(-.65,-.25),vec2(.65,.25),vec2(-.25,.65),vec2(.25,-.65));
    float blocked=0.;
    for(int i=0;i<4;++i){
        vec2 off=taps[i]*spread;
        ivec2 at=ivec2(clamp(floor(pixel+off+.5),vec2(0.),size-1.));
        blocked+=step(texelFetch(depthMap,at,0).r,refDepth+dot(off,gradient));
    }
    return blocked*.25;
}

float landscapeVisibility(sampler2D midMap,mat4 midVP,vec3 mid,sampler2D wideMap,mat4 wideVP,vec3 wide,vec3 N){
    vec3 margin=min(mid,1.-mid);
    float midWeight=smoothstep(.002,.075,min(margin.x,min(margin.y,margin.z)));
    if(midWeight>=1.)return directionalShadow(midMap,midVP,mid,N,min(1,pcfRadius));
    float distant=0.;
    if(all(greaterThan(wide,vec3(0.)))&&all(lessThan(wide,vec3(1.)))){
        vec3 wideMargin=min(wide,1.-wide);
        float edgeFade=smoothstep(.004,.11,min(wideMargin.x,min(wideMargin.y,wideMargin.z)));
        float radial=clamp(length(wide.xy-.5)*2.,0.,1.);
        float spread=mix(1.15,2.45,radial);
        distant=softWideShadow(wideMap,wideVP,wide,N,spread)*edgeFade*mix(.95,.78,radial);
    }
    if(midWeight<=0.)return distant;
    return mix(distant,directionalShadow(midMap,midVP,mid,N,min(1,pcfRadius)),midWeight);
}
float pointShadowRay(vec4 source,vec3 ray,vec3 N,vec3 L,int slot){
    if(pointShadowPixels==0||(slot==11?shadowsEnabled==0:localShadows==0))return 0.;
    float pixels=float(pointShadowPixels);
    vec3 magnitude=abs(ray);
    float depth=max(magnitude.x,max(magnitude.y,magnitude.z));
    float texel=2.*depth/(pixels-8.);
    ray+=N*(.002+texel*(1.-max(dot(N,L),0.)));
    magnitude=abs(ray);
    depth=max(magnitude.x,max(magnitude.y,magnitude.z));
    const float nearPlane=.035;
    if(depth<=nearPlane||depth>=source.w)return 0.;
    int face;
    vec2 pos,plane;
    if(magnitude.x>=magnitude.y&&magnitude.x>=magnitude.z){
        face=ray.x>=0.?0:1;pos=vec2(face==0?-ray.z:ray.z,-ray.y);
        plane=vec2(face==0?-N.z:N.z,-N.y);
    }else if(magnitude.y>=magnitude.z){
        face=ray.y>=0.?2:3;pos=vec2(ray.x,face==2?ray.z:-ray.z);
        plane=vec2(N.x,face==2?N.z:-N.z);
    }else{
        face=ray.z>=0.?4:5;pos=vec2(face==4?ray.x:-ray.x,-ray.y);
        plane=vec2(face==4?N.x:-N.x,-N.y);
    }
    vec2 uv=(vec2(face,slot)+.5+.5*pos/depth*(1.-8./pixels))/vec2(6.,float(textureSize(pointShadowAtlas,0).y)/pixels);
    float compare=source.w/(source.w-nearPlane)*(1.-nearPlane/max(nearPlane,depth-.002));
    vec2 gradient=source.w/(source.w-nearPlane)*nearPlane*2./(pixels-8.)*plane/max(.003,-dot(ray,N));
    return filteredShadow(pointShadowAtlas,uv,compare,gradient,pcfRadius);
}
float pointShadow(vec4 source,vec3 position,vec3 N,vec3 L,int slot){
    return pointShadowRay(source,position-source.xyz,N,L,slot);
}

uniform vec4 boltSource;
float boltRadiance(vec3 position,vec3 normal,out vec3 L){
    vec3 delta=boltSource.xyz-position;
    float d=max(length(delta),.001);
    L=delta/d;
    if(d>=boltSource.w||dot(normal,L)<=0.)return 0.;
    float visibility=1.-pointShadow(boltSource,position,normal,L,11);
    return visibility*(1.-smoothstep(.70*boltSource.w,boltSource.w,d))*20./(1.+d*d*.00038);
}

const vec3 flameLight=vec3(4.5,1.95,.61);
float directVisibility(float shadow){return 1.-shadow;}

float flameFalloff(float distanceToSource,float radius){
    return (1.-smoothstep(.75*radius,radius,distanceToSource))/(.35+.62*distanceToSource*distanceToSource);
}

uniform vec4 plasmaLights[2];
vec3 plasmaRadiance(vec3 position,vec3 normal,vec3 view,float gloss){
    vec3 sum=vec3(0.);
    for(int i=0;i<2;++i){
        vec4 source=plasmaLights[i];
        if(source.w<=0.)continue;
        vec3 delta=source.xyz-position;
        float d2=dot(delta,delta),reach=source.w*source.w;
        if(d2>=reach)continue;
        vec3 L=delta*inversesqrt(max(.0001,d2));
        float facing=dot(normal,L);
        if(facing<=0.)continue;
        float envelope=1.-d2/reach;
        float power=.76*reach*envelope*envelope/(1.+1.1*d2);
        power*=directVisibility(pointShadow(source,position,normal,L,12+i));
        float spec=pow(max(0.,dot(reflect(-L,normal),view)),26.);
        sum+=vec3(.53,.17,1.)*power*(facing+gloss*spec);
    }
    return sum;
}
