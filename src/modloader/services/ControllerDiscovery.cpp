#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "ControllerDiscovery.h"
#include "ControllerDiscoveryNative.h"
#include "AsyncDiscovery.h"
#include <vector>
extern "C" void _InputInitialiseJoys();
namespace {
re3platform::AsyncDiscovery<std::vector<DIDEVICEINSTANCE>> discovery;
std::vector<DIDEVICEINSTANCE> devices; // engine-thread result, no COM pointers
BOOL CALLBACK Collect(const DIDEVICEINSTANCE* device,void* user){
    auto& result=*static_cast<std::vector<DIDEVICEINSTANCE>*>(user);
    try{if(device)result.push_back(*device);}catch(...){return DIENUM_STOP;}
    return result.size()<64?DIENUM_CONTINUE:DIENUM_STOP;
}
std::vector<DIDEVICEINSTANCE> Discover(){
    std::vector<DIDEVICEINSTANCE> result;
    const auto apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED|COINIT_DISABLE_OLE1DDE);
    if(FAILED(apartment))return result;
    IDirectInput8* input=nullptr;
    if(SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8,reinterpret_cast<void**>(&input),nullptr))){
        // This interface is created, used and released on this worker only.
        // Device interfaces/cooperative levels stay entirely on the game thread.
        input->EnumDevices(DI8DEVCLASS_GAMECTRL,Collect,&result,DIEDFL_ATTACHEDONLY);
        input->Release();
    }
    CoUninitialize();return result;
}
}
void Re3StartControllerDiscovery(){discovery.Start(Discover);}
void Re3PollControllerDiscovery(){
    std::vector<DIDEVICEINSTANCE> ready;
    if(discovery.Take(ready)){devices=std::move(ready);_InputInitialiseJoys();}
}
void Re3VisitControllerDevices(LPDIENUMDEVICESCALLBACK callback,void* user){
    if(callback)for(const auto& device:devices)if(callback(&device,user)==DIENUM_STOP)break;
}
void Re3StopControllerDiscovery(){discovery.Close();devices.clear();}
