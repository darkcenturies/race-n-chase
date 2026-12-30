#include "../src/modloader/services/Registry.h"
#include <cassert>

static void event(void*,uint32_t) {}
static const void* query(void* user,uint32_t version) {
    return version==1 ? user : nullptr;
}
static const void* nested(void* user,uint32_t version) {
    auto& host=*static_cast<re3mod::Registry*>(user);
    assert(!host.Service("fog",version));
    assert(host.Detach(1)==RE3_MOD_BUSY);
    return host.Service("sky",version);
}
int main() {
    re3mod::Registry host;
    int a=1,b=2;
    uint64_t t0,t1,t2,t3;
    Re3ModCallbacks cb{sizeof(cb),1,event,&a,nullptr};
    assert(host.Attach("hud",&cb,&t0)==RE3_MOD_OK);
    cb.service=query;
    assert(host.Attach("sky",&cb,&t1)==RE3_MOD_OK);
    cb.user=&b;
    assert(host.Attach("sun",&cb,&t2)==RE3_MOD_OK);
    cb.service=nested;
    cb.user=&host;
    assert(host.Attach("fog",&cb,&t3)==RE3_MOD_OK);
    assert(!host.Service("hud",1) && !host.Service("ice",1));
    assert(!host.Service("sun",2) && host.Service("sun",1)==&b);
    assert(host.Service("fog",1)==&a);
    assert(host.Detach(t0)==RE3_MOD_OK && host.Detach(t2)==RE3_MOD_OK);
    assert(!host.Service("sun",1) && host.Service("fog",1)==&a);
    assert(host.Detach(t1)==RE3_MOD_OK && !host.Service("fog",1));
    cb.service=query;
    cb.user=&b;
    assert(host.Attach("sky",&cb,&t1)==RE3_MOD_OK && host.Service("fog",1)==&b);
    const std::string longest(63,'x');
    assert(host.Attach(longest.c_str(),&cb,&t2)==RE3_MOD_OK);
    assert(host.Service(longest.c_str(),1)==&b && !host.Service((longest+"x").c_str(),1));
    assert(host.Dispatch(RE3_MOD_HOST_SHUTDOWN) && !host.Service("sky",1));
}
