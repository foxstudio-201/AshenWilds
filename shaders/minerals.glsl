int mineralTile(vec2 uv){
    ivec2 cell=ivec2(floor(uv*vec2(4.,32.)));
    return cell.x+4*cell.y;
}
bool crystalGlass(int tile){return tile==76||tile==77||tile==83||tile==121;}
float crystalCoverage(vec3 n,vec3 view){
    return mix(.28,.82,pow(1.-abs(dot(n,view)),2.));
}
bool crystalSample(float opacity){
    ivec2 p=ivec2(gl_FragCoord.xy)&3;
    const int threshold[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
    return opacity>(float(threshold[p.y*4+p.x])+.5)/16.;
}
vec3 mineralFinish(int tile,vec3 base,float highlight,float exposure){
    if(tile<70||tile>85)return vec3(0.);
    const float grade[16]=float[16](.38,.57,.34,.23,.42,.32,.18,.21,.67,.44,.27,.30,.33,.14,.39,.85);
    float polish=1.-grade[tile-70];
    bool radiant=(tile>=75&&tile<=78)||(tile>=82&&tile<=84);
    float peak=max(max(base.r,base.g),base.b);
    vec3 glow=radiant?base/max(.06,peak)*(.24+1.65*smoothstep(.65,.96,peak)):vec3(0.);
    return glow+vec3(pow(highlight,mix(9.,76.,polish*polish)))*(.46*polish*polish)*exposure;
}
