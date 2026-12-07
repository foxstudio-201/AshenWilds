float shadowVisibility(vec3 world) {
    vec3 q=(moonNearVP*vec4(world,1)).xyz*.5+.5;
    if(all(greaterThan(q,vec3(.003))) && all(lessThan(q,vec3(.997))))
        return smoothstep(-.00023,.00010,textureLod(moonNearShadow,q.xy,0.).r-q.z+.0001);
    q=(moonVP*vec4(world,1)).xyz*.5+.5;
    if(any(lessThan(q,vec3(0))) || any(greaterThan(q,vec3(1)))) return 1.;
    return smoothstep(-.00045,.00018,textureLod(moonShadow,q.xy,0.).r-q.z+.0002);
}
