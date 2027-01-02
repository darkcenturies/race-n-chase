#pragma once
#include "HudLayer.h"
#include "ParticleGpu.h"
#include <cstdlib>
#include <vulkan/vulkan.h>

namespace rnc { namespace hud {
class Vulkan {
    static constexpr unsigned particleBase=Table<>::capacity+Layer<>::capacity;
    struct Slot {
        Table<> table;
        Layer<> layer;
        particle::Replay<> particles;
        VkBuffer buffer=VK_NULL_HANDLE;
        VkDeviceMemory memory=VK_NULL_HANDLE;
        unsigned char* mapped=nullptr;
        bool failed=false;
        void destroy(VkDevice device) {
            if(mapped) vkUnmapMemory(device,memory);
            if(buffer) vkDestroyBuffer(device,buffer,nullptr);
            if(memory) vkFreeMemory(device,memory,nullptr);
            mapped=nullptr;
            buffer=VK_NULL_HANDLE;
            memory=VK_NULL_HANDLE;
            table.reset();
            layer.reset();
            particles.reset();
            failed=false;
        }
        bool create(VkPhysicalDevice physical,VkDevice device) {
            VkBufferCreateInfo info{};
            info.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            info.size=particleBase+particles.capacity;
            info.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
            if(vkCreateBuffer(device,&info,nullptr,&buffer)!=VK_SUCCESS) {
                buffer=VK_NULL_HANDLE;
                return false;
            }
            VkMemoryRequirements req{};
            vkGetBufferMemoryRequirements(device,buffer,&req);
            VkPhysicalDeviceMemoryProperties props{};
            vkGetPhysicalDeviceMemoryProperties(physical,&props);
            constexpr auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            for(unsigned type=0;type<props.memoryTypeCount;++type) {
                if(!(req.memoryTypeBits&(1u<<type)) || (props.memoryTypes[type].propertyFlags&flags)!=flags) continue;
                VkMemoryAllocateInfo alloc{};
                alloc.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
                alloc.allocationSize=req.size;
                alloc.memoryTypeIndex=type;
                if(vkAllocateMemory(device,&alloc,nullptr,&memory)!=VK_SUCCESS) {
                    memory=VK_NULL_HANDLE;
                    continue;
                }
                if(vkBindBufferMemory(device,buffer,memory,0)!=VK_SUCCESS) return false;
                void* ptr=nullptr;
                if(vkMapMemory(device,memory,0,req.size,0,&ptr)!=VK_SUCCESS) return false;
                mapped=static_cast<unsigned char*>(ptr);
                return true;
            }
            return false;
        }
    };
    Slot slots[2];
    Slot* current=nullptr;
    VkPhysicalDevice physicalDevice=VK_NULL_HANDLE;
    VkDevice logical=VK_NULL_HANDLE;
    bool available() {
        if(!current) return false;
        if(!current->mapped && !current->create(physicalDevice,logical)) {
            current->destroy(logical);
            current->failed=true;
            current=nullptr;
            return false;
        }
        return true;
    }
    static bool disabled(const char* key) {
#ifdef _MSC_VER
        size_t count=0;
        return !getenv_s(&count,nullptr,0,key) && count!=0;
#else
        return std::getenv(key)!=nullptr;
#endif
    }
public:
    void begin(unsigned index,VkPhysicalDevice physical,VkDevice device) {
        static const bool off=disabled("RNC_DISABLE_HUD_CACHE");
        physicalDevice=physical;
        logical=device;
        current=nullptr;
        if(!off && index<2 && !slots[index].failed) {
            current=&slots[index];
            current->table.begin();
            current->layer.begin();
            current->particles.begin();
        }
    }
    static constexpr unsigned vertexBase=Table<>::capacity;
    static constexpr unsigned indexBase=vertexBase+Layer<>::indexBase;
    bool joinable() const { return current && current->layer.joinable(); }
    void barrier() { if(current) current->layer.barrier(); }
    template<class Convert>
    bool stage(const Bytes& data,Primitive primitive,Packet& packet,VkBuffer& buffer,Convert convert) {
        static const bool off=disabled("RNC_DISABLE_HUD_LAYERS");
        if(off || !available() || !current->layer.stage(current->mapped+vertexBase,data,primitive,packet,convert))
            return false;
        buffer=current->buffer;
        return true;
    }
    void emit(VkCommandBuffer cmd, Packet packet,bool sameState) {
        static_assert(sizeof(Command)==sizeof(VkDrawIndexedIndirectCommand), "Vulkan argument layout");
        const auto call=current->layer.emit(current->mapped+vertexBase,packet,sameState);
        if(call.issue)
            vkCmdDrawIndexedIndirect(cmd,current->buffer,vertexBase+call.offset,1,sizeof(Command));
    }
    bool sprites(const void* vertices,unsigned count,particle::Layout layout,
                 particle::Packet& packet,VkBuffer& buffer) {
        static const bool off=disabled("RNC_DISABLE_PARTICLE_REPLAY");
        if(off || !count || count%6 || !available() ||
           !current->particles.stage(current->mapped+particleBase,vertices,count,layout,packet)) return false;
        packet.vertices+=particleBase;
        packet.indices+=particleBase;
        packet.arguments+=particleBase;
        buffer=current->buffer;
        barrier();
        return true;
    }
    static void replay(VkCommandBuffer cmd,VkBuffer buffer,const particle::Packet& packet) {
        static_assert(sizeof(particle::Command)==sizeof(VkDrawIndexedIndirectCommand), "Indirect packet ABI");
        vkCmdDrawIndexedIndirect(cmd,buffer,packet.arguments,1,sizeof(particle::Command));
    }
    void close() {
        for(auto& slot:slots) slot.destroy(logical);
        current=nullptr;
    }
    Result find(const Bytes& data,VkBuffer& buffer,VkDeviceSize& offset,void*& mapped) {
        if(!current) return Result::Bypass;
        unsigned index=0;
        auto found=current->table.find(data,index);
        if(found==Result::Bypass) return found;
        if(!available()) return Result::Bypass;
        buffer=current->buffer;
        offset=index;
        mapped=current->mapped+index;
        return found;
    }
    void commit(VkDeviceSize offset) { current->table.commit(unsigned(offset)); }
    bool raw(const Bytes& data,VkBuffer& buffer,VkDeviceSize& offset) {
        void* mapped=nullptr;
        const auto found=find(data,buffer,offset,mapped);
        if(found==Result::Bypass) return false;
        if(found==Result::Upload) {
            std::memcpy(mapped,data.vertices,size_t(data.size));
            if(data.indexSize)
                std::memcpy(static_cast<unsigned char*>(mapped)+data.size,data.indices,size_t(data.indexSize));
            commit(offset);
        }
        return true;
    }
};
}}
