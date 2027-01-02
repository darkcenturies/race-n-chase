// Both RenderWare interfaces link directly to these functions. Only this
// translation unit issues the corresponding commands to the Vulkan loader.
#include <vulkan/vulkan.h>
#include <atomic>
#include "GpuState.h"
#include "Display.h"
#include "CoreTrace.h"

namespace {
using State=rnc::gpu::State<VkCommandBuffer,VkBuffer,VkViewport,VkRect2D>;
thread_local rnc::gpu::Recordings<State> recordings;
inline void skipped() { RncCoreHit(11); }
inline void grouped() { RncCoreHit(21); }

// Pipeline warmers can run on other threads. Keep only a conservative
// intersection of declarations, never a table of potentially recycled handles.
std::atomic<bool> dynamicRegions{true};
bool declaresRegions(const VkPipelineDynamicStateCreateInfo* info) {
    bool viewport=false, scissor=false;
    if (info) for (uint32_t i=0;i<info->dynamicStateCount;++i) {
        viewport |= info->pDynamicStates[i]==VK_DYNAMIC_STATE_VIEWPORT;
        scissor |= info->pDynamicStates[i]==VK_DYNAMIC_STATE_SCISSOR;
    }
    return viewport && scissor;
}
}
#define GPU(name) extern "C" VKAPI_ATTR void VKAPI_CALL RncGpu##name
#define RESULT(name) extern "C" VKAPI_ATTR VkResult VKAPI_CALL RncGpu##name

#include "VkBatch.inc"

RESULT(CreateGraphicsPipelines)(VkDevice device,VkPipelineCache cache,uint32_t count,
        const VkGraphicsPipelineCreateInfo* infos,const VkAllocationCallbacks* allocator,VkPipeline* out) {
    for (uint32_t i=0;i<count;++i)
        if (!declaresRegions(infos[i].pDynamicState)) dynamicRegions.store(false,std::memory_order_relaxed);
    return vkCreateGraphicsPipelines(device,cache,count,infos,allocator,out);
}
RESULT(BeginCommandBuffer)(VkCommandBuffer cmd, const VkCommandBufferBeginInfo* info) {
    const auto result=vkBeginCommandBuffer(cmd,info);
    recordings.begin(cmd,result==VK_SUCCESS);
    if (result==VK_SUCCESS) rnc::batch::begin(cmd);
    return result;
}
RESULT(EndCommandBuffer)(VkCommandBuffer cmd) {
    recordings.end(cmd);
    return vkEndCommandBuffer(cmd);
}
GPU(CmdExecuteCommands)(VkCommandBuffer cmd,uint32_t count,const VkCommandBuffer* secondary) {
    rnc::batch::context.flush(cmd);
    recordings.executed(cmd);
    vkCmdExecuteCommands(cmd,count,secondary);
}
GPU(CmdBindPipeline)(VkCommandBuffer cmd,VkPipelineBindPoint point,VkPipeline pipeline) {
    rnc::batch::context.flush(cmd);
    if (point==VK_PIPELINE_BIND_POINT_GRAPHICS)
        if (auto* s=recordings.find(cmd)) s->pipeline(dynamicRegions.load(std::memory_order_relaxed));
    vkCmdBindPipeline(cmd,point,pipeline);
}
GPU(CmdBindVertexBuffers)(VkCommandBuffer cmd,uint32_t first,uint32_t count,
                          const VkBuffer* buffers,const VkDeviceSize* offsets) {
    if (auto* s=recordings.find(cmd); s && !s->bindStreams(first,count,buffers,offsets)) {
        if (first || count!=1) return grouped();
        return skipped();
    }
    vkCmdBindVertexBuffers(cmd,first,count,buffers,offsets);
}
GPU(CmdBindIndexBuffer)(VkCommandBuffer cmd,VkBuffer buffer,VkDeviceSize offset,VkIndexType type) {
    if (auto* s=recordings.find(cmd); s && !s->bindIndex(buffer,offset,type)) return skipped();
    vkCmdBindIndexBuffer(cmd,buffer,offset,type);
}
#define SINGLE(name,field,type,hit) \
    GPU(name)(VkCommandBuffer cmd,type value) { \
        if (auto* s=recordings.find(cmd); s && !s->field.changed(static_cast<unsigned>(value))) return hit(); \
        vk##name(cmd,value); \
    }
SINGLE(CmdSetCullMode,cull,VkCullModeFlags,skipped)
SINGLE(CmdSetDepthTestEnable,depthTest,VkBool32,skipped)
SINGLE(CmdSetDepthWriteEnable,depthWrite,VkBool32,skipped)
SINGLE(CmdSetDepthCompareOp,depthCompare,VkCompareOp,skipped)
SINGLE(CmdSetFrontFace,frontFace,VkFrontFace,skipped)
SINGLE(CmdSetDepthBiasEnable,biasEnable,VkBool32,grouped)
SINGLE(CmdSetStencilTestEnable,stencilTest,VkBool32,grouped)
GPU(CmdSetDepthBias)(VkCommandBuffer cmd,float constant,float clamp,float slope) {
    if (auto* s=recordings.find(cmd); s && !s->bias.changed({constant,clamp,slope})) return grouped();
    vkCmdSetDepthBias(cmd,constant,clamp,slope);
}
#define STENCIL(name,field) \
    GPU(name)(VkCommandBuffer cmd,VkStencilFaceFlags faces,uint32_t value) { \
        if (auto* s=recordings.find(cmd); s && !s->field.bothFaces(faces==VK_STENCIL_FACE_FRONT_AND_BACK,value)) return grouped(); \
        vk##name(cmd,faces,value); \
    }
STENCIL(CmdSetStencilCompareMask,stencilCompare)
STENCIL(CmdSetStencilWriteMask,stencilWrite)
STENCIL(CmdSetStencilReference,stencilReference)
GPU(CmdSetStencilOp)(VkCommandBuffer cmd,VkStencilFaceFlags faces,VkStencilOp fail,VkStencilOp pass,
                     VkStencilOp depthFail,VkCompareOp compare) {
    if (auto* s=recordings.find(cmd); s && !s->stencilOps.bothFaces(faces==VK_STENCIL_FACE_FRONT_AND_BACK,
        {fail,pass,depthFail,compare})) return grouped();
    vkCmdSetStencilOp(cmd,faces,fail,pass,depthFail,compare);
}
#define REGION(name,field,carried,type) \
    GPU(name)(VkCommandBuffer cmd,uint32_t first,uint32_t count,const type* data) { \
        rnc::batch::context.flush(cmd); \
        if (auto* s=recordings.find(cmd); s && first==0) { \
            const bool inherited=s->carried; \
            s->carried=false; \
            if (count!=1) s->field.valid=false; \
            else if (!s->field.changed(*data)) return inherited ? grouped() : skipped(); \
        } \
        vk##name(cmd,first,count,data); \
    }
REGION(CmdSetViewport,viewport,carriedViewport,VkViewport)
REGION(CmdSetScissor,scissor,carriedScissor,VkRect2D)

GPU(CmdDraw)(VkCommandBuffer cmd,uint32_t count,uint32_t instances,uint32_t first,uint32_t start) {
    RncCoreHit(10);
    vkCmdDraw(cmd,count,instances,first,start);
}
GPU(CmdDrawIndexed)(VkCommandBuffer cmd,uint32_t count,uint32_t instances,uint32_t first,
                    int32_t base,uint32_t start) {
    RncCoreHit(10);
    vkCmdDrawIndexed(cmd,count,instances,first,base,start);
}
GPU(CmdDrawIndexedIndirect)(VkCommandBuffer cmd,VkBuffer buffer,VkDeviceSize offset,
                            uint32_t count,uint32_t stride) {
    RncCoreHit(10);
    vkCmdDrawIndexedIndirect(cmd,buffer,offset,count,stride);
}
RESULT(QueueSubmit)(VkQueue queue,uint32_t count,const VkSubmitInfo* work,VkFence fence) {
    RncCoreHit(12);
    return vkQueueSubmit(queue,count,work,fence);
}
RESULT(QueuePresentKHR)(VkQueue queue,const VkPresentInfoKHR* frame) {
#ifdef RNC_STORY_RUNTIME
    RncDisplayWait();
#endif
    RncCoreHit(13);
    return vkQueuePresentKHR(queue,frame);
}
