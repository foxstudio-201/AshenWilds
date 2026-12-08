#pragma once
#include "DirectFrame.h"
#include "raymath.h"
#include "rlgl.h"
#include <map>

namespace ashen::dx {
struct BatchVertex {
    Vector3 pos{}, normal{0,0,1};
    Vector2 uv{};
    unsigned color = ~0u;
};
struct BatchRun { int mode; unsigned texture; size_t start; };
struct DrawState {
    bool blend{true}, depth{}, depthWrite{true}, cull{true}, front{}, wire{}, scissor{}, flip{};
    int blendMode{};
    unsigned char mask{15};
    auto operator<=>(const DrawState&) const = default;
};
struct StateObjects {
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11RasterizerState> raster;
};
struct Runtime {
    Renderer device;
    Frame frame{device};
    unsigned white{}, basic{}, shader{}, batchShader{}, vao{}, vbo{}, activeUnit{}, readTarget{};
    std::array<int,32> basicLocations{};
    std::vector<VertexArray> arrays{VertexArray{}};
    std::vector<unsigned> freeArrays;
    std::vector<bool> activeArrays{true};
    VertexArray batchVertices;
    std::array<unsigned,16> defaultStreams{};
    std::array<std::array<float,4>,16> defaultValues{};
    int width{}, height{}, mode{RL_MODELVIEW};
    Matrix view=MatrixIdentity(), projection=MatrixIdentity(), transform=MatrixIdentity();
    Matrix* current=&view;
    std::vector<Matrix> stack;
    double nearClip=.01, farClip=1000.;
    float rgba[4]{0,0,0,1};
    BatchVertex vertex;
    std::vector<BatchVertex> batch;
    std::vector<BatchVertex> expandedScratch;
    std::vector<BatchRun> runs;
    struct BatchDraw { unsigned start, count, texture; D3D11_PRIMITIVE_TOPOLOGY topology; };
    std::vector<BatchDraw> drawsScratch;
    unsigned stream{},streamCapacity{},streamCursor{},texture{};
    unsigned instanceStream{},instanceCapacity{},instanceCursor{};
    std::vector<float16> instanceScratch;
    unsigned blitProgram{}, screenCopy{};
    UINT copyWidth{},copyHeight{};
    int primitive=RL_QUADS;
    float layer{-1};
    bool stereo{};
    bool points{};
    std::array<Matrix,2> eyeProjection{MatrixIdentity(),MatrixIdentity()},eyeOffset{MatrixIdentity(),MatrixIdentity()};
    DrawState state;
    DrawState appliedState;
    bool hasAppliedState{};
    std::map<DrawState, StateObjects> states;
    void ApplyState();
    void Flush();
};
Runtime& R();
}
