#include "Binds.h"

#include <atomic>
#include <cstdio>
#include <thread>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "Failed line %d: %s\n", __LINE__, #test); return 1; } } while (false)

namespace {
std::atomic<int> calls[2]{};
std::atomic<int> resets{};
VkCommandBuffer a = reinterpret_cast<VkCommandBuffer>(uintptr_t(0x10));
VkCommandBuffer b = reinterpret_cast<VkCommandBuffer>(uintptr_t(0x20));
bool failBegin{};

VkResult VKAPI_CALL begin(VkCommandBuffer, const VkCommandBufferBeginInfo*) {
    return failBegin ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}
VkResult VKAPI_CALL end(VkCommandBuffer) { return VK_SUCCESS; }
void VKAPI_CALL indexA(VkCommandBuffer, VkBuffer, VkDeviceSize, VkIndexType) { ++calls[0]; }
void VKAPI_CALL indexB(VkCommandBuffer, VkBuffer, VkDeviceSize, VkIndexType) { ++calls[1]; }
void VKAPI_CALL vertex(VkCommandBuffer, uint32_t, uint32_t, const VkBuffer*, const VkDeviceSize*) {}
void VKAPI_CALL descriptor(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout, uint32_t, uint32_t,
                           const VkDescriptorSet*, uint32_t, const uint32_t*) {}
void VKAPI_CALL viewport(VkCommandBuffer, uint32_t, uint32_t, const VkViewport*) {}
void VKAPI_CALL scissor(VkCommandBuffer, uint32_t, uint32_t, const VkRect2D*) {}
void VKAPI_CALL pipeline(VkCommandBuffer, VkPipelineBindPoint, VkPipeline) { ++resets; }
void VKAPI_CALL execute(VkCommandBuffer, uint32_t, const VkCommandBuffer*) { ++resets; }
void VKAPI_CALL index2(VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, VkIndexType) { ++resets; }
} // namespace

PFN_vkVoidFunction rncNext(VkCommandBuffer cmd, const char* name) {
#define MOCK(symbol, fn) if (!std::strcmp(#symbol, name)) return reinterpret_cast<PFN_vkVoidFunction>(fn)
    MOCK(vkBeginCommandBuffer, begin);
    MOCK(vkEndCommandBuffer, end);
    MOCK(vkCmdBindIndexBuffer, cmd == a ? indexA : indexB);
    MOCK(vkCmdBindVertexBuffers, vertex);
    MOCK(vkCmdBindDescriptorSets, descriptor);
    MOCK(vkCmdSetViewport, viewport);
    MOCK(vkCmdSetScissor, scissor);
    MOCK(vkCmdBindPipeline, pipeline);
    MOCK(vkCmdExecuteCommands, execute);
    MOCK(vkCmdBindIndexBuffer2KHR, index2);
#undef MOCK
    return nullptr;
}

int main(int argc, char**) {
    using namespace rnc::opt;
    const bool disabled = argc > 1;
    SetEnvironmentVariableA("RNC_VK_BINDS", disabled ? nullptr : "1");
    auto next = rncNext(a, "vkCmdBindIndexBuffer");
    CHECK(lookup("vkCmdDraw", next) == next);
    CHECK(lookup("vkCmdBindIndexBuffer", nullptr) == nullptr);
    if (disabled) {
        CHECK(lookup("vkCmdBindIndexBuffer", next) == next);
        CHECK(lookup("vkBeginCommandBuffer", next) == next);
        CHECK(lookup("vkCmdExecuteCommands", next) == next);
        return 0;
    }
#define PROC(symbol) reinterpret_cast<PFN_##symbol>(lookup(#symbol, rncNext(a, #symbol)))
    auto start = PROC(vkBeginCommandBuffer);
    auto bind = PROC(vkCmdBindIndexBuffer);
    auto buf = reinterpret_cast<VkBuffer>(uintptr_t(64));
    auto index = [&](VkCommandBuffer cmd) { bind(cmd, buf, 0, VK_INDEX_TYPE_UINT16); };
    index(a);
    index(a);
    CHECK(calls[0] == 2); // No recording observed.
    CHECK(start(a, nullptr) == VK_SUCCESS && start(b, nullptr) == VK_SUCCESS);
    index(a);
    index(b);
    std::thread worker([&] { index(a); });
    worker.join();
    index(b);
    CHECK(calls[0] == 3 && calls[1] == 1);
    bind(a, buf, 2, VK_INDEX_TYPE_UINT16);
    bind(a, buf, 2, VK_INDEX_TYPE_UINT32);
    CHECK(calls[0] == 5 && stats().indexSkipped == 2);
    PROC(vkCmdBindIndexBuffer2KHR)(a, buf, 0, 64, VK_INDEX_TYPE_UINT16);
    bind(a, buf, 2, VK_INDEX_TYPE_UINT32);
    CHECK(calls[0] == 6 && resets == 1);
    PROC(vkEndCommandBuffer)(a);
    failBegin = true;
    CHECK(start(a, nullptr) != VK_SUCCESS);
    index(a);
    index(a);
    CHECK(calls[0] == 8);
    failBegin = false;
    start(a, nullptr);
    VkDeviceSize offset = 0;
    auto vertexBind = PROC(vkCmdBindVertexBuffers);
    vertexBind(a, 0, 1, &buf, &offset);
    vertexBind(a, 0, 1, &buf, &offset);
    vertexBind(a, 1, 1, &buf, &offset);
    offset = 128;
    vertexBind(a, 0, 1, &buf, &offset);
    CHECK(stats().vertexSeen == 4 && stats().vertexSkipped == 1);

    VkDescriptorSet set = reinterpret_cast<VkDescriptorSet>(uintptr_t(128));
    VkPipelineLayout layout = reinterpret_cast<VkPipelineLayout>(uintptr_t(32));
    uint32_t offsets[9]{};
    auto desc = [&](uint32_t count) {
        PROC(vkCmdBindDescriptorSets)(a, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, count, offsets);
    };
    desc(2);
    desc(2);
    offsets[1] = 256;
    desc(2);
    desc(1);
    desc(9); // Untracked, invalidates hints.
    desc(1);
    layout = reinterpret_cast<VkPipelineLayout>(uintptr_t(64));
    desc(1);
    CHECK(stats().descriptorSeen == 7 && stats().descriptorSkipped == 1);
    VkViewport vp{0, 0, 100, 100, 0, 1};
    VkRect2D rect{{0, 0}, {100, 100}};
    auto rectangles = [&] {
        PROC(vkCmdSetViewport)(a, 0, 1, &vp);
        PROC(vkCmdSetScissor)(a, 0, 1, &rect);
    };
    rectangles();
    rectangles();
    PROC(vkCmdBindPipeline)(a, VK_PIPELINE_BIND_POINT_GRAPHICS, VK_NULL_HANDLE);
    rectangles();
    desc(1);
    PROC(vkCmdExecuteCommands)(a, 1, &b);
    rectangles();
    desc(1);
    CHECK(resets == 3 && stats().descriptorSkipped == 2);
    CHECK(stats().viewportSkipped == 1 && stats().scissorSkipped == 1);
    CHECK(stats().viewportSeen == 4 && stats().scissorSeen == 4);

    // Direct-mapped collision must drop the older hints, never reuse them.
    const auto collision = reinterpret_cast<VkCommandBuffer>(uintptr_t(0x100000010ull));
    start(a, nullptr);
    index(a);
    start(collision, nullptr);
    index(collision);
    int baseline = calls[0];
    index(a);
    CHECK(calls[0] == baseline + 1);
    return 0;
}
