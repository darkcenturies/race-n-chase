// Exercise loader chaining and notification counting without a window or GPU.
#include <windows.h>
#include <vulkan/vk_layer.h>
#include <cstring>
#include <string>

namespace {
int a,b;
void* instanceKey=&a;
void* deviceKey=&b;
VkInstance instance=reinterpret_cast<VkInstance>(&instanceKey);
VkDevice device=reinterpret_cast<VkDevice>(&deviceKey);
VkResult nextStatus=VK_SUCCESS;
const VkSemaphore expected=reinterpret_cast<VkSemaphore>(uintptr_t(42));
uint32_t visits;

VkResult VKAPI_CALL createInstance(const VkInstanceCreateInfo*,const VkAllocationCallbacks*,VkInstance* out) {
    *out=instance;
    return VK_SUCCESS;
}
VkResult VKAPI_CALL createDevice(VkPhysicalDevice,const VkDeviceCreateInfo*,const VkAllocationCallbacks*,VkDevice* out) {
    *out=device;
    return VK_SUCCESS;
}
void VKAPI_CALL destroyDevice(VkDevice,const VkAllocationCallbacks*) {}
void VKAPI_CALL destroyInstance(VkInstance,const VkAllocationCallbacks*) {}
VkResult VKAPI_CALL present(VkQueue,const VkPresentInfoKHR* frame) {
    if (frame->waitSemaphoreCount!=1 || *frame->pWaitSemaphores!=expected)
        return VK_ERROR_VALIDATION_FAILED_EXT;
    ++visits;
    return nextStatus;
}
PFN_vkVoidFunction VKAPI_CALL nextDevice(VkDevice,const char* name) {
    if (!std::strcmp(name,"vkQueuePresentKHR")) return reinterpret_cast<PFN_vkVoidFunction>(present);
    if (!std::strcmp(name,"vkDestroyDevice")) return reinterpret_cast<PFN_vkVoidFunction>(destroyDevice);
    return nullptr;
}
PFN_vkVoidFunction VKAPI_CALL nextInstance(VkInstance,const char* name) {
    if (!std::strcmp(name,"vkCreateInstance")) return reinterpret_cast<PFN_vkVoidFunction>(createInstance);
    if (!std::strcmp(name,"vkCreateDevice")) return reinterpret_cast<PFN_vkVoidFunction>(createDevice);
    if (!std::strcmp(name,"vkDestroyInstance")) return reinterpret_cast<PFN_vkVoidFunction>(destroyInstance);
    return nextDevice(nullptr,name);
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc!=2) return 1;
    auto module=LoadLibraryW(argv[1]);
    if (!module) return 2;
    auto gi=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(module,"vkGetInstanceProcAddr"));
    auto gd=reinterpret_cast<PFN_vkGetDeviceProcAddr>(GetProcAddress(module,"vkGetDeviceProcAddr"));
    if (!gi || !gd) return 3;
    auto name=L"Local\\RncLayerTest"+std::to_wstring(GetCurrentProcessId());
    HANDLE sem=CreateSemaphoreW(nullptr,0,100,name.c_str());
    if (!sem) return 4;
    SetEnvironmentVariableW(L"RNC_PRESENT_EVENT",name.c_str());
    for (auto key : {L"RNC_FPS_LIMIT",L"RNC_RENDER_GRADE",L"RNC_RENDER_GLOW",L"RNC_RENDER_LOG"})
        SetEnvironmentVariableW(key,nullptr);
    VkLayerInstanceLink il{};
    il.pfnNextGetInstanceProcAddr=nextInstance;
    VkLayerInstanceCreateInfo ic{VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO};
    ic.u.pLayerInfo=&il;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,&ic};
    if (reinterpret_cast<PFN_vkCreateInstance>(gi(nullptr,"vkCreateInstance"))(&info,nullptr,&instance)) return 5;
    VkLayerDeviceLink dl{};
    dl.pfnNextGetInstanceProcAddr=nextInstance;
    dl.pfnNextGetDeviceProcAddr=nextDevice;
    VkLayerDeviceCreateInfo dc{VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO};
    dc.u.pLayerInfo=&dl;
    VkDeviceCreateInfo setup{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&dc};
    if (reinterpret_cast<PFN_vkCreateDevice>(gi(instance,"vkCreateDevice"))(
        reinterpret_cast<VkPhysicalDevice>(&instanceKey),&setup,nullptr,&device)) return 6;
    auto qp=reinterpret_cast<PFN_vkQueuePresentKHR>(gd(device,"vkQueuePresentKHR"));
    if (!qp || gd(device,"vkQueuePresentKHR")!=gi(instance,"vkQueuePresentKHR")) return 7;
    VkPresentInfoKHR frame{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    frame.waitSemaphoreCount=1;
    frame.pWaitSemaphores=&expected;
    for (auto status : {VK_SUCCESS,VK_SUCCESS,VK_SUBOPTIMAL_KHR,VK_ERROR_OUT_OF_DATE_KHR}) {
        nextStatus=status;
        if (qp(reinterpret_cast<VkQueue>(&deviceKey),&frame)!=status) return 8;
    }
    if (visits!=4) return 9;
    for (int i=0;i<3;i++) if (WaitForSingleObject(sem,0)!=WAIT_OBJECT_0) return 10;
    if (WaitForSingleObject(sem,0)!=WAIT_TIMEOUT) return 11;
    reinterpret_cast<PFN_vkDestroyDevice>(gd(device,"vkDestroyDevice"))(device,nullptr);
    reinterpret_cast<PFN_vkDestroyInstance>(gi(instance,"vkDestroyInstance"))(instance,nullptr);
    CloseHandle(sem);
    FreeLibrary(module);
    return 0;
}
