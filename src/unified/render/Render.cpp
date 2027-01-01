#include <windows.h>
#include <vulkan/vk_layer.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include "../timing/Pacer.h"

PFN_vkVoidFunction rncNext(VkCommandBuffer cmd, const char* name);
PFN_vkVoidFunction rncDeviceNext(VkDevice h, const char* name);
void* rncKey(VkDevice h);
void* rncKey(VkCommandBuffer cmd);
#include "../optimization/Binds.h"

namespace {
struct Instance {
    VkInstance handle;
    PFN_vkGetInstanceProcAddr next;
    uint32_t apiVersion;
};
struct Device {
    VkDevice handle{};
    PFN_vkGetDeviceProcAddr next{};
    PFN_vkQueuePresentKHR present{};
    HANDLE notification{};
    std::atomic<uint64_t> success{};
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
VkResult VKAPI_CALL queuePresent(VkQueue queue,const VkPresentInfoKHR* scene) {
    auto state=findDevice(queue);
    if (!state) return VK_ERROR_INITIALIZATION_FAILED;
    auto& d=*state;
    rnc::timing::pace();
    auto result=d.present(queue,scene);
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
        const auto version=info->pApplicationInfo ? info->pApplicationInfo->apiVersion : 0;
        instances.emplace(key(*out),Instance{*out,next,version ? version : VK_API_VERSION_1_0});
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
    auto state=std::make_shared<Device>();
    auto& d=*state;
    auto next=link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    d.next=link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    link->u.pLayerInfo=link->u.pLayerInfo->pNext;
    auto create=reinterpret_cast<PFN_vkCreateDevice>(next(inst.handle,"vkCreateDevice"));
    auto result=create(physical,info,alloc,out);
    if (result!=VK_SUCCESS) return result;
    d.handle=*out;
    d.present=DV(QueuePresentKHR);
    wchar_t signal[512]{};
    auto n=GetEnvironmentVariableW(L"RNC_PRESENT_EVENT",signal,512);
    if (n && n<512) d.notification=OpenSemaphoreW(SEMAPHORE_MODIFY_STATE,FALSE,signal);
    {
        std::unique_lock lock(registry);
        devices.emplace(key(*out),state);
    }
    rnc::opt::created(*out,info,inst.apiVersion);
    return result;
}

void VKAPI_CALL destroyDevice(VkDevice h,const VkAllocationCallbacks* alloc) {
    if (!h) return;
    auto state=findDevice(h);
    auto& d=*state;
    wchar_t file[32768];
    auto n=GetEnvironmentVariableW(L"RNC_RENDER_LOG",file,32768);
    FILE* log=nullptr;
    if (n && n<32768 && !_wfopen_s(&log,file,L"a")) {
        auto stats=rnc::opt::stats();
        std::fprintf(log,"presents=%llu index=%llu/%llu vertex=%llu/%llu "
                         "descriptor=%llu/%llu viewport=%llu/%llu scissor=%llu/%llu "
                         "draws_seen=%llu draws_eligible=%llu draws_merged=%llu\n",
            d.success.load(),stats.indexSkipped,stats.indexSeen,
            stats.vertexSkipped,stats.vertexSeen,stats.descriptorSkipped,stats.descriptorSeen,
            stats.viewportSkipped,stats.viewportSeen,stats.scissorSkipped,stats.scissorSeen,
            stats.drawsSeen,stats.drawsEligible,stats.drawsMerged);
        std::fclose(log);
    }
    rnc::opt::destroyed(h);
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
    HOOK(vkQueuePresentKHR,queuePresent);
    HOOK(vkDestroyDevice,destroyDevice);
    return rnc::opt::lookup(name,next);
}
} // namespace

void* rncKey(VkDevice h) { return key(h); }
void* rncKey(VkCommandBuffer cmd) { return key(cmd); }

PFN_vkVoidFunction rncDeviceNext(VkDevice h, const char* name) {
    auto state=findDevice(h);
    return state ? state->next(h,name) : nullptr;
}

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
