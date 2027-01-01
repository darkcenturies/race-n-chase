#include <windows.h>
#include <vulkan/vk_layer.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "Options.h"
#include "Grade.inc"
#include "../timing/Pacer.h"

PFN_vkVoidFunction rncNext(VkCommandBuffer cmd, const char* name);
#include "../optimization/Binds.h"

namespace {
using namespace rnc::render;
struct Instance {
    VkInstance handle;
    PFN_vkGetInstanceProcAddr next;
};
struct Frame {
    VkSemaphore done{};
    VkBuffer pixels{};
    VkDeviceMemory memory{};
    VkCommandBuffer cmd{};
    VkDescriptorSet set{};
};
struct Chain {
    Options opts;
    VkQueue queue{};
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkDescriptorSetLayout sets{};
    VkCommandPool pool{};
    VkDescriptorPool descriptors{};
    std::vector<Frame> frames;
    bool ready = false;
};
struct Device {
    VkDevice handle{};
    PFN_vkGetDeviceProcAddr next{};
    PFN_vkSetDeviceLoaderData loader{};
    PFN_vkQueuePresentKHR present{};
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR caps{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceMemoryProperties memory{};
    uint32_t maxRange{};
    Options options;
    HANDLE notification{};
    std::unordered_map<VkQueue, uint32_t> compute;
    std::mutex guard;
    std::unordered_map<VkSwapchainKHR, Chain> chains;
    std::atomic<uint64_t> success{}, processed{};
    ~Device() { if (notification) CloseHandle(notification); }
};
std::shared_mutex registry;
std::atomic<uint64_t> deviceEpoch{1};
std::unordered_map<void*, Instance> instances;
std::unordered_map<void*, std::shared_ptr<Device>> devices;

// All dispatchable handles of a logical device share one loader dispatch key.
template<class T> void* key(T handle) {
    void* out;
    std::memcpy(&out,handle,sizeof(out));
    return out;
}
template<class T> std::shared_ptr<Device> findDevice(T handle) {
    std::shared_lock lock(registry);
    auto it = devices.find(key(handle));
    return it != devices.end() ? it->second : nullptr;
}
template<class T> Instance findInstance(T handle) {
    std::shared_lock lock(registry);
    return instances.at(key(handle));
}
template<class T>
T* node(const void* ptr, VkStructureType type, VkLayerFunction function) {
    for (auto p = (T*)ptr; p; p = (T*)p->pNext)
        if (p->sType==type && p->function==function) return p;
    return nullptr;
}
#define DV(name) reinterpret_cast<PFN_vk##name>(d.next(d.handle,"vk" #name))
#define IV(name) reinterpret_cast<PFN_vk##name>(inst.next(inst.handle,"vk" #name))
#define OK(expr) if ((expr)!=VK_SUCCESS) return false

void release(Device& d, Chain& c) {
    auto h = d.handle;
    if (c.pool) DV(DestroyCommandPool)(h,c.pool,nullptr);
    if (c.pipeline) DV(DestroyPipeline)(h,c.pipeline,nullptr);
    if (c.layout) DV(DestroyPipelineLayout)(h,c.layout,nullptr);
    if (c.descriptors) DV(DestroyDescriptorPool)(h,c.descriptors,nullptr);
    if (c.sets) DV(DestroyDescriptorSetLayout)(h,c.sets,nullptr);
    for (auto& f : c.frames) {
        if (f.done) DV(DestroySemaphore)(h,f.done,nullptr);
        if (f.pixels) DV(DestroyBuffer)(h,f.pixels,nullptr);
        if (f.memory) DV(FreeMemory)(h,f.memory,nullptr);
    }
}

bool record(Device& d, Chain& c, Frame& f, VkImage image) {
    VkDevice h=d.handle;
    VkDeviceSize size=VkDeviceSize(c.opts.width)*c.opts.height*4;
    VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    buffer.size=2*size;
    buffer.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    OK(DV(CreateBuffer)(h,&buffer,nullptr,&f.pixels));
    VkMemoryRequirements req;
    DV(GetBufferMemoryRequirements)(h,f.pixels,&req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize=req.size;
    for (; alloc.memoryTypeIndex < d.memory.memoryTypeCount; ++alloc.memoryTypeIndex)
        if ((req.memoryTypeBits & (1u<<alloc.memoryTypeIndex)) &&
            (d.memory.memoryTypes[alloc.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
    if (alloc.memoryTypeIndex == d.memory.memoryTypeCount) return false;
    OK(DV(AllocateMemory)(h,&alloc,nullptr,&f.memory));
    OK(DV(BindBufferMemory)(h,f.pixels,f.memory,0));
    VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    OK(DV(CreateSemaphore)(h,&sem,nullptr,&f.done));
    VkDescriptorSetAllocateInfo sets{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    sets.descriptorPool=c.descriptors;
    sets.descriptorSetCount=1;
    sets.pSetLayouts=&c.sets;
    OK(DV(AllocateDescriptorSets)(h,&sets,&f.set));
    VkDescriptorBufferInfo binding{f.pixels,0,buffer.size};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet=f.set;
    write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo=&binding;
    DV(UpdateDescriptorSets)(h,1,&write,0,nullptr);

    VkCommandBufferAllocateInfo cmds{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmds.commandPool=c.pool;
    cmds.commandBufferCount=1;
    cmds.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    OK(DV(AllocateCommandBuffers)(h,&cmds,&f.cmd));
    if (d.loader) { OK(d.loader(h,f.cmd)); }
    auto cmd=f.cmd;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    OK(DV(BeginCommandBuffer)(cmd,&begin));
    auto barrier=DV(CmdPipelineBarrier);
    constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto compute=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    VkImageMemoryBarrier img{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    img.srcQueueFamilyIndex=img.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    img.image=image;
    img.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    img.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;
    img.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    img.oldLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    img.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,transfer,0,0,nullptr,0,nullptr,1,&img);
    VkBufferImageCopy copy{};
    copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    copy.imageExtent={c.opts.width,c.opts.height,1};
    DV(CmdCopyImageToBuffer)(cmd,image,img.newLayout,f.pixels,1,&copy);
    VkMemoryBarrier mem{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mem.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    mem.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    barrier(cmd,transfer,compute,0,1,&mem,0,nullptr,0,nullptr);
    DV(CmdBindPipeline)(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,c.pipeline);
    DV(CmdBindDescriptorSets)(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,c.layout,0,1,&f.set,0,nullptr);
    DV(CmdPushConstants)(cmd,c.layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Options),&c.opts);
    DV(CmdDispatch)(cmd,(c.opts.width+7)/8,(c.opts.height+7)/8,1);
    mem.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    mem.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    img.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    img.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    img.oldLayout=img.newLayout;
    img.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier(cmd,compute|transfer,transfer,0,1,&mem,0,nullptr,1,&img);
    copy.bufferOffset=size;
    DV(CmdCopyBufferToImage)(cmd,f.pixels,image,img.newLayout,1,&copy);
    img.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    img.dstAccessMask=0;
    img.oldLayout=img.newLayout;
    img.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier(cmd,transfer,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,0,nullptr,1,&img);
    OK(DV(EndCommandBuffer)(cmd));
    return true;
}
bool initialize(Device& d, Chain& c, VkSwapchainKHR swap, uint32_t family) {
    auto h=d.handle;
    auto get=DV(GetSwapchainImagesKHR);
    uint32_t count=0;
    OK(get(h,swap,&count,nullptr));
    if (!count) return false;
    std::vector<VkImage> images(count);
    OK(get(h,swap,&count,images.data()));
    c.frames.resize(count);
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.queueFamilyIndex=family;
    OK(DV(CreateCommandPool)(h,&pool,nullptr,&c.pool));
    VkDescriptorPoolSize sizes{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,count};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets=count;
    dp.poolSizeCount=1;
    dp.pPoolSizes=&sizes;
    OK(DV(CreateDescriptorPool)(h,&dp,nullptr,&c.descriptors));
    VkDescriptorSetLayoutBinding buf{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount=1;
    layout.pBindings=&buf;
    OK(DV(CreateDescriptorSetLayout)(h,&layout,nullptr,&c.sets));
    VkPushConstantRange constants{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Options)};
    VkPipelineLayoutCreateInfo pipeline{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipeline.pushConstantRangeCount=1;
    pipeline.pPushConstantRanges=&constants;
    pipeline.setLayoutCount=1;
    pipeline.pSetLayouts=&c.sets;
    OK(DV(CreatePipelineLayout)(h,&pipeline,nullptr,&c.layout));
    VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    shader.codeSize=sizeof(rncShader);
    shader.pCode=rncShader;
    VkShaderModule module{};
    OK(DV(CreateShaderModule)(h,&shader,nullptr,&module));
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module=module;
    info.stage.pName="main";
    info.layout=c.layout;
    auto result=DV(CreateComputePipelines)(h,VK_NULL_HANDLE,1,&info,nullptr,&c.pipeline);
    DV(DestroyShaderModule)(h,module,nullptr);
    OK(result);
    for (uint32_t i=0;i<count;++i)
        if (!record(d,c,c.frames[i],images[i])) return false;
    return true;
}
#undef OK

VkResult VKAPI_CALL createChain(VkDevice h, const VkSwapchainCreateInfoKHR* info,
                                const VkAllocationCallbacks* alloc, VkSwapchainKHR* out) {
    auto state=findDevice(h);
    auto& d=*state;
    auto create=DV(CreateSwapchainKHR);
    auto fmt=info->imageFormat;
    auto size=info->imageExtent;
    bool bgra=fmt==VK_FORMAT_B8G8R8A8_UNORM || fmt==VK_FORMAT_B8G8R8A8_SRGB;
    constexpr VkImageUsageFlags transfer=VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkSurfaceCapabilitiesKHR caps;
    if (!d.options.enabled() || d.compute.empty() || !d.caps ||
        (!bgra && fmt!=VK_FORMAT_R8G8B8A8_UNORM && fmt!=VK_FORMAT_R8G8B8A8_SRGB) ||
        info->imageArrayLayers!=1 || (info->flags & VK_SWAPCHAIN_CREATE_PROTECTED_BIT_KHR) ||
        info->imageColorSpace!=VK_COLOR_SPACE_SRGB_NONLINEAR_KHR ||
        uint64_t(size.width)*size.height*8>d.maxRange ||
        d.caps(d.physical,info->surface,&caps)!=VK_SUCCESS ||
        (caps.supportedUsageFlags & transfer)!=transfer)
        return create(h,info,alloc,out);
    auto modified=*info;
    modified.imageUsage |= transfer;
    auto result=create(h,&modified,alloc,out);
    if (result==VK_SUCCESS) {
        std::lock_guard lock(d.guard);
        auto& p=d.chains[*out].opts;
        p=d.options;
        p.width=size.width;
        p.height=size.height;
        p.bgra=bgra;
    }
    return result;
}

void VKAPI_CALL destroyChain(VkDevice h,VkSwapchainKHR swap,const VkAllocationCallbacks* allocator) {
    auto state=findDevice(h);
    auto& d=*state;
    {
        std::lock_guard lock(d.guard);
        auto it=d.chains.find(swap);
        if (it!=d.chains.end()) {
            // The application must have completed swapchain use before destruction.
            release(d,it->second);
            d.chains.erase(it);
        }
    }
    DV(DestroySwapchainKHR)(h,swap,allocator);
}

VkResult VKAPI_CALL queuePresent(VkQueue queue,const VkPresentInfoKHR* scene) {
    auto state=findDevice(queue);
    if (!state) return VK_ERROR_INITIALIZATION_FAILED;
    auto& d=*state;
    VkPresentInfoKHR shown=*scene;
    VkSemaphore done{};
    if (d.options.enabled() && scene->swapchainCount==1 && scene->waitSemaphoreCount<=32) {
        std::lock_guard lock(d.guard);
        auto family=d.compute.find(queue);
        auto link=d.chains.find(scene->pSwapchains[0]);
        if (family!=d.compute.end() && link!=d.chains.end()) {
            Chain& c=link->second;
            if (!c.queue) {
                c.queue=queue;
                c.ready=initialize(d,c,link->first,family->second);
                if (!c.ready) { release(d,c); c=Chain{}; c.queue=queue; }
            }
            if (c.ready && queue==c.queue && scene->pImageIndices[0]<c.frames.size()) {
                auto& f=c.frames[scene->pImageIndices[0]];
                VkPipelineStageFlags stages[32];
                for (auto& mask : stages) mask=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
                VkSubmitInfo run{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                run.waitSemaphoreCount=scene->waitSemaphoreCount;
                run.pWaitSemaphores=scene->pWaitSemaphores;
                run.pWaitDstStageMask=stages;
                run.commandBufferCount=1;
                run.pCommandBuffers=&f.cmd;
                run.signalSemaphoreCount=1;
                run.pSignalSemaphores=&f.done;
                // Reuse is indexed by the acquired image, never by CPU frame number.
                // Reacquiring that image guarantees its last present has consumed done.
                auto result=DV(QueueSubmit)(queue,1,&run,VK_NULL_HANDLE);
                if (result!=VK_SUCCESS) return result;
                done=f.done;
                shown.waitSemaphoreCount=1;
                shown.pWaitSemaphores=&done;
                ++d.processed;
            }
        }
    }
    rnc::timing::pace();
    auto result=d.present(queue,&shown);
    if (result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR) {
        ++d.success;
        if (d.notification) ReleaseSemaphore(d.notification,1,nullptr);
    }
    return result;
}

VkResult VKAPI_CALL createInstance(const VkInstanceCreateInfo* info,const VkAllocationCallbacks* alloc,VkInstance* out) {
    auto link=node<VkLayerInstanceCreateInfo>(info->pNext,VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO,VK_LAYER_LINK_INFO);
    if (!link || !link->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    auto next=link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    link->u.pLayerInfo=link->u.pLayerInfo->pNext;
    auto create=reinterpret_cast<PFN_vkCreateInstance>(next(nullptr,"vkCreateInstance"));
    auto result=create(info,alloc,out);
    if (result==VK_SUCCESS) {
        std::unique_lock lock(registry);
        instances.emplace(key(*out),Instance{*out,next});
    }
    return result;
}
void VKAPI_CALL destroyInstance(VkInstance h,const VkAllocationCallbacks* alloc) {
    if (!h) return;
    auto inst=findInstance(h);
    { std::unique_lock lock(registry); instances.erase(key(h)); }
    IV(DestroyInstance)(h,alloc);
}

VkResult VKAPI_CALL createDevice(VkPhysicalDevice physical,const VkDeviceCreateInfo* info,
                                 const VkAllocationCallbacks* alloc,VkDevice* out) {
    auto inst=findInstance(physical);
    auto link=node<VkLayerDeviceCreateInfo>(info->pNext,VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO,VK_LAYER_LINK_INFO);
    if (!link || !link->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    auto data=node<VkLayerDeviceCreateInfo>(info->pNext,VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO,VK_LOADER_DATA_CALLBACK);
    auto state=std::make_shared<Device>();
    auto& d=*state;
    d.loader=data ? data->u.pfnSetDeviceLoaderData : nullptr;
    auto next=link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    d.next=link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    link->u.pLayerInfo=link->u.pLayerInfo->pNext;
    auto create=reinterpret_cast<PFN_vkCreateDevice>(next(inst.handle,"vkCreateDevice"));
    auto result=create(physical,info,alloc,out);
    if (result!=VK_SUCCESS) return result;
    d.handle=*out;
    d.physical=physical;
    d.present=DV(QueuePresentKHR);
    wchar_t signal[512]{};
    auto n=GetEnvironmentVariableW(L"RNC_PRESENT_EVENT",signal,512);
    if (n && n<512) d.notification=OpenSemaphoreW(SEMAPHORE_MODIFY_STATE,FALSE,signal);
    char grade[128]{},glow[128]{};
    if (GetEnvironmentVariableA("RNC_RENDER_GRADE",grade,128)>=128) grade[0]=0;
    if (GetEnvironmentVariableA("RNC_RENDER_GLOW",glow,128)>=128) glow[0]=0;
    d.options=settings(grade,glow);
    if (d.options.enabled()) {
        d.caps=IV(GetPhysicalDeviceSurfaceCapabilitiesKHR);
        VkPhysicalDeviceProperties props;
        IV(GetPhysicalDeviceProperties)(physical,&props);
        d.maxRange=props.limits.maxStorageBufferRange;
        IV(GetPhysicalDeviceMemoryProperties)(physical,&d.memory);
        uint32_t count=0;
        auto get=IV(GetPhysicalDeviceQueueFamilyProperties);
        get(physical,&count,nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        get(physical,&count,families.data());
        for (uint32_t i=0;i<info->queueCreateInfoCount;++i) {
            auto& q=info->pQueueCreateInfos[i];
            if (q.flags || q.queueFamilyIndex>=count ||
                !(families[q.queueFamilyIndex].queueFlags & VK_QUEUE_COMPUTE_BIT)) continue;
            for (uint32_t j=0;j<q.queueCount;++j) {
                VkQueue queue{};
                DV(GetDeviceQueue)(d.handle,q.queueFamilyIndex,j,&queue);
                if (queue) d.compute.emplace(queue,q.queueFamilyIndex);
            }
        }
    }
    std::unique_lock lock(registry);
    devices.emplace(key(*out),state);
    return result;
}

void VKAPI_CALL destroyDevice(VkDevice h,const VkAllocationCallbacks* alloc) {
    if (!h) return;
    auto state=findDevice(h);
    auto& d=*state;
    for (auto& item : d.chains) release(d,item.second);
    wchar_t file[32768];
    auto n=GetEnvironmentVariableW(L"RNC_RENDER_LOG",file,32768);
    FILE* log=nullptr;
    if (n && n<32768 && !_wfopen_s(&log,file,L"a")) {
        auto stats=rnc::opt::stats();
        std::fprintf(log,"presents=%llu processed=%llu index=%llu/%llu vertex=%llu/%llu "
                         "descriptor=%llu/%llu viewport=%llu/%llu scissor=%llu/%llu\n",
            d.success.load(),d.processed.load(),stats.indexSkipped,stats.indexSeen,
            stats.vertexSkipped,stats.vertexSeen,stats.descriptorSkipped,stats.descriptorSeen,
            stats.viewportSkipped,stats.viewportSeen,stats.scissorSkipped,stats.scissorSeen);
        std::fclose(log);
    }
    {
        std::unique_lock lock(registry);
        devices.erase(key(h));
        deviceEpoch.fetch_add(1,std::memory_order_release);
    }
    DV(DestroyDevice)(h,alloc);
}

#define HOOK(token,func) if (std::strcmp(name,#token)==0) return reinterpret_cast<PFN_vkVoidFunction>(func)
PFN_vkVoidFunction lookup(const char* name,PFN_vkVoidFunction next) {
    if (!next) return nullptr;
    HOOK(vkCreateSwapchainKHR,createChain);
    HOOK(vkDestroySwapchainKHR,destroyChain);
    HOOK(vkQueuePresentKHR,queuePresent);
    HOOK(vkDestroyDevice,destroyDevice);
    return rnc::opt::lookup(name,next);
}
} // namespace

PFN_vkVoidFunction rncNext(VkCommandBuffer cmd, const char* name) {
    // Bind wrappers pass static literals. Avoid a registry lock and a loader
    // lookup on every draw. Discard addresses if a device handle was recycled.
    struct Dispatch {
        void* deviceKey;
        uint64_t epoch;
        struct Entry { const char* name; PFN_vkVoidFunction fn; } entries[128];
    };
    thread_local Dispatch cache{};
    const auto epoch=deviceEpoch.load(std::memory_order_acquire);
    const auto id=key(cmd);
    if (cache.deviceKey!=id || cache.epoch!=epoch)
        cache=Dispatch{id,epoch,{}};
    auto& entry=cache.entries[(reinterpret_cast<uintptr_t>(name)>>2) % 128];
    if (entry.name==name) return entry.fn;
    auto state=findDevice(cmd);
    if (!state) return nullptr;
    entry={name,state->next(state->handle,name)};
    return entry.fn;
}

extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice h,const char* name) {
    HOOK(vkGetDeviceProcAddr,vkGetDeviceProcAddr);
    if (!h) return nullptr;
    auto state=findDevice(h);
    return state ? lookup(name,state->next(h,name)) : nullptr;
}

extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance h,const char* name) {
    HOOK(vkGetInstanceProcAddr,vkGetInstanceProcAddr);
    HOOK(vkGetDeviceProcAddr,vkGetDeviceProcAddr);
    HOOK(vkCreateInstance,createInstance);
    HOOK(vkCreateDevice,createDevice);
    HOOK(vkDestroyInstance,destroyInstance);
    if (!h) return nullptr;
    auto inst=findInstance(h);
    return lookup(name,inst.next(h,name));
}
