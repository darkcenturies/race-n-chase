#include "HudLayer.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#ifdef RNC_TEST_HUD_VULKAN
#include "HudVulkan.h"
#endif

using namespace rnc::hud;
#define CHECK(test) do { if(!(test)){ std::fprintf(stderr,"failure at line %d: %s\n",__LINE__,#test); std::exit(1); } } while(0)

static void tableTests() {
    Table<1,2,128> table;
    unsigned offset=999, second=999;
    unsigned vertices[28]={1,2,3,4};
    unsigned short indices[6]={0,1,2,2,1,3};
    Bytes a{vertices,sizeof(vertices),indices,sizeof(indices),Format::Screen};
    CHECK(table.find(a,offset)==Result::Bypass);
    table.begin();
    CHECK(table.find(a,offset)==Result::Bypass);
    CHECK(table.find(a,offset)==Result::Bypass);
    table.begin();
    CHECK(table.find(a,offset)==Result::Upload);
    // Conversion failed. No entry may point at the half-written data.
    CHECK(table.find(a,offset)==Result::Bypass);
    table.begin();
    CHECK(table.find(a,offset)==Result::Upload);
    table.commit(offset);
    CHECK(table.find(a,second)==Result::Reuse && offset==second);
    // Collision, different index payload and shader format must all miss.
    auto b=a;
    b.format=Format::Raw;
    CHECK(table.find(b,second)==Result::Bypass);
    table.begin();
    CHECK(table.find(a,second)==Result::Reuse);
    CHECK(table.find(b,second)==Result::Upload && offset!=second);
    table.commit(second);
    indices[2]=3;
    CHECK(table.find(a,second)==Result::Bypass);
    indices[2]=2;
    vertices[10]=0x12345678;
    CHECK(table.find(a,second)==Result::Bypass);
    vertices[10]=0;
    CHECK(table.find(a,second)==Result::Reuse && offset==second);
    table.reset();
    table.begin();
    CHECK(table.find(a,second)==Result::Bypass);
    CHECK(!Bytes({vertices,0,indices,2,Format::Raw}).valid(128));
    CHECK(!Bytes({vertices,4,nullptr,4,Format::Raw}).valid(128));
    CHECK(!Bytes({vertices,5,nullptr,0,Format::Raw}).valid(128));
    CHECK(!Bytes({vertices,4,indices,1,Format::Raw}).valid(128));
    CHECK(!Bytes({vertices,4,indices,std::numeric_limits<uint64_t>::max(),Format::Raw}).valid(128));
    CHECK(!Bytes({vertices,std::numeric_limits<uint64_t>::max(),indices,4,Format::Raw}).valid(128));
    CHECK(Bytes({vertices,112,indices,12,Format::Raw}).valid(124));
    CHECK(!Bytes({vertices,112,indices,12,Format::Raw}).valid(123));
}

static void layerTests() {
    Layer<16,24,4> layer;
    unsigned char mapped[decltype(layer)::capacity]{};
    unsigned vertices[28]={1,2,3};
    unsigned short idx[6]={0,1,2,2,1,3};
    Bytes quad{vertices,sizeof(vertices),nullptr,0,Format::Raw};
    Bytes indexed{vertices,sizeof(vertices),idx,sizeof(idx),Format::Raw};
    unsigned copies=0;
    auto convert=[&](void* target,const void* source,unsigned n){
        ++copies;
        std::memcpy(target,source,n*28);
        return true;
    };
    auto cmd=[&](unsigned off) {
        Command c{};
        std::memcpy(&c,mapped+off,sizeof(c));
        return c;
    };
    for(unsigned frame=0;frame<4;++frame) {
        layer.begin();
        CHECK(!layer.joinable());
        Packet p{};
        CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert));
        auto a=layer.emit(mapped,p,true);
        CHECK(a.issue && cmd(a.offset).count==6 && cmd(a.offset).first==0);
        CHECK(layer.stage(mapped,quad,Primitive::Strip,p,convert));
        auto b=layer.emit(mapped,p,true);
        CHECK(!b.issue && a.offset==b.offset && cmd(a.offset).count==12 && cmd(a.offset).instances==1);
        CHECK(layer.stage(mapped,indexed,Primitive::List,p,convert));
        auto c=layer.emit(mapped,p,false);
        CHECK(c.issue && c.offset!=a.offset && cmd(c.offset).first==12 && cmd(c.offset).count==6);
        layer.barrier();
        CHECK(!layer.joinable());
        CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert));
        auto d=layer.emit(mapped,p,true);
        CHECK(d.issue && d.offset!=c.offset && cmd(c.offset).count==6 && cmd(d.offset).first==18);
        const uint16_t expected[]={0,1,2,0,2,3,4,5,6,6,5,7,8,9,10,10,9,11,12,13,14,12,14,15};
        CHECK(!std::memcmp(mapped+layer.indexBase,expected,sizeof(expected)));
        CHECK(!layer.stage(mapped,quad,Primitive::Fan,p,convert));
        CHECK(copies==4);
    }
    layer.begin();
    Packet p{};
    vertices[22]^=1;
    CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert) && copies==5);
    CHECK(!std::memcmp(mapped,vertices,sizeof(vertices)));
    idx[2]=4;
    CHECK(!layer.stage(mapped,indexed,Primitive::List,p,convert));
    CHECK(!layer.stage(mapped,quad,Primitive::List,p,convert));
    idx[2]=3;
    CHECK(layer.stage(mapped,indexed,Primitive::List,p,convert) && p.first==6);
    layer.begin();
    CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert));
    idx[0]=1;
    CHECK(layer.stage(mapped,indexed,Primitive::List,p,convert));
    uint16_t updated{};
    std::memcpy(&updated,mapped+layer.indexBase+12,sizeof(updated));
    CHECK(updated==5 && copies==6);
    layer.begin();
    quad.format=Format::Screen;
    CHECK(!layer.stage(mapped,quad,Primitive::Fan,p,[](void* dst,const void*,unsigned) {
        std::memset(dst,0,4); return false;
    }));
    quad.format=Format::Raw;
    CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert) && copies==7);
    CHECK(!std::memcmp(mapped,vertices,sizeof(vertices)));
    layer.reset();
    CHECK(layer.stage(mapped,quad,Primitive::Fan,p,convert) && copies==8);
}

#ifdef RNC_TEST_HUD_VULKAN
#ifdef RNC_TEST_HUD_LAYER_GPU
#include "HudLayerGpu.inc"
#endif
static void deviceTests() {
    VkInstanceCreateInfo ci{};
    ci.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    VkInstance instance{};
    CHECK(vkCreateInstance(&ci,nullptr,&instance)==VK_SUCCESS);
    uint32_t count=1;
    VkPhysicalDevice physical{};
    auto result=vkEnumeratePhysicalDevices(instance,&count,&physical);
    CHECK((result==VK_INCOMPLETE || result==VK_SUCCESS) && count==1);
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical,&props);
    VkDeviceQueueCreateInfo q{};
    q.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    float priority=1.0f;
    q.queueCount=1;
    q.pQueuePriorities=&priority;
    VkDeviceCreateInfo dc{};
    dc.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dc.pQueueCreateInfos=&q;
    dc.queueCreateInfoCount=1;
    VkDevice device{};
    CHECK(vkCreateDevice(physical,&dc,nullptr,&device)==VK_SUCCESS);
    static Vulkan cache;
    unsigned vertices[28]={1,2,3};
    unsigned short indices[6]={0,1,2,2,1,3};
    Bytes raw{vertices,sizeof(vertices),indices,sizeof(indices),Format::Raw};
    VkBuffer buffers[2]{};
    VkDeviceSize offsets[2]{};
    for(unsigned i=0;i<8;i++) {
        const unsigned slot=i%2;
        cache.begin(slot,physical,device);
        VkBuffer buffer{};
        VkDeviceSize offset{};
        bool cached=cache.raw(raw,buffer,offset);
        if(i<2) { CHECK(!cached); continue; }
        CHECK(cached);
        if(i<4) { buffers[slot]=buffer; offsets[slot]=offset; }
        CHECK(buffer==buffers[slot] && offset==offsets[slot]);
        CHECK(buffer!=buffers[1-slot]);
        void* mapped=nullptr;
        CHECK(cache.find(raw,buffer,offset,mapped)==Result::Reuse);
        CHECK(!std::memcmp(mapped,vertices,sizeof(vertices)));
        CHECK(!std::memcmp(static_cast<unsigned char*>(mapped)+sizeof(vertices),indices,sizeof(indices)));
        vertices[10]=i;
        CHECK(!cache.raw(raw,buffer,offset));
        vertices[10]=0;
    }
    cache.close();
    cache.begin(0,physical,device);
    CHECK(!cache.raw(raw,buffers[0],offsets[0]));
    cache.close();
#ifdef RNC_TEST_HUD_LAYER_GPU
    rasterTest(physical,device,cache);
#endif
    vkDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
    std::printf("Vulkan %s, slot isolation and retained bytes passed\n",props.deviceName);
}
#endif

int main() {
    tableTests();
    layerTests();
#ifdef RNC_TEST_HUD_VULKAN
    deviceTests();
#endif
    std::puts("Immediate cache tests passed");
}
