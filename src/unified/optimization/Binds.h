#pragma once

#include <vulkan/vulkan.h>
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <type_traits>

// The pinned loader headers predate EXT_device_generated_commands.
#ifndef VK_EXT_device_generated_commands
struct VkGeneratedCommandsInfoEXT;
using PFN_vkCmdExecuteGeneratedCommandsEXT = void (VKAPI_PTR *)(VkCommandBuffer, VkBool32, const VkGeneratedCommandsInfoEXT*);
#endif

// Resolve against the device owning this command buffer, never a global device.
PFN_vkVoidFunction rncNext(VkCommandBuffer cmd, const char* name);

namespace rnc::opt {
struct Stats {
    uint64_t indexSeen{}, indexSkipped{};
    uint64_t vertexSeen{}, vertexSkipped{};
    uint64_t descriptorSeen{}, descriptorSkipped{};
    uint64_t viewportSeen{}, viewportSkipped{};
    uint64_t scissorSeen{}, scissorSkipped{};
    uint64_t drawsSeen{}, drawsEligible{}, drawsMerged{};
};

namespace detail {
struct Buffer {
    VkBuffer handle{};
    VkDeviceSize offset{};
};

struct Descriptor {
    VkDescriptorSet set{};
    uint32_t count{};
    uint32_t offsets[8]{};
};

struct State {
    Buffer index{};
    VkIndexType indexType{};
    Buffer vertex[4]{};
    VkPipelineLayout layout{};
    Descriptor descriptors[8]{};
    bool viewportKnown{}, scissorKnown{};
    VkViewport viewport{};
    VkRect2D scissor{};
};

// Bounded storage. Colliding command buffers fall back to forwarding until a
// new successful begin. Recording can move between threads, so avoid TLS.
struct Slot {
    std::mutex lock;
    VkCommandBuffer owner{};
    State state;
    Stats totals;
};
inline Slot slots[256];

inline Slot& slot(VkCommandBuffer cmd) {
    auto key = reinterpret_cast<uintptr_t>(cmd);
    return slots[((key >> 4) ^ (key >> 12) ^ (key >> 20)) % 256];
}

inline void forget(VkCommandBuffer cmd) {
    auto& s = slot(cmd);
    std::lock_guard<std::mutex> guard(s.lock);
    if (s.owner == cmd) s.owner = VK_NULL_HANDLE;
}

inline VkResult VKAPI_CALL begin(VkCommandBuffer cmd, const VkCommandBufferBeginInfo* info) {
    auto fn = reinterpret_cast<PFN_vkBeginCommandBuffer>(rncNext(cmd, "vkBeginCommandBuffer"));
    const auto status = fn(cmd, info);
    auto& s = slot(cmd);
    std::lock_guard<std::mutex> guard(s.lock);
    s.owner = status == VK_SUCCESS ? cmd : VK_NULL_HANDLE;
    s.state = {};
    return status;
}

inline VkResult VKAPI_CALL end(VkCommandBuffer cmd) {
    forget(cmd);
    return reinterpret_cast<PFN_vkEndCommandBuffer>(rncNext(cmd, "vkEndCommandBuffer"))(cmd);
}

template<class Check>
bool duplicate(VkCommandBuffer cmd, uint64_t Stats::*seen, uint64_t Stats::*skipped, Check check) {
    auto& s = slot(cmd);
    std::lock_guard<std::mutex> guard(s.lock);
    ++(s.totals.*seen);
    if (s.owner != cmd || !check(s.state)) return false;
    ++(s.totals.*skipped);
    return true;
}

inline void VKAPI_CALL index(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type) {
    if (duplicate(cmd, &Stats::indexSeen, &Stats::indexSkipped, [&](State& s) {
        if (buffer && s.index.handle == buffer && s.index.offset == offset && s.indexType == type)
            return true;
        s.index = {buffer, offset};
        s.indexType = type;
        return false;
    })) return;
    reinterpret_cast<PFN_vkCmdBindIndexBuffer>(rncNext(cmd, "vkCmdBindIndexBuffer"))(cmd, buffer, offset, type);
}

inline void VKAPI_CALL vertex(VkCommandBuffer cmd, uint32_t first, uint32_t count,
                             const VkBuffer* buffers, const VkDeviceSize* offsets) {
    if (duplicate(cmd, &Stats::vertexSeen, &Stats::vertexSkipped, [&](State& s) {
        if (count != 1 || first >= 4 || !buffers || !offsets) {
            for (auto& v : s.vertex) v = {};
            return false;
        }
        auto& current = s.vertex[first];
        if (*buffers && current.handle == *buffers && current.offset == *offsets) return true;
        current = {*buffers, *offsets};
        return false;
    })) return;
    reinterpret_cast<PFN_vkCmdBindVertexBuffers>(rncNext(cmd, "vkCmdBindVertexBuffers"))(
        cmd, first, count, buffers, offsets);
}

inline void VKAPI_CALL descriptors(VkCommandBuffer cmd, VkPipelineBindPoint point,
        VkPipelineLayout layout, uint32_t first, uint32_t count, const VkDescriptorSet* sets,
        uint32_t offsetCount, const uint32_t* offsets) {
    if (duplicate(cmd, &Stats::descriptorSeen, &Stats::descriptorSkipped, [&](State& s) {
        // Different layouts can disturb earlier sets. Never assume compatibility.
        if (point != VK_PIPELINE_BIND_POINT_GRAPHICS || !layout || count != 1 ||
            first >= 8 || !sets || !*sets || offsetCount > 8 || (offsetCount && !offsets)) {
            s.layout = VK_NULL_HANDLE;
            return false;
        }
        if (layout != s.layout) {
            for (auto& d : s.descriptors) d = {};
            s.layout = layout;
        }
        auto& current = s.descriptors[first];
        const size_t bytes = offsetCount * sizeof(uint32_t);
        if (current.set == *sets && current.count == offsetCount &&
            (!bytes || std::memcmp(current.offsets, offsets, bytes) == 0)) return true;
        current.set = *sets;
        current.count = offsetCount;
        if (bytes) std::memcpy(current.offsets, offsets, bytes);
        return false;
    })) return;
    reinterpret_cast<PFN_vkCmdBindDescriptorSets>(rncNext(cmd, "vkCmdBindDescriptorSets"))(
        cmd, point, layout, first, count, sets, offsetCount, offsets);
}

template<class T>
bool sameRectangle(bool& known, T& current, uint32_t first, uint32_t count, const T* value) {
    if (first != 0 || count != 1 || !value) {
        known = false;
        return false;
    }
    if (known && std::memcmp(&current, value, sizeof(T)) == 0) return true;
    std::memcpy(&current, value, sizeof(T));
    known = true;
    return false;
}

inline void VKAPI_CALL viewport(VkCommandBuffer cmd, uint32_t first, uint32_t count, const VkViewport* values) {
    if (duplicate(cmd, &Stats::viewportSeen, &Stats::viewportSkipped, [&](State& s) {
        return sameRectangle(s.viewportKnown, s.viewport, first, count, values);
    })) return;
    reinterpret_cast<PFN_vkCmdSetViewport>(rncNext(cmd, "vkCmdSetViewport"))(cmd, first, count, values);
}

inline void VKAPI_CALL scissor(VkCommandBuffer cmd, uint32_t first, uint32_t count, const VkRect2D* values) {
    if (duplicate(cmd, &Stats::scissorSeen, &Stats::scissorSkipped, [&](State& s) {
        return sameRectangle(s.scissorKnown, s.scissor, first, count, values);
    })) return;
    reinterpret_cast<PFN_vkCmdSetScissor>(rncNext(cmd, "vkCmdSetScissor"))(cmd, first, count, values);
}

// Binding even the same pipeline can change static/dynamic state. Always
// forward it. Alternate state-setting commands conservatively reset all hints.
template<const char* Name, typename Fn> struct Invalidate;
template<const char* Name, typename... Args>
struct Invalidate<Name, void (VKAPI_PTR *)(VkCommandBuffer, Args...)> {
    static void VKAPI_CALL call(VkCommandBuffer cmd, Args... args) {
        {
            auto& s = slot(cmd);
            std::lock_guard<std::mutex> guard(s.lock);
            if (s.owner == cmd) {
                if constexpr (std::is_same_v<decltype(&call), PFN_vkCmdBindPipeline>) {
                    s.state.viewportKnown = s.state.scissorKnown = false;
                } else {
                    s.state = {};
                }
            }
        }
        reinterpret_cast<decltype(&call)>(rncNext(cmd, Name))(cmd, args...);
    }
};
} // namespace detail

inline Stats bindStats() {
    Stats result{};
    for (auto& s : detail::slots) {
        std::lock_guard<std::mutex> guard(s.lock);
        for (auto member : {&Stats::indexSeen, &Stats::indexSkipped, &Stats::vertexSeen, &Stats::vertexSkipped,
                            &Stats::descriptorSeen, &Stats::descriptorSkipped, &Stats::viewportSeen,
                            &Stats::viewportSkipped, &Stats::scissorSeen, &Stats::scissorSkipped})
            result.*member += s.totals.*member;
    }
    return result;
}

inline bool enabled() {
    static const bool on = [] {
        char value[2]{};
        return GetEnvironmentVariableA("RNC_VK_BINDS", value, sizeof value) == 1 && value[0] == '1';
    }();
    return on;
}

inline PFN_vkVoidFunction bindLookup(const char* name, PFN_vkVoidFunction next) {
    if (!name || !next || !enabled()) return next;
#define RNC_BIND(symbol, handler) \
    if (std::strcmp(name, #symbol) == 0) return reinterpret_cast<PFN_vkVoidFunction>(detail::handler)
    RNC_BIND(vkBeginCommandBuffer, begin);
    RNC_BIND(vkEndCommandBuffer, end);
    RNC_BIND(vkCmdBindIndexBuffer, index);
    RNC_BIND(vkCmdBindVertexBuffers, vertex);
    RNC_BIND(vkCmdBindDescriptorSets, descriptors);
    RNC_BIND(vkCmdSetViewport, viewport);
    RNC_BIND(vkCmdSetScissor, scissor);
#undef RNC_BIND
#define RNC_DISTURB_AS(symbol, type) \
    if (std::strcmp(name, #symbol) == 0) { \
        static constexpr char key[] = #symbol; \
        return reinterpret_cast<PFN_vkVoidFunction>(&detail::Invalidate<key, PFN_##type>::call); \
    }
#define RNC_DISTURB(symbol) RNC_DISTURB_AS(symbol, symbol)
    RNC_DISTURB(vkCmdBindPipeline)
    RNC_DISTURB(vkCmdExecuteCommands)
    RNC_DISTURB(vkCmdExecuteGeneratedCommandsNV)
    RNC_DISTURB(vkCmdExecuteGeneratedCommandsEXT)
    RNC_DISTURB(vkCmdBindShadersEXT)
    RNC_DISTURB(vkCmdSetViewportWithCount)
    RNC_DISTURB(vkCmdSetViewportWithCountEXT)
    RNC_DISTURB(vkCmdSetScissorWithCount)
    RNC_DISTURB(vkCmdSetScissorWithCountEXT)
    RNC_DISTURB(vkCmdBindVertexBuffers2)
    RNC_DISTURB(vkCmdBindVertexBuffers2EXT)
    RNC_DISTURB(vkCmdBindIndexBuffer2KHR)
    RNC_DISTURB(vkCmdBindDescriptorSets2KHR)
    RNC_DISTURB(vkCmdPushDescriptorSetKHR)
    RNC_DISTURB(vkCmdPushDescriptorSetWithTemplateKHR)
    RNC_DISTURB(vkCmdPushDescriptorSet2KHR)
    RNC_DISTURB(vkCmdPushDescriptorSetWithTemplate2KHR)
    RNC_DISTURB(vkCmdBindDescriptorBuffersEXT)
    RNC_DISTURB(vkCmdSetDescriptorBufferOffsetsEXT)
    RNC_DISTURB(vkCmdSetDescriptorBufferOffsets2EXT)
    RNC_DISTURB(vkCmdBindDescriptorBufferEmbeddedSamplersEXT)
    RNC_DISTURB(vkCmdBindDescriptorBufferEmbeddedSamplers2EXT)
    RNC_DISTURB_AS(vkCmdBindIndexBuffer2, vkCmdBindIndexBuffer2KHR)
    RNC_DISTURB_AS(vkCmdBindDescriptorSets2, vkCmdBindDescriptorSets2KHR)
    RNC_DISTURB_AS(vkCmdPushDescriptorSet, vkCmdPushDescriptorSetKHR)
    RNC_DISTURB_AS(vkCmdPushDescriptorSetWithTemplate, vkCmdPushDescriptorSetWithTemplateKHR)
    RNC_DISTURB_AS(vkCmdPushDescriptorSet2, vkCmdPushDescriptorSet2KHR)
    RNC_DISTURB_AS(vkCmdPushDescriptorSetWithTemplate2, vkCmdPushDescriptorSetWithTemplate2KHR)
#undef RNC_DISTURB
#undef RNC_DISTURB_AS
    return next;
}

} // namespace rnc::opt

#ifdef RNC_DRAW_BATCH
#include "Batch.h"
#else
namespace rnc::opt {
inline Stats stats() { return bindStats(); }
inline PFN_vkVoidFunction lookup(const char* name, PFN_vkVoidFunction next) {
    return bindLookup(name, next);
}
}
#endif
