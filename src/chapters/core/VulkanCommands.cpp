// Both RenderWare interfaces link directly to these functions. Only this
// translation unit issues the corresponding commands to the Vulkan loader.
#include <vulkan/vulkan.h>
#include "GpuState.h"
#include "CoreTrace.h"

namespace {
thread_local rnc::gpu::State<VkCommandBuffer,VkBuffer,VkViewport,VkRect2D> state;
inline void skipped() { RncCoreHit(11); }
}
#define GPU(name) extern "C" VKAPI_ATTR void VKAPI_CALL RncGpu##name
#define RESULT(name) extern "C" VKAPI_ATTR VkResult VKAPI_CALL RncGpu##name

RESULT(BeginCommandBuffer)(VkCommandBuffer cmd, const VkCommandBufferBeginInfo* info) {
    const auto result=vkBeginCommandBuffer(cmd,info);
    state.begin(result==VK_SUCCESS ? cmd : VK_NULL_HANDLE);
    return result;
}
RESULT(EndCommandBuffer)(VkCommandBuffer cmd) {
    state.invalidate();
    return vkEndCommandBuffer(cmd);
}
GPU(CmdExecuteCommands)(VkCommandBuffer cmd,uint32_t count,const VkCommandBuffer* secondary) {
    state.invalidate();
    vkCmdExecuteCommands(cmd,count,secondary);
}
GPU(CmdBindPipeline)(VkCommandBuffer cmd,VkPipelineBindPoint point,VkPipeline pipeline) {
    if (state.recordingHere(cmd) && point==VK_PIPELINE_BIND_POINT_GRAPHICS) state.pipeline();
    vkCmdBindPipeline(cmd,point,pipeline);
}
GPU(CmdBindVertexBuffers)(VkCommandBuffer cmd,uint32_t first,uint32_t count,
                          const VkBuffer* buffers,const VkDeviceSize* offsets) {
    if (state.recordingHere(cmd) && first==0 && count) {
        if (count==1) {
            if (!state.bindVertex(buffers[0],offsets[0])) return skipped();
        } else state.hasVertex=false;
    }
    vkCmdBindVertexBuffers(cmd,first,count,buffers,offsets);
}
GPU(CmdBindIndexBuffer)(VkCommandBuffer cmd,VkBuffer buffer,VkDeviceSize offset,VkIndexType type) {
    if (state.recordingHere(cmd) && !state.bindIndex(buffer,offset,type)) return skipped();
    vkCmdBindIndexBuffer(cmd,buffer,offset,type);
}
#define SINGLE(name,field,type) \
    GPU(name)(VkCommandBuffer cmd,type value) { \
        if (state.recordingHere(cmd) && !state.field.changed(static_cast<unsigned>(value))) return skipped(); \
        vk##name(cmd,value); \
    }
SINGLE(CmdSetCullMode,cull,VkCullModeFlags)
SINGLE(CmdSetDepthTestEnable,depthTest,VkBool32)
SINGLE(CmdSetDepthWriteEnable,depthWrite,VkBool32)
SINGLE(CmdSetDepthCompareOp,depthCompare,VkCompareOp)
SINGLE(CmdSetFrontFace,frontFace,VkFrontFace)
#define REGION(name,field,type) \
    GPU(name)(VkCommandBuffer cmd,uint32_t first,uint32_t count,const type* data) { \
        if (state.recordingHere(cmd) && first==0) { \
            if (count==1) { if (!state.field.changed(*data)) return skipped(); } \
            else state.field.valid=false; \
        } \
        vk##name(cmd,first,count,data); \
    }
REGION(CmdSetViewport,viewport,VkViewport)
REGION(CmdSetScissor,scissor,VkRect2D)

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
    RncCoreHit(13);
    return vkQueuePresentKHR(queue,frame);
}
