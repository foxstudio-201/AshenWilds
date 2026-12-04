uniform mat4 matProjection;

vec4 stableDepth(vec4 clip){
    // Reconstruct clip Z from the same view-space distance as W. Evaluating
    // both rows of a world-space MVP independently loses thin surface layers
    // when the camera and its ground vertices are far from the origin.
    if(matProjection[2][3]==-1. && matProjection[3][3]==0. &&
       matProjection[0][2]==0. && matProjection[1][2]==0.)
        clip.z=matProjection[3][2]-matProjection[2][2]*clip.w;
    return clip;
}
