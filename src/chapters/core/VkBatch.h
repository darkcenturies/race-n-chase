#pragma once
#include <vulkan/vulkan.h>

// Plain C ABI shared by the MSVC and MinGW RenderWare archives.
struct RncGpuMesh {
    VkBuffer vertex, index;
    const unsigned char* vertices;
    const uint16_t* indices;
    uint32_t vertexCount, indexCount;
    uint32_t stride, position, normal, color, uv, weights, joints;
};
struct RncGpuMaterial {
    VkDescriptorImageInfo image;
    const void *scene, *object, *draw;
    uint32_t lighting, alphaTest;
    const void* packed;
    uint32_t packedBytes;
    const void* bones;
};
struct RncGpuPipeline {
    VkPrimitiveTopology topology;
    VkCullModeFlags cull;
    VkSampleCountFlagBits samples;
    uint32_t depthTest, depthWrite, blend;
    VkBlendFactor src, dst;
    uint32_t alphaReplace;
    uint32_t program, skin;
};
struct RncGpuProgram {
    const uint32_t *vertex, *fragment;
    size_t vertexBytes, fragmentBytes;
    bool rigidPosition;
    const uint32_t* skin;
    size_t skinBytes;
};
extern "C" bool RncGpuBatchMesh(VkCommandBuffer, const RncGpuMesh*, const RncGpuMaterial*,
                               const RncGpuPipeline*, const RncGpuProgram*, uint32_t first, uint32_t count);
extern "C" bool RncGpuBeforeDirect(VkCommandBuffer);
extern "C" void RncGpuForgetMesh(VkBuffer);
extern "C" bool RncGpuLastIndirect(VkCommandBuffer, VkBuffer*, uint32_t* index);
extern "C" bool RncGpuBatchAvailable();
extern "C" void RncGpuRegisterProgram(VkShaderModule, const RncGpuProgram*);
extern "C" uint32_t RncGpuProgramId(VkShaderModule);
extern "C" bool RncGpuRigidPosition(VkShaderModule);
