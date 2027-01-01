#include "Binds.h"

#include <vector>
#include <cstdio>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed line %d: %s\n", __LINE__, #test); return 1; } } while (false)

namespace {
template<class T> T token(uintptr_t n) { return reinterpret_cast<T>(n); }
VkDevice device = token<VkDevice>(1);
VkCommandBuffer a = token<VkCommandBuffer>(16);
VkCommandBuffer b = token<VkCommandBuffer>(32);
VkPipeline pipe = token<VkPipeline>(64);
VkShaderModule module = token<VkShaderModule>(128);
std::vector<uint32_t> logbook;

VkResult VKAPI_CALL begin(VkCommandBuffer, const VkCommandBufferBeginInfo*) { return VK_SUCCESS; }
VkResult VKAPI_CALL end(VkCommandBuffer) { logbook.push_back(90); return VK_SUCCESS; }
void VKAPI_CALL draw(VkCommandBuffer, uint32_t n, uint32_t instances, uint32_t first, uint32_t) {
    logbook.push_back(n + first * 100 + instances * 10000);
}
void VKAPI_CALL indexed(VkCommandBuffer, uint32_t n, uint32_t, uint32_t, int32_t, uint32_t) {
    logbook.push_back(n);
}
void VKAPI_CALL bind(VkCommandBuffer, VkPipelineBindPoint, VkPipeline) { logbook.push_back(91); }
void VKAPI_CALL query(VkCommandBuffer, VkQueryPool, uint32_t, VkQueryControlFlags) { logbook.push_back(92); }
void VKAPI_CALL barrier(VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags,
                         uint32_t, const VkMemoryBarrier*, uint32_t, const VkBufferMemoryBarrier*,
                         uint32_t, const VkImageMemoryBarrier*) { logbook.push_back(93); }
void VKAPI_CALL indexBuffer(VkCommandBuffer, VkBuffer, VkDeviceSize, VkIndexType) { logbook.push_back(94); }
VkResult VKAPI_CALL shader(VkDevice, const VkShaderModuleCreateInfo*, const VkAllocationCallbacks*, VkShaderModule* out) {
    *out = module;
    return VK_SUCCESS;
}
VkResult VKAPI_CALL pipelines(VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo*,
                             const VkAllocationCallbacks*, VkPipeline* out) {
    *out = pipe;
    return VK_SUCCESS;
}
}

void* rncKey(VkDevice h) { return h; }
void* rncKey(VkCommandBuffer) { return device; }
PFN_vkVoidFunction rncNext(VkCommandBuffer, const char* name) {
#define MOCK(symbol, fn) if (!std::strcmp(#symbol, name)) return reinterpret_cast<PFN_vkVoidFunction>(fn)
    MOCK(vkCreateShaderModule, shader);
    MOCK(vkCreateGraphicsPipelines, pipelines);
    MOCK(vkBeginCommandBuffer, begin);
    MOCK(vkEndCommandBuffer, end);
    MOCK(vkCmdDraw, draw);
    MOCK(vkCmdDrawIndexed, indexed);
    MOCK(vkCmdBindPipeline, bind);
    MOCK(vkCmdPipelineBarrier, barrier);
    MOCK(vkCmdBeginQuery, query);
    MOCK(vkCmdBindIndexBuffer, indexBuffer);
#undef MOCK
    return nullptr;
}
PFN_vkVoidFunction rncDeviceNext(VkDevice, const char* name) { return rncNext(a, name); }

int main(int argc, char** argv) {
    using namespace rnc::opt;
    bool disabled = argc > 1 && !std::strcmp(argv[1], "disabled");
    bool binds = argc > 1 && !std::strcmp(argv[1], "binds");
    SetEnvironmentVariableA("RNC_VK_BATCH", disabled ? nullptr : "1");
    SetEnvironmentVariableA("RNC_VK_BINDS", binds ? "1" : nullptr);
    auto next = rncNext(a, "vkCmdDraw");
    CHECK(lookup("vkCmdDraw", nullptr) == nullptr);
    CHECK(lookup("vkUnknown", next) == next);
    if (disabled) {
        CHECK(lookup("vkCmdDraw", next) == next);
        CHECK(lookup("vkCmdPipelineBarrier", next) == next);
        return 0;
    }
#define PROC(symbol) reinterpret_cast<PFN_##symbol>(lookup(#symbol, rncNext(a, #symbol)))
    VkDeviceCreateInfo dev{};
    const char* ext = "VK_UNKNOWN_commands";
    dev.enabledExtensionCount = 1;
    dev.ppEnabledExtensionNames = &ext;
    CHECK(!batch::supported(&dev, VK_API_VERSION_1_3));
    ext = "VK_KHR_swapchain";
    CHECK(!batch::supported(&dev, VK_MAKE_API_VERSION(0, 1, 4, 0)));
    CHECK(batch::supported(&dev, VK_API_VERSION_1_3));
    created(device, &dev, VK_API_VERSION_1_3);

    // Parser fixtures, no GPU or shader compiler involved.
    uint32_t words[]{0x07230203, 0x10000, 0, 10, 0, (2u << 16) | 17, 1, (4u << 16) | 71, 2, 11, 7};
    VkShaderModuleCreateInfo code{};
    code.pCode = words;
    code.codeSize = sizeof words;
    CHECK(!batch::plainShader(code)); // PrimitiveId
    words[10] = 4424;
    CHECK(!batch::plainShader(code)); // BaseVertex
    words[10] = 4426;
    CHECK(!batch::plainShader(code)); // DrawIndex
    words[10] = 0;
    CHECK(batch::plainShader(code));
    words[7] = (4u << 16) | 99;
    CHECK(!batch::plainShader(code)); // OpImageWrite
    words[7] = (4u << 16) | 59;
    words[10] = 12;
    CHECK(!batch::plainShader(code)); // StorageBuffer
    words[7] = (4u << 16) | 71;
    words[10] = 0;
    code.codeSize -= 4;
    CHECK(!batch::plainShader(code));
    code.codeSize += 4;
    PROC(vkCreateShaderModule)(device, &code, nullptr, &module);
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[0].module = stages[1].module = module;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkGraphicsPipelineCreateInfo graphics{};
    graphics.stageCount = 2;
    graphics.pStages = stages;
    graphics.pInputAssemblyState = &ia;
    auto create = [&] { PROC(vkCreateGraphicsPipelines)(device, VK_NULL_HANDLE, 1, &graphics, nullptr, &pipe); };
    create();
    VkCommandBufferBeginInfo info{};
    auto start = [&](VkCommandBuffer cmd) {
        PROC(vkBeginCommandBuffer)(cmd, &info);
        PROC(vkCmdBindPipeline)(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    };
    auto direct = PROC(vkCmdDraw);
    auto index = PROC(vkCmdDrawIndexed);
    auto finish = PROC(vkEndCommandBuffer);
    start(a);
    direct(a, 3, 1, 0, 0);
    direct(a, 6, 1, 3, 0);
    PROC(vkCmdPipelineBarrier)(a, 0, 0, 0, 0, nullptr, 0, nullptr, 0, nullptr);
    index(a, 3, 1, 0, -5, 0);
    index(a, 3, 1, 3, -5, 0);
    index(a, 3, 1, 6, 0, 0);
    index(a, 3, 1, 9, 0, 1);
    index(a, 3, 1, 15, 0, 1);
    direct(a, 3, 2, 0, 0);
    finish(a);
    CHECK(logbook == std::vector<uint32_t>({91,10009,93,6,3,3,3,20003,90}));
    CHECK(stats().drawsMerged == 2 && stats().drawsEligible == 7 && stats().drawsSeen == 8);
    logbook.clear();
    start(b);
    index(b, 3, 1, 0, 0, 0);
    auto ib = PROC(vkCmdBindIndexBuffer);
    ib(b, token<VkBuffer>(8), 0, VK_INDEX_TYPE_UINT16);
    ib(b, token<VkBuffer>(8), 0, VK_INDEX_TYPE_UINT16);
    CHECK(stats().indexSkipped == (binds ? 1u : 0u));
    PROC(vkCmdBeginQuery)(b, VK_NULL_HANDLE, 0, 0);
    index(b, 3, 1, 3, 0, 0);
    index(b, 3, 1, 6, 0, 0);
    finish(b);
    CHECK(stats().drawsMerged == 2);
    auto passthrough = [&] {
        logbook.clear();
        start(a);
        index(a, 3, 1, 0, 0, 0);
        index(a, 3, 1, 3, 0, 0);
        finish(a);
        return logbook == std::vector<uint32_t>({91,3,3,90});
    };
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    create();
    CHECK(passthrough());
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    ia.primitiveRestartEnable = VK_TRUE;
    create();
    CHECK(passthrough());
    ia.primitiveRestartEnable = VK_FALSE;
    VkDynamicState topology = VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY;
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.dynamicStateCount = 1;
    dyn.pDynamicStates = &topology;
    graphics.pDynamicState = &dyn;
    create();
    CHECK(passthrough());
    graphics.pDynamicState = nullptr;
    create();
    VkCommandBufferInheritanceInfo inheritance{};
    info.pInheritanceInfo = &inheritance;
    CHECK(passthrough());
    info.pInheritanceInfo = nullptr;
    words[10] = 7;
    PROC(vkCreateShaderModule)(device, &code, nullptr, &module);
    create();
    CHECK(passthrough()); // Numeric handles recycled for an unsafe shader.
    words[10] = 0;
    PROC(vkCreateShaderModule)(device, &code, nullptr, &module);
    create();
    logbook.clear();
    start(a);
    index(a, 3, 1, 0, 0, 0);
    start(b);
    index(b, 3, 1, 3, 0, 0);
    finish(b);
    index(a, 3, 1, 3, 0, 0);
    finish(a);
    CHECK(logbook == std::vector<uint32_t>({91,91,3,90,6,90}));
    destroyed(device);
    CHECK(passthrough());
    ext = "VK_UNKNOWN_commands";
    created(device, &dev, VK_API_VERSION_1_3);
    PROC(vkCreateShaderModule)(device, &code, nullptr, &module);
    create();
    CHECK(passthrough());
    return 0;
}
