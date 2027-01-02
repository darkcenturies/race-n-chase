#pragma once
#include "Display.h"
#include "TexturePolicy.h"

namespace rnc { namespace texture {

inline void configure(Filter& filter, VkPhysicalDevice gpu,
                      const VkPhysicalDeviceProperties& properties, bool supported) {
    const int requested = RncDisplayAnisotropy();
    Filter::Device type = Filter::Integrated;
    if (requested > 1 && supported) {
        if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            VkPhysicalDeviceMemoryProperties memory{};
            vkGetPhysicalDeviceMemoryProperties(gpu,&memory);
            VkDeviceSize local = 0;
            for (unsigned i=0; i<memory.memoryHeapCount; ++i) {
                const auto& heap = memory.memoryHeaps[i];
                if ((heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && heap.size > local)
                    local = heap.size;
            }
            const auto mb = local >> 20;
            type = mb >= 3072 ? Filter::Large : mb >= 1792 ? Filter::Entry : Filter::Small;
        } else if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) {
            type = Filter::Virtual;
        }
    }
    filter.open(requested, supported, properties.limits.maxSamplerAnisotropy, type);
}

// Direct librw has no GPU timer. Reclaim a pair only after this slot's
// existing fence. Ignore split frames and readback commands. No GPU waits.
template<unsigned Frames> struct Timing {
    VkQueryPool pool{};
    unsigned bits{};
    bool written[Frames]{}, split{};

    void open(VkDevice device, unsigned validBits, const Filter& filter) {
        if (!filter.needsTiming() || !validBits || validBits>64) return;
        VkQueryPoolCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        ci.queryType = VK_QUERY_TYPE_TIMESTAMP;
        ci.queryCount = Frames*2;
        VkQueryPool result{};
        if (vkCreateQueryPool(device,&ci,nullptr,&result) == VK_SUCCESS) {
            pool = result;
            bits = validBits;
        }
    }

    void read(VkDevice device, unsigned slot, float period, Filter& filter) {
        if (!pool) return;
        split = false;
        if (!written[slot]) return;
        written[slot] = false;
        uint64_t ticks[2]{};
        if (vkGetQueryPoolResults(device,pool,slot*2,2,sizeof(ticks),ticks,sizeof(ticks[0]),
                                  VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            const uint64_t elapsed = (ticks[1]-ticks[0]) & (UINT64_MAX >> (64-bits));
            filter.sample(double(elapsed)*double(period)/1.e6);
        }
    }

    void begin(VkCommandBuffer cmd, unsigned slot) {
        if (!pool || split) return;
        vkCmdResetQueryPool(cmd,pool,slot*2,2);
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,pool,slot*2);
    }

    void end(VkCommandBuffer cmd, unsigned slot, bool present) {
        if (!pool || split) return;
        if (!present) {
            split = true;
            return;
        }
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,pool,slot*2+1);
        written[slot] = true;
    }

    void close(VkDevice device) {
        if (pool) vkDestroyQueryPool(device,pool,nullptr);
        *this = {};
    }
};

} }
