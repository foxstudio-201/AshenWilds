float terrainEdge(float radius,float distanceXZ){
    if(radius<=0.)return 0.;
    if(distanceXZ>=radius)discard;
    float band=min(16.,radius*.08);
    if(distanceXZ<=radius-2.*band)return 0.;
    if(distanceXZ>radius-band){
        float noise=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
        if(noise<smoothstep(radius-band,radius,distanceXZ))discard;
    }
    return smoothstep(radius-2.*band,radius,distanceXZ);
}
