float terrainEdge(float radius,float distanceXZ){
    if(radius<=0.||distanceXZ<=.84*radius)return 0.;
    float fog=smoothstep(.84*radius,radius,distanceXZ);
    if(distanceXZ>.92*radius){
        // All surfaces at a pixel use the same threshold so the sky shows
        // through the last ring, including where water meets its bank.
        float noise=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));
        if(noise<smoothstep(.92*radius,radius,distanceXZ))discard;
    }
    return fog;
}
