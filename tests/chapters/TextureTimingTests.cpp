// Windowless test for the real Vulkan query pool and frame-slot rollover.
#include <vulkan/vulkan.h>
#include "TextureDevice.h"
#include <cstdio>
#include <vector>

using namespace rnc::texture;
#define CHECK(request) do { if (!(request)) { \
    std::fprintf(stderr,"timing check failed on line %d: %s\n",__LINE__,#request); return 1; \
} } while (0)
#define VK(request) CHECK((request)==VK_SUCCESS)
static int requested;
int RncDisplayAnisotropy() { return requested; }

int main() {
    VkInstanceCreateInfo ci{};
    ci.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    VkInstance instance{};
    VK(vkCreateInstance(&ci,nullptr,&instance));
    uint32_t count=0;
    VK(vkEnumeratePhysicalDevices(instance,&count,nullptr));
    CHECK(count);
    std::vector<VkPhysicalDevice> devices(count);
    VK(vkEnumeratePhysicalDevices(instance,&count,devices.data()));
    auto gpu=devices[0];
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceProperties(gpu,&props);
    vkGetPhysicalDeviceFeatures(gpu,&supported);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,families.data());
    unsigned family=0;
    while (family<count && (!(families[family].queueFlags&VK_QUEUE_GRAPHICS_BIT) ||
           !families[family].timestampValidBits)) ++family;
    CHECK(family<count && supported.samplerAnisotropy);
    const auto bits=families[family].timestampValidBits;
    const float priority=1;
    VkDeviceQueueCreateInfo q{};
    q.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    q.queueCount=1;
    q.queueFamilyIndex=family;
    q.pQueuePriorities=&priority;
    VkPhysicalDeviceFeatures features{};
    features.samplerAnisotropy=VK_TRUE;
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.pEnabledFeatures=&features;
    deviceInfo.pQueueCreateInfos=&q;
    deviceInfo.queueCreateInfoCount=1;
    VkDevice device{};
    VK(vkCreateDevice(gpu,&deviceInfo,nullptr,&device));
    VkQueue queue{};
    vkGetDeviceQueue(device,family,0,&queue);
    Filter filter;
    Timing<2> timing;
    configure(filter,gpu,props,true);
    timing.open(device,bits,filter);
    CHECK(!timing.pool && !filter.value());
    requested=16;
    configure(filter,gpu,props,true);
    CHECK(filter.needsTiming());
    timing.open(device,0,filter);
    CHECK(!timing.pool);
    timing.open(device,bits,filter);
    CHECK(timing.pool);
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex=family;
    VkCommandPool pool{};
    VK(vkCreateCommandPool(device,&poolInfo,nullptr,&pool));
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool=pool;
    alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount=2;
    VkCommandBuffer commands[2]{};
    VK(vkAllocateCommandBuffers(device,&alloc,commands));
    VkFence fences[2]{};
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags=VK_FENCE_CREATE_SIGNALED_BIT;
    for (auto& f:fences) VK(vkCreateFence(device,&fenceInfo,nullptr,&f));
    VkCommandBufferBeginInfo begin{};
    begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    VkSubmitInfo submit{};
    submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount=1;
    for (unsigned i=0; i<10; ++i) {
        const auto slot=i%2;
        VK(vkWaitForFences(device,1,&fences[slot],VK_TRUE,5000000000ull));
        timing.read(device,slot,props.limits.timestampPeriod,filter);
        CHECK(!timing.written[slot]);
        if (i>=8) continue;
        VK(vkResetFences(device,1,&fences[slot]));
        auto cmd=commands[slot];
        VK(vkBeginCommandBuffer(cmd,&begin));
        timing.begin(cmd,slot);
        const bool present=i!=3;
        timing.end(cmd,slot,present);
        CHECK(timing.written[slot]==present);
        VK(vkEndCommandBuffer(cmd));
        submit.pCommandBuffers=&cmd;
        VK(vkQueueSubmit(queue,1,&submit,fences[slot]));
    }
    CHECK(filter.average>0.);
    std::printf("%s: %u timestamp bits, %ux sampling, slots and split-frame reset passed\n",
                props.deviceName,bits,filter.value());
    timing.close(device);
    CHECK(!timing.pool);
    for (auto f:fences) vkDestroyFence(device,f,nullptr);
    vkDestroyCommandPool(device,pool,nullptr);
    vkDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
}
