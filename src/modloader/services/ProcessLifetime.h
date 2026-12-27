#pragma once
#include <new>
namespace re3mod {
// A DLL's user DllMain runs before its CRT detach destructors. During process
// termination leave native state intact for OS reclamation: peer DLL globals,
// callbacks and worker threads may already be gone. Explicit shutdown followed
// by FreeLibrary still runs the object's ordinary destructor.
template<class T>class ProcessLifetime {
    alignas(T) unsigned char storage[sizeof(T)]{};
    T* object;
public:
    ProcessLifetime():object(::new(static_cast<void*>(storage)) T){}
    ProcessLifetime(const ProcessLifetime&)=delete;
    ProcessLifetime& operator=(const ProcessLifetime&)=delete;
    ~ProcessLifetime(){if(object)object->~T();}
    T& Get(){return *object;}
    void AbandonAtProcessExit() noexcept {object=nullptr;}
};
}
