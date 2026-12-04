#include "render/RealmView.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
namespace wilds {
RealmView::DropSurvey RealmView::InspectDrops(const VoxelWorld& w,int width,int height)const{
    const Camera3D& ray=drawCamera_;
    Vector3 dir=Vector3Normalize(Vector3Subtract(ray.target,ray.position));
    DropSurvey survey;
    float nearest=14.f;
    for(const auto& d:w.drops){
        Vector3 center{d.x,d.y+.16f,d.z};
        if(Vector3DistanceSqr(center,{w.player.x,w.player.y+w.player.Eye(),w.player.z})>6.5f*6.5f)continue;
        auto delta=Vector3Subtract(center,ray.position);
        float t=Vector3DotProduct(dir,delta);
        if(t<=0)continue;
        bool aimed=t<nearest && Vector3LengthSqr(Vector3Subtract(delta,Vector3Scale(dir,t)))<=std::pow(.18f+.021f*t,2.f);
        if(!aimed && d.amount==1)continue;
        auto anchor=GetWorldToScreenEx({d.x,d.y+.40f,d.z},ray,width,height);
        if(anchor.x<0||anchor.x>width||anchor.y<0||anchor.y>height)continue;
        if(!w.ClearDropPath({ray.position.x,ray.position.y,ray.position.z},{center.x,center.y,center.z}))continue;
        DropInfo info{d.kind,d.amount,anchor,d.wear,t};
        if(d.amount>1)survey.stacks.push_back(info);
        if(aimed){survey.aimed=info;nearest=t;}
    }
    return survey;
}
void RealmView::DrawPreview(Block item,Rectangle box,float turn)const{
    if(item==DragonStaff){dragonSpear_.DrawIcon(box);return;}
    const Mesh& mesh=held_[int(item)];
    struct Face{Vector3 v[3];int start;float depth,light;};
    std::vector<Face> faces;faces.reserve(mesh.triangleCount);
    float minX=0,maxX=0,minY=0,maxY=0;
    Matrix pose=MatrixMultiply(MatrixRotateY(turn),MatrixRotateX(.46f));
    for(int i=0;i<mesh.vertexCount;i+=3){
        Face face{};face.start=i;
        for(int j=0;j<3;++j){
            auto xyz=mesh.vertices+3*(i+j);Vector3 v=Vector3Transform({xyz[0]-.5f,xyz[1]-.47f,xyz[2]-.5f},pose);
            minX=std::min(minX,v.x);maxX=std::max(maxX,v.x);minY=std::min(minY,v.y);maxY=std::max(maxY,v.y);
            face.v[j]=v;face.depth+=v.z;
        }
        auto n=mesh.normals+3*i;
        auto normal=Vector3Transform({n[0],n[1],n[2]},pose);
        face.light=std::clamp(.76f+.22f*normal.y-.18f*normal.x+.1f*normal.z,.43f,1.f);
        faces.push_back(face);
    }
    std::sort(faces.begin(),faces.end(),[](const Face& a,const Face& b){return a.depth<b.depth;});
    rlDrawRenderBatchActive();rlDisableBackfaceCulling();rlBegin(RL_TRIANGLES);rlSetTexture(atlas_.id);
    float size=.9f*std::min(box.width/std::max(1.30f,maxX-minX),box.height/std::max(1.30f,maxY-minY));
    float cx=(minX+maxX)*.5f,cy=(minY+maxY)*.5f;
    for(const auto& f:faces){
        unsigned char shade=(unsigned char)(255*f.light);
        auto coords=mesh.texcoords+f.start*2;
        int tile=int(coords[0]*4)+4*int(coords[1]*32);
        rlColor4ub(shade,shade,shade,GlassMineral(tile-70)?178:255);
        for(int j=0;j<3;++j){auto uv=mesh.texcoords+(f.start+j)*2;
            rlTexCoord2f(uv[0],uv[1]);rlVertex2f(box.x+box.width*.5f+(f.v[j].x-cx)*size,box.y+box.height*.5f-(f.v[j].y-cy)*size);}
    }
    rlEnd();rlSetTexture(0);rlDrawRenderBatchActive();rlEnableBackfaceCulling();
}
}
