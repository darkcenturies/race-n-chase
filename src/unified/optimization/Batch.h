#pragma once

// Included by Binds.h. This is a conservative direct-draw optimization, not
// an indirect renderer. No geometry, textures, shader data or frames persist.
PFN_vkVoidFunction rncDeviceNext(VkDevice device, const char* name);
void* rncKey(VkDevice device);
void* rncKey(VkCommandBuffer cmd);

namespace rnc::opt::batch {
inline bool active() {
    static const bool result = [] {
        char value[2]{};
        return GetEnvironmentVariableA("RNC_VK_BATCH", value, sizeof value) == 1 && value[0] == '1';
    }();
    return result;
}

inline bool supported(const VkDeviceCreateInfo* info, uint32_t version) {
    if (!info || version > VK_MAKE_API_VERSION(0, 1, 3, 4095)) return false;
    for (uint32_t i = 0; i < info->enabledExtensionCount; ++i) {
        const auto* ext = info->ppEnabledExtensionNames[i];
        bool allowed = false;
        for (auto* known : {"VK_KHR_swapchain", "VK_KHR_push_descriptor", "VK_KHR_present_id",
             "VK_KHR_present_wait", "VK_EXT_swapchain_maintenance1", "VK_KHR_swapchain_maintenance1",
             "VK_KHR_external_memory_win32", "VK_KHR_external_semaphore_win32",
             "VK_KHR_calibrated_timestamps", "VK_EXT_calibrated_timestamps",
             "VK_EXT_present_timing", "VK_KHR_present_id2", "VK_KHR_present_wait2",
             "VK_KHR_dynamic_rendering", "VK_KHR_synchronization2", "VK_KHR_maintenance1",
             "VK_KHR_maintenance2", "VK_KHR_maintenance3", "VK_KHR_maintenance4"}) {
            if (std::strcmp(ext, known) == 0) allowed = true;
        }
        if (!allowed) return false;
    }
    return true;
}

// Valid SPIR-V is the caller's responsibility. Restrict reuse to ordinary
// shaders. Reject storage writes, extended capabilities, primitive/draw IDs,
// and BaseVertex (which changes for a merged non-indexed draw).
inline bool plainShader(const VkShaderModuleCreateInfo& code) {
    if (code.pNext || !code.pCode || code.codeSize < 20 || code.codeSize % 4 ||
        code.pCode[0] != 0x07230203) return false;
    bool shader = false;
    const auto words = code.codeSize / 4;
    for (size_t i = 5; i < words;) {
        const auto* op = code.pCode + i;
        const auto length = op[0] >> 16;
        const auto id = op[0] & 0xffff;
        if (!length || length > words - i) return false;
        if (id == 17) { // OpCapability
            if (length != 2 || op[1] > 1) return false;
            if (op[1] == 1) shader = true;
        }
        // Exclude extensions, image writes, atomics, subgroup instructions,
        // and nonstandard instruction sets (including debug printf).
        if (id == 10 || id == 99 || (id >= 227 && id <= 242) || id >= 333) return false;
        if (id == 11 && (length < 6 || std::memcmp(op + 2, "GLSL.std.450", 13))) return false;
        if (id == 59) { // OpVariable
            if (length < 4) return false;
            const auto storage = op[3];
            if (storage == 4 || storage == 5 || (storage > 7 && storage != 9)) return false;
        }
        if (id == 71 || id == 72) { // OpDecorate / OpMemberDecorate
            const auto arg = id == 71 ? 2u : 3u;
            if (length <= arg || op[arg] == 3) return false; // BufferBlock
            if (op[arg] == 11) { // BuiltIn
                if (length <= arg + 1) return false;
                const auto semantic = op[arg + 1];
                if (semantic == 7 || (semantic >= 4424 && semantic <= 4426)) return false;
            }
        }
        i += length;
    }
    return shader;
}

template<class T, size_t N>
struct Known {
    T values[N]{};
    static size_t key(T h) {
        const auto x = reinterpret_cast<uintptr_t>(h);
        return (x ^ (x >> 4) ^ (x >> 13)) % N;
    }
    void remember(T h, bool ok) { if (h) values[key(h)] = ok ? h : VK_NULL_HANDLE; }
    bool contains(T h) const { return h && values[key(h)] == h; }
};

struct Device {
    void* id{};
    Known<VkShaderModule, 256> shaders;
    Known<VkPipeline, 4096> pipelines;
};
inline std::mutex deviceLock;
inline Device devices[8];
inline Device* find(void* id) {
    for (auto& d : devices) if (d.id == id) return &d;
    return nullptr;
}

inline bool eligible(const VkGraphicsPipelineCreateInfo& p, const Device& d) {
    if (p.pNext) {
        const auto* extra = static_cast<const VkBaseInStructure*>(p.pNext);
        if (extra->sType != VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO || extra->pNext) return false;
    }
    if (p.stageCount != 2 || !p.pStages || !p.pInputAssemblyState) return false;
    const auto& ia = *p.pInputAssemblyState;
    if (ia.pNext || ia.topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST || ia.primitiveRestartEnable)
        return false;
    VkShaderStageFlags stages = 0;
    for (uint32_t i = 0; i < 2; ++i) {
        const auto& stage = p.pStages[i];
        if (stage.pNext || !d.shaders.contains(stage.module)) return false;
        stages |= stage.stage;
    }
    if (stages != (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)) return false;
    if (p.pDynamicState) {
        const auto& dyn = *p.pDynamicState;
        if (dyn.pNext) return false;
        for (uint32_t i = 0; i < dyn.dynamicStateCount; ++i) {
            const auto state = dyn.pDynamicStates[i];
            if (state == VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY ||
                state == VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE) return false;
        }
    }
    return true;
}

inline VkResult VKAPI_CALL shader(VkDevice device, const VkShaderModuleCreateInfo* info,
                                  const VkAllocationCallbacks* alloc, VkShaderModule* out) {
    auto fn = reinterpret_cast<PFN_vkCreateShaderModule>(rncDeviceNext(device, "vkCreateShaderModule"));
    auto result = fn(device, info, alloc, out);
    if (result == VK_SUCCESS) {
        std::lock_guard<std::mutex> guard(deviceLock);
        if (auto* d = find(rncKey(device))) d->shaders.remember(*out, plainShader(*info));
    }
    return result;
}

inline VkResult VKAPI_CALL pipelines(VkDevice device, VkPipelineCache cache, uint32_t n,
        const VkGraphicsPipelineCreateInfo* info, const VkAllocationCallbacks* alloc, VkPipeline* out) {
    auto fn = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(rncDeviceNext(device, "vkCreateGraphicsPipelines"));
    auto result = fn(device, cache, n, info, alloc, out);
    std::lock_guard<std::mutex> guard(deviceLock);
    if (auto* d = find(rncKey(device))) {
        // Partial creation may leave individual non-null handles on failure.
        for (uint32_t i = 0; i < n; ++i)
            if (out[i]) d->pipelines.remember(out[i], result == VK_SUCCESS && eligible(info[i], *d));
    }
    return result;
}

struct Draw {
    bool indexed{};
    uint32_t count{}, first{}, instance{};
    int32_t base{};
    bool append(const Draw& other) {
        if (indexed != other.indexed || instance != other.instance || base != other.base ||
            uint64_t(first) + count != other.first || uint64_t(count) + other.count > UINT32_MAX)
            return false;
        count += other.count;
        return true;
    }
    void emit(VkCommandBuffer cmd) const {
        if (!count) return;
        if (indexed)
            reinterpret_cast<PFN_vkCmdDrawIndexed>(rncNext(cmd, "vkCmdDrawIndexed"))(
                cmd, count, 1, first, base, instance);
        else
            reinterpret_cast<PFN_vkCmdDraw>(rncNext(cmd, "vkCmdDraw"))(cmd, count, 1, first, instance);
    }
};

// One owner per slot. Never evict another recording with a pending draw.
// Untracked or colliding command buffers always go straight to the driver.
struct Recording {
    std::mutex lock;
    VkCommandBuffer owner{};
    void* device{};
    bool ready{};
    Draw pending{};
    uint64_t seen{}, eligible{}, merged{};
};
inline Recording recordings[256];
inline Recording& recording(VkCommandBuffer cmd) {
    return recordings[&detail::slot(cmd) - detail::slots];
}

inline void flush(VkCommandBuffer cmd, bool close = false) {
    auto& r = recording(cmd);
    Draw pending{};
    {
        std::lock_guard<std::mutex> guard(r.lock);
        if (r.owner != cmd) return;
        pending = r.pending;
        r.pending = {};
        if (close) r.owner = VK_NULL_HANDLE;
    }
    pending.emit(cmd);
}

inline VkResult VKAPI_CALL begin(VkCommandBuffer cmd, const VkCommandBufferBeginInfo* info) {
    auto next = enabled() ? detail::begin :
        reinterpret_cast<PFN_vkBeginCommandBuffer>(rncNext(cmd, "vkBeginCommandBuffer"));
    auto result = next(cmd, info);
    auto& r = recording(cmd);
    std::lock_guard<std::mutex> guard(r.lock);
    if (r.owner && r.owner != cmd) return result;
    r.owner = VK_NULL_HANDLE;
    r.pending = {};
    r.ready = false;
    // Secondary recordings require inheritance information. Avoid inherited
    // queries and render state, including extension-specific begin info.
    if (result == VK_SUCCESS && !info->pInheritanceInfo && !info->pNext) {
        std::lock_guard<std::mutex> guardDevice(deviceLock);
        r.device = rncKey(cmd);
        if (find(r.device)) r.owner = cmd;
    }
    return result;
}

inline VkResult VKAPI_CALL end(VkCommandBuffer cmd) {
    flush(cmd, true);
    auto next = enabled() ? detail::end :
        reinterpret_cast<PFN_vkEndCommandBuffer>(rncNext(cmd, "vkEndCommandBuffer"));
    return next(cmd);
}

inline void VKAPI_CALL pipeline(VkCommandBuffer cmd, VkPipelineBindPoint point, VkPipeline handle) {
    flush(cmd);
    auto& r = recording(cmd);
    if (point == VK_PIPELINE_BIND_POINT_GRAPHICS) {
        std::lock_guard<std::mutex> guard(r.lock);
        if (r.owner == cmd) {
            std::lock_guard<std::mutex> guardDevice(deviceLock);
            auto* d = find(r.device);
            r.ready = d && d->pipelines.contains(handle);
        }
    }
    auto next = rncNext(cmd, "vkCmdBindPipeline");
    reinterpret_cast<PFN_vkCmdBindPipeline>(bindLookup("vkCmdBindPipeline", next))(cmd, point, handle);
}

inline bool enqueue(VkCommandBuffer cmd, const Draw& draw, uint32_t instances) {
    auto& r = recording(cmd);
    Draw pending{};
    bool keep = false;
    {
        std::lock_guard<std::mutex> guard(r.lock);
        ++r.seen;
        if (r.owner != cmd) return false;
        keep = r.ready && instances == 1 && draw.count && draw.count % 3 == 0 &&
               uint64_t(draw.first) + draw.count <= UINT32_MAX;
        if (keep) {
            ++r.eligible;
            if (r.pending.count && r.pending.append(draw)) {
                ++r.merged;
                return true;
            }
        }
        pending = r.pending;
        r.pending = keep ? draw : Draw{};
    }
    pending.emit(cmd);
    return keep;
}

inline void VKAPI_CALL draw(VkCommandBuffer cmd, uint32_t count, uint32_t instances,
                            uint32_t first, uint32_t instance) {
    if (!enqueue(cmd, {false, count, first, instance, 0}, instances))
        reinterpret_cast<PFN_vkCmdDraw>(rncNext(cmd, "vkCmdDraw"))(cmd, count, instances, first, instance);
}

inline void VKAPI_CALL indexed(VkCommandBuffer cmd, uint32_t count, uint32_t instances,
                               uint32_t first, int32_t base, uint32_t instance) {
    if (!enqueue(cmd, {true, count, first, instance, base}, instances))
        reinterpret_cast<PFN_vkCmdDrawIndexed>(rncNext(cmd, "vkCmdDrawIndexed"))(
            cmd, count, instances, first, base, instance);
}

// Every other command is a boundary, even a bind another filter may discard.
// After a query or secondary commands, forward the remainder unmodified.
template<const char* Name, typename Fn> struct Boundary;
template<const char* Name, typename Result, typename... Args>
struct Boundary<Name, Result (VKAPI_PTR *)(VkCommandBuffer, Args...)> {
    static Result VKAPI_CALL call(VkCommandBuffer cmd, Args... args) {
        const bool stop = std::strncmp(Name, "vkCmdBeginQuery", 15) == 0 ||
                          std::strncmp(Name, "vkCmdExecute", 12) == 0 ||
                          std::strncmp(Name, "vkCmdBindShaders", 16) == 0;
        flush(cmd, stop);
        auto fn = bindLookup(Name, rncNext(cmd, Name));
        return reinterpret_cast<decltype(&call)>(fn)(cmd, args...);
    }
};
} // namespace rnc::opt::batch

namespace rnc::opt {
inline void created(VkDevice h, const VkDeviceCreateInfo* info, uint32_t version) {
    if (!batch::active() || !batch::supported(info, version)) return;
    std::lock_guard<std::mutex> guard(batch::deviceLock);
    if (auto* d = batch::find(nullptr)) d->id = rncKey(h);
}

inline void destroyed(VkDevice h) {
    if (!batch::active()) return;
    auto id = rncKey(h);
    for (auto& r : batch::recordings) {
        std::lock_guard<std::mutex> guard(r.lock);
        if (r.device == id) { r.owner = VK_NULL_HANDLE; r.pending = {}; }
    }
    std::lock_guard<std::mutex> guard(batch::deviceLock);
    if (auto* d = batch::find(id)) *d = {};
}

inline Stats stats() {
    auto result = bindStats();
    if (batch::active()) for (auto& r : batch::recordings) {
        std::lock_guard<std::mutex> guard(r.lock);
        result.drawsSeen += r.seen;
        result.drawsEligible += r.eligible;
        result.drawsMerged += r.merged;
    }
    return result;
}

inline PFN_vkVoidFunction lookup(const char* name, PFN_vkVoidFunction next) {
    if (!next || !name || !batch::active()) return bindLookup(name, next);
#define RNC_ROUTE(symbol, fn) \
    if (!std::strcmp(name, #symbol)) return reinterpret_cast<PFN_vkVoidFunction>(batch::fn)
    RNC_ROUTE(vkCreateShaderModule, shader);
    RNC_ROUTE(vkCreateGraphicsPipelines, pipelines);
    RNC_ROUTE(vkBeginCommandBuffer, begin);
    RNC_ROUTE(vkEndCommandBuffer, end);
    RNC_ROUTE(vkCmdBindPipeline, pipeline);
    RNC_ROUTE(vkCmdDraw, draw);
    RNC_ROUTE(vkCmdDrawIndexed, indexed);
#undef RNC_ROUTE
#define RNC_COMMAND(symbol) \
    if (!std::strcmp(name, #symbol)) { \
        static constexpr char key[] = #symbol; \
        return reinterpret_cast<PFN_vkVoidFunction>(&batch::Boundary<key, PFN_##symbol>::call); \
    }
#include "BatchCommands.inc"
#undef RNC_COMMAND
    return bindLookup(name, next);
}
} // namespace rnc::opt
