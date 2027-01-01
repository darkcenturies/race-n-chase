#pragma once
#include <vulkan/vulkan.h>
#include <cstring>
#include <cstdint>
#include "OcclusionCore.h"
#include "OcclusionReduce.inc"
#include "OcclusionCull.inc"

// Same-frame hierarchical depth. The depth source is the fully stored main
// pass. Only later indirect draws in that recording can use its snapshot.
// The mapped arrays are filled before submission and reused after a fence.
namespace rnc_occlusion {
enum { MaxDraws=8192, Slots=2 };
struct Bounds { float lo[4],hi[4]; };
struct Model { float scene[32],world[16]; Bounds bounds; };
struct Arguments {
    uint32_t count, rejected, tested, first;
    VkDrawIndexedIndirectCommand commands[MaxDraws];
};
static_assert(sizeof(Model)==224 && sizeof(VkDrawIndexedIndirectCommand)==20,"Shader layout");

struct Buffer {
    VkBuffer handle{};
    VkDeviceMemory memory{};
    void* cpu{};
    bool create(VkPhysicalDevice physical,VkDevice device,VkDeviceSize bytes,bool mapped,
                VkBufferUsageFlags usage=0) {
        VkBufferCreateInfo info{};
        info.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size=bytes;
        info.usage=usage | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (vkCreateBuffer(device,&info,nullptr,&handle)!=VK_SUCCESS) return false;
        VkMemoryRequirements need;
        vkGetBufferMemoryRequirements(device,handle,&need);
        VkPhysicalDeviceMemoryProperties props;
        vkGetPhysicalDeviceMemoryProperties(physical,&props);
        const VkMemoryPropertyFlags require=mapped ?
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT :
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        const bool preferCached=mapped && (usage&VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
        for (int pass=preferCached ? 0 : 1; pass<2; ++pass) for (uint32_t i=0;i<props.memoryTypeCount;++i) {
            if (!pass && !(props.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) continue;
            if (!(need.memoryTypeBits&(1u<<i)) ||
                (props.memoryTypes[i].propertyFlags&require)!=require) continue;
            VkMemoryAllocateInfo a{};
            a.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            a.memoryTypeIndex=i;
            a.allocationSize=need.size;
            if (vkAllocateMemory(device,&a,nullptr,&memory)!=VK_SUCCESS) continue;
            if (vkBindBufferMemory(device,handle,memory,0)!=VK_SUCCESS) return false;
            return !mapped || vkMapMemory(device,memory,0,bytes,0,&cpu)==VK_SUCCESS;
        }
        return false;
    }
    void close(VkDevice device) {
        if (cpu) vkUnmapMemory(device,memory);
        if (handle) vkDestroyBuffer(device,handle,nullptr);
        if (memory) vkFreeMemory(device,memory,nullptr);
        *this=Buffer{};
    }
};

struct Frame {
    Buffer models,args,tiles;
    VkDescriptorSet set{};
    VkBuffer grouped{};
    bool used{}, active{};
    uint32_t queuedCount{};
    Arguments* commands() { return static_cast<Arguments*>(args.cpu); }
    void begin() {
        Arguments* a=commands();
        if (used && a->count && a->tested<=a->count)
            RncOcclusionResult(a->tested,a->rejected);
        queuedCount=a->count=a->tested=a->rejected=a->first=0;
        used=active=false;
        grouped=VK_NULL_HANDLE;
    }
    // Append only. A clear, a non-monotone depth write, or the end of the
    // recording prevents all later draws from using this snapshot.
    int append(const Bounds& bounds,const void* scene,const void* world,int groupedIndex) {
        if (!active || queuedCount>=MaxDraws) return -1;
        const uint32_t id=queuedCount++;
        commands()->count=queuedCount;
        Model& m=static_cast<Model*>(models.cpu)[id];
        std::memcpy(m.scene,scene,sizeof(m.scene));
        std::memcpy(m.world,world,sizeof(m.world));
        m.bounds=bounds;
        m.bounds.lo[3]=float(groupedIndex);
        return int(id);
    }
};

struct Depth {
    VkDevice device{};
    VkImage image{};
    VkExtent2D extent{};
    VkImageView view{};
    VkSampler sampler{};
    VkDescriptorSetLayout sets{};
    VkDescriptorPool pool{};
    VkPipelineLayout layout{};
    VkPipeline reduce{}, cull{};
    Frame slots[Slots]{};

    bool kernel(const uint32_t* code,size_t bytes,VkPipeline& out) {
        VkShaderModuleCreateInfo s{};
        s.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        s.pCode=code;
        s.codeSize=bytes;
        VkShaderModule module{};
        if (vkCreateShaderModule(device,&s,nullptr,&module)!=VK_SUCCESS) return false;
        VkComputePipelineCreateInfo p{};
        p.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        p.layout=layout;
        p.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        p.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        p.stage.module=module;
        p.stage.pName="main";
        const VkResult result=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&p,nullptr,&out);
        vkDestroyShaderModule(device,module,nullptr);
        return result==VK_SUCCESS;
    }
    bool open(VkPhysicalDevice physical,VkDevice dev,VkImage source,VkFormat format,VkExtent2D size) {
        device=dev;
        image=source;
        extent=size;
        VkImageViewCreateInfo v{};
        v.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        v.image=image;
        v.format=format;
        v.viewType=VK_IMAGE_VIEW_TYPE_2D;
        v.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
        if (vkCreateImageView(device,&v,nullptr,&view)!=VK_SUCCESS) return false;
        VkSamplerCreateInfo s{};
        s.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        s.addressModeU=s.addressModeV=s.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (vkCreateSampler(device,&s,nullptr,&sampler)!=VK_SUCCESS) return false;

        const auto cs=VK_SHADER_STAGE_COMPUTE_BIT;
        const auto buffer=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        const auto texture=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        VkDescriptorSetLayoutBinding bindings[5]{};
        for (uint32_t i=0;i<5;++i) bindings[i]={i,i==1?texture:buffer,1,cs,nullptr};
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount=5;
        info.pBindings=bindings;
        if (vkCreateDescriptorSetLayout(device,&info,nullptr,&sets)!=VK_SUCCESS) return false;
        VkPushConstantRange range{cs,0,8};
        VkPipelineLayoutCreateInfo l{};
        l.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        l.setLayoutCount=l.pushConstantRangeCount=1;
        l.pSetLayouts=&sets;
        l.pPushConstantRanges=&range;
        if (vkCreatePipelineLayout(device,&l,nullptr,&layout)!=VK_SUCCESS ||
            !kernel(rncReduce,sizeof(rncReduce),reduce) || !kernel(rncCull,sizeof(rncCull),cull))
            return false;
        VkDescriptorPoolSize counts[]={{buffer,4*Slots},{texture,Slots}};
        VkDescriptorPoolCreateInfo d{};
        d.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        d.poolSizeCount=2;
        d.pPoolSizes=counts;
        d.maxSets=Slots;
        if (vkCreateDescriptorPool(device,&d,nullptr,&pool)!=VK_SUCCESS) return false;
        const VkDeviceSize bytes=VkDeviceSize((size.width+15)/16)*((size.height+15)/16)*21*sizeof(float);
        for (Frame& f:slots) {
            VkDescriptorSetAllocateInfo alloc{};
            alloc.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            alloc.descriptorPool=pool;
            alloc.descriptorSetCount=1;
            alloc.pSetLayouts=&sets;
            if (vkAllocateDescriptorSets(device,&alloc,&f.set)!=VK_SUCCESS ||
                !f.models.create(physical,dev,sizeof(Model)*MaxDraws,true) ||
                !f.args.create(physical,dev,sizeof(Arguments),true,VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT) ||
                !f.tiles.create(physical,dev,bytes,false)) return false;
        }
        return true;
    }
    void close() {
        if (!device) return;
        if (pool) vkDestroyDescriptorPool(device,pool,nullptr);
        for (Frame& f:slots) {
            f.models.close(device);
            f.args.close(device);
            f.tiles.close(device);
        }
        if (reduce) vkDestroyPipeline(device,reduce,nullptr);
        if (cull) vkDestroyPipeline(device,cull,nullptr);
        if (layout) vkDestroyPipelineLayout(device,layout,nullptr);
        if (sets) vkDestroyDescriptorSetLayout(device,sets,nullptr);
        if (sampler) vkDestroySampler(device,sampler,nullptr);
        if (view) vkDestroyImageView(device,view,nullptr);
        *this=Depth{};
    }

    void dispatch(VkCommandBuffer cmd,Frame& f,VkImageAspectFlags aspect) {
        const VkImageLayout sampled=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        const VkImageLayout attached=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        const VkDescriptorImageInfo depth={sampler,view,sampled};
        // Binding 4 is used only when a grouped range is available. If absent,
        // bind the valid local buffer and never emit a grouped model index.
        const VkDescriptorBufferInfo buffers[]={{f.models.handle,0,VK_WHOLE_SIZE},{},
            {f.tiles.handle,0,VK_WHOLE_SIZE},{f.args.handle,0,VK_WHOLE_SIZE},
            {f.grouped ? f.grouped : f.args.handle,0,VK_WHOLE_SIZE}};
        VkWriteDescriptorSet writes[5]{};
        for (uint32_t i=0;i<5;++i) {
            VkWriteDescriptorSet& w=writes[i];
            w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet=f.set;
            w.dstBinding=i;
            w.descriptorCount=1;
            w.descriptorType=i==1 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            if (i==1) w.pImageInfo=&depth;
            else w.pBufferInfo=&buffers[i];
        }
        vkUpdateDescriptorSets(device,5,writes,0,nullptr);
        VkImageMemoryBarrier transition{};
        transition.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        transition.srcQueueFamilyIndex=transition.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        transition.image=image;
        transition.subresourceRange={aspect,0,1,0,1};
        transition.oldLayout=attached;
        transition.newLayout=sampled;
        transition.srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        transition.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        const auto tests=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        const auto cs=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        vkCmdPipelineBarrier(cmd,tests,cs,0,0,nullptr,0,nullptr,1,&transition);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&f.set,0,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,reduce);
        vkCmdDispatch(cmd,(extent.width+15)/16,(extent.height+15)/16,1);

        VkMemoryBarrier dependency{};
        dependency.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        dependency.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
        dependency.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,cs,cs,0,1,&dependency,0,nullptr,0,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,cull);
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,8,&extent);
        vkCmdDispatch(cmd,MaxDraws/64,1,1);
        transition.oldLayout=sampled;
        transition.newLayout=attached;
        transition.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;
        transition.dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependency.dstAccessMask=VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,cs,tests|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&dependency,0,nullptr,1,&transition);
        f.active=f.used=true;
    }
};
} // namespace rnc_occlusion
