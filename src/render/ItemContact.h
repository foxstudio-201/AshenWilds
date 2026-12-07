#pragma once
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <vector>

namespace wilds {
// Narrow phase on the same posed triangles used by DrawMesh.
class ItemContact {
    using Triangle=std::array<Vector3,3>;
    struct Face {Triangle points;BoundingBox box;};
    std::vector<Face> faces_;
    BoundingBox bounds_{};
    static Face transform(const Mesh& mesh,int index,Matrix m){
        Face face{};
        for(int j=0;j<3;++j){
            int i=mesh.indices?mesh.indices[index*3+j]:index*3+j;
            const float* v=mesh.vertices+3*i;
            face.points[j]=Vector3Transform({v[0],v[1],v[2]},m);
        }
        face.box={Vector3Min(face.points[0],Vector3Min(face.points[1],face.points[2])),
                  Vector3Max(face.points[0],Vector3Max(face.points[1],face.points[2]))};
        return face;
    }
    static bool overlaps(const Triangle& a,const Triangle& b){
        auto separated=[&](Vector3 axis){
            float length=Vector3Length(axis);
            if(length<1e-10f)return false;
            axis=Vector3Scale(axis,1.f/length);
            float lo=0,hi=0,otherLo=1e30f,otherHi=-1e30f;
            for(int i=0;i<3;++i){
                float x=Vector3DotProduct(axis,Vector3Subtract(a[i],a[0]));
                float y=Vector3DotProduct(axis,Vector3Subtract(b[i],a[0]));
                lo=std::min(lo,x);hi=std::max(hi,x);
                otherLo=std::min(otherLo,y);otherHi=std::max(otherHi,y);
            }
            return hi+1e-6f<otherLo||otherHi+1e-6f<lo;
        };
        std::array<Vector3,3> ea,eb;
        for(int i=0;i<3;++i){ea[i]=Vector3Subtract(a[(i+1)%3],a[i]);eb[i]=Vector3Subtract(b[(i+1)%3],b[i]);}
        auto na=Vector3CrossProduct(ea[0],ea[1]),nb=Vector3CrossProduct(eb[0],eb[1]);
        if(Vector3LengthSqr(na)<1e-16f||Vector3LengthSqr(nb)<1e-16f||separated(na)||separated(nb))return false;
        for(auto edge:ea){
            if(separated(Vector3CrossProduct(na,edge)))return false;
            for(auto other:eb)if(separated(Vector3CrossProduct(edge,other)))return false;
        }
        for(auto edge:eb)if(separated(Vector3CrossProduct(nb,edge)))return false;
        return true;
    }
public:
    ItemContact(const Mesh& mesh,Matrix matrix){
        faces_.reserve(mesh.triangleCount);
        for(int i=0;i<mesh.triangleCount;++i){
            auto face=transform(mesh,i,matrix);
            if(i==0)bounds_=face.box;
            else {bounds_.min=Vector3Min(bounds_.min,face.box.min);bounds_.max=Vector3Max(bounds_.max,face.box.max);}
            faces_.push_back(face);
        }
    }
    bool Touches(const Mesh& mesh,Matrix matrix) const{
        for(int i=0;i<mesh.triangleCount;++i){
            auto mob=transform(mesh,i,matrix);
            if(!CheckCollisionBoxes(bounds_,mob.box))continue;
            for(const auto& item:faces_)if(CheckCollisionBoxes(item.box,mob.box)&&overlaps(item.points,mob.points))return true;
        }
        return false;
    }
};
}
