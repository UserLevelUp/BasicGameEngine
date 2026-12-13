#pragma once
#include "DirectXIncludes.h"
#include <DirectXMath.h>
#include <array>
#include <cstdint>
#include <algorithm>

// One upload contains a small indexed mesh. The game thread owns the transform
// and builds the same homogeneous clip positions for either graphics backend.
struct BgeMeshPreview {
    struct Vertex { DirectX::XMFLOAT4 clip; DirectX::XMFLOAT3 color; DirectX::XMFLOAT2 uv; };
    Vertex vertices[24];
    uint16_t indices[36];

    static BgeMeshPreview Cube(float angle, uint32_t rgb, float width, float height) {
        using namespace DirectX;
        const XMFLOAT3 corners[] = {
            {-1,-1,-1},{-1,1,-1},{1,1,-1},{1,-1,-1},
            {-1,-1,1},{-1,1,1},{1,1,1},{1,-1,1}
        };
        constexpr int faces[][4] = {{0,1,2,3},{3,2,6,7},{1,5,6,2},{4,5,1,0},{4,0,3,7},{7,6,5,4}};
        const XMFLOAT3 normals[] = {{0,0,-1},{1,0,0},{0,1,0},{-1,0,0},{0,-1,0},{0,0,1}};
        const XMFLOAT2 uv[] = {{0,1},{0,0},{1,0},{1,1}};
        const auto world = XMMatrixRotationY(angle);
        const auto view = XMMatrixLookAtLH(XMVectorSet(0,2.6f,-6,1),XMVectorZero(),XMVectorSet(0,1,0,0));
        const float available = (std::max)(1.f, height - 140);
        const float span = (std::min)(available, width * .67f);
        const auto projection = XMMatrixPerspectiveFovLH(.85f, 1, .1f, 100.f);
        const auto transform = world * view * projection;
        const auto light = XMVector3Normalize(XMVectorSet(-.7f,1,-.55f,0));
        BgeMeshPreview out{};
        for (int f=0; f<6; ++f) {
            auto n = XMVector3TransformNormal(XMLoadFloat3(&normals[f]),world);
            float intensity = .34f + .66f * (std::max)(0.f,XMVectorGetX(XMVector3Dot(n,light)));
            for (int i=0; i<4; ++i) {
                auto& v = out.vertices[4*f+i];
                XMStoreFloat4(&v.clip,XMVector3Transform(XMLoadFloat3(&corners[faces[f][i]]),transform));
                v.clip.x = v.clip.x * span / width - .25f * v.clip.w;
                v.clip.y = v.clip.y * span / height - (140.f / height)*v.clip.w;
                v.color = {((rgb>>16)&255)*intensity/255, ((rgb>>8)&255)*intensity/255, (rgb&255)*intensity/255};
                v.uv = uv[i];
            }
            constexpr int pattern[] = {0,1,2,0,2,3};
            for (int i=0; i<6; ++i) out.indices[f*6+i] = static_cast<uint16_t>(4*f+pattern[i]);
        }
        return out;
    }
};

inline constexpr char BgePreviewShader[] = R"(
struct V { float4 clip : POSITION; float3 tint : COLOR; float2 uv : TEXCOORD; };
struct P { float4 clip : SV_POSITION; float3 tint : COLOR; float2 uv : TEXCOORD; };
P VSMain(V v) { P p = { v.clip, v.tint, v.uv }; return p; }
float4 PSMain(P p) : SV_TARGET {
    float2 tile = floor(p.uv * 8);
    float pattern = .80 + .20 * fmod(tile.x + tile.y,2);
    float2 edge = min(p.uv,1-p.uv);
    float bevel = smoothstep(0,.014,min(edge.x,edge.y));
    return float4(lerp(p.tint*1.3+.15,p.tint*pattern,bevel),1);
}
)";

inline bool BgeCompilePreview(ID3DBlob** vs, ID3DBlob** ps) {
    auto compile = [](const char* entry,const char* target,ID3DBlob** result) {
        return SUCCEEDED(D3DCompile(BgePreviewShader,sizeof(BgePreviewShader)-1,nullptr,nullptr,nullptr,
                                    entry,target,0,0,result,nullptr));
    };
    return compile("VSMain","vs_5_0",vs) && compile("PSMain","ps_5_0",ps);
}
