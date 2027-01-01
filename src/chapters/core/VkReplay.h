#pragma once
#include "VkBatch.h"
#include <vector>
#include <cstring>

namespace rnc::batch {
constexpr uint32_t capacity=8192, imageCount=2048;
struct Vertex {
    float position[3],normal[3];
    uint32_t color;
    float uv[2];
};
struct SkinVertex {
    Vertex vertex;
    float weights[4];
    uint32_t joints;
};
constexpr uint32_t maxPoses=512, poseBytes=64*16*sizeof(float);
struct Model {
    unsigned char scene[128],object[592],draw[208];
    uint32_t texture,lighting,alphaTest,pose;
};
static_assert(sizeof(Vertex)==36 && sizeof(SkinVertex)==56 && sizeof(Model)==944 && sizeof(VkDrawIndexedIndirectCommand)==20);

inline bool validLayout(const RncGpuMesh& m) {
    auto field=[&](uint32_t off,uint32_t bytes) { return off<=m.stride && bytes<=m.stride-off; };
    return m.vertex && m.index && m.vertices && m.indices && m.vertexCount && m.indexCount &&
        field(m.position,12) && (m.normal==~0u || field(m.normal,12)) &&
        (m.color==~0u || field(m.color,4)) && (m.uv==~0u || field(m.uv,8));
}

inline bool convert(unsigned char* out,const RncGpuMesh& m,bool skin) {
    if (skin && (m.stride<16 || m.weights>m.stride-16 || m.joints>m.stride-4)) return false;
    for (uint32_t i=0;i<m.vertexCount;i++) {
        const auto* src=m.vertices+size_t(i)*m.stride;
        // The GL default attribute bound at slot 1 is (0,0,0,1).
        Vertex v{};
        v.color=0xff000000u;
        std::memcpy(v.position,src+m.position,12);
        if (m.normal!=~0u) std::memcpy(v.normal,src+m.normal,12);
        if (m.color!=~0u) std::memcpy(&v.color,src+m.color,4);
        if (m.uv!=~0u) std::memcpy(v.uv,src+m.uv,8);
        if (skin) {
            SkinVertex skinned{v};
            for (unsigned j=0;j<4;++j) if (src[m.joints+j]>=64) return false;
            std::memcpy(skinned.weights,src+m.weights,16);
            std::memcpy(&skinned.joints,src+m.joints,4);
            std::memcpy(out+i*sizeof(skinned),&skinned,sizeof(skinned));
        } else std::memcpy(out+i*sizeof(v),&v,sizeof(v));
    }
    return true;
}

struct Run {
    VkPipeline pipeline;
    uint32_t first,count;
    bool operator==(const Run&) const = default;
};
struct Runs {
    std::vector<Run> items;
    void append(VkPipeline pipeline,uint32_t first,uint32_t limit) {
        if (!items.empty()) {
            auto& prev=items.back();
            if (prev.pipeline==pipeline && prev.first+prev.count==first && prev.count<limit) {
                ++prev.count;
                return;
            }
        }
        items.push_back({pipeline,first,1});
    }
};

// One slot owns this entire key, including its set, geometry and indirect
// buffers. Only the contents of those buffers are refreshed between uses.
struct ReplayKey {
    VkRenderPass pass{};
    VkViewport viewport{};
    VkRect2D scissor{};
    std::vector<Run> runs;
    bool matches(VkRenderPass p,const VkViewport& v,const VkRect2D& s,const Runs& next) const {
        return pass==p && !std::memcmp(&v,&viewport,sizeof(v)) &&
            !std::memcmp(&s,&scissor,sizeof(s)) && runs==next.items;
    }
};
}
