#pragma once
#include "raylib.h"
#include <unordered_map>
#include <vector>

struct MovingMesh { const Mesh* mesh;Matrix world; };
using MovingMeshes=std::vector<MovingMesh>;

class MotionVectors {
public:
    void Initialize();
    void Draw(const MovingMeshes& actors,unsigned motion,unsigned depth,int width,int height,
              Matrix current,Matrix previous,Vector2 jitterDelta,bool reset);
    void Release();
private:
    struct History { unsigned positions=0;int vertices=0;Matrix world{};unsigned frame=0; };
    std::unordered_map<unsigned,History> history_;
    Shader shader_{};
    unsigned framebuffer_=0,frame_=0;
};
