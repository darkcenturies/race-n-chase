// Direct RenderWare only. The hosted renderer supplies its own indirect
// resources. All draw data below is owned by the render thread.
#include "VkReplay.h"
#include <algorithm>
#include <cstdlib>
#include <unordered_map>

namespace rnc::batch {
struct Buffer {
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* data{};
    bool create(VkPhysicalDevice physical,VkDevice device,size_t size,VkBufferUsageFlags usage) {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=size;
        info.usage=usage;
        if (vkCreateBuffer(device,&info,nullptr,&buffer)) return false;
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device,buffer,&req);
        VkPhysicalDeviceMemoryProperties mem;
        vkGetPhysicalDeviceMemoryProperties(physical,&mem);
        constexpr auto required=VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        for (int pass=0;pass<2;++pass) for (uint32_t i=0;i<mem.memoryTypeCount;++i) {
            const auto flags=mem.memoryTypes[i].propertyFlags;
            if (!(req.memoryTypeBits&(1u<<i)) || (flags&required)!=required ||
                bool(flags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)!=(pass==0)) continue;
            VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            a.allocationSize=req.size;
            a.memoryTypeIndex=i;
            if (vkAllocateMemory(device,&a,nullptr,&memory)) continue;
            return !vkBindBufferMemory(device,buffer,memory,0) &&
                   !vkMapMemory(device,memory,0,size,0,&data);
        }
        return false;
    }
    void close(VkDevice device) {
        if (data) vkUnmapMemory(device,memory);
        if (buffer) vkDestroyBuffer(device,buffer,nullptr);
        if (memory) vkFreeMemory(device,memory,nullptr);
        *this={};
    }
};

struct Segment {
    ReplayKey key;
    VkCommandBuffer cmd{};
    bool valid{};
};
struct Shape { VkBuffer index; uint32_t base,first; bool skin; };
constexpr size_t geometryBytes=32u*1024u*1024u;
struct Slot {
    VkCommandBuffer owner{};
    VkDescriptorSet set{};
    VkCommandPool pool{};
    Buffer geometry,models,arguments,poses;
    std::unordered_map<VkBuffer,Shape> shapes;
    size_t vertexBytes{},indices{};
    rnc::replay::Palette<poseBytes,maxPoses> palette;
    bool full{};
    rnc::replay::Cache<Segment,capacity> replay;
    uint32_t submitted{},written{};
    std::vector<VkDescriptorImageInfo> images;
    std::array<uint32_t,imageCount*2> buckets{};

    // The direct renderer begins a primary only after Core::wait (including
    // mid-frame readback). Never recycle a range during the recording.
    void restart() {
        submitted=written=0;
        palette.restart();
        replay.restart();
        images.clear();
        buckets.fill(0);
        if (full) {
            shapes.clear();
            vertexBytes=indices=0;
            full=false;
        }
    }
    bool pack(const RncGpuMesh& m,bool skin,Shape& result) {
        auto it=shapes.find(m.vertex);
        if (it!=shapes.end() && it->second.index==m.index) {
            if (it->second.skin!=skin) return false;
            result=it->second;
            return true;
        }
        if (!validLayout(m)) return false;
        const size_t stride=skin ? sizeof(SkinVertex) : sizeof(Vertex);
        const size_t base=(vertexBytes+stride-1)/stride;
        const size_t endVertices=(base+m.vertexCount)*stride;
        const size_t endIndices=(indices+m.indexCount)*sizeof(uint16_t);
        if (endVertices+endIndices>geometryBytes) {
            full=true;
            return false;
        }
        for (uint32_t i=0;i<m.indexCount;++i) if (m.indices[i]>=m.vertexCount) return false;
        if (!convert(static_cast<unsigned char*>(geometry.data)+base*stride,m,skin)) return false;
        const uint32_t first=uint32_t((geometryBytes-endIndices)/sizeof(uint16_t));
        std::memcpy(static_cast<uint16_t*>(geometry.data)+first,m.indices,m.indexCount*sizeof(uint16_t));
        result={m.index,uint32_t(base),first,skin};
        shapes[m.vertex]=result;
        vertexBytes=endVertices;
        indices+=m.indexCount;
        return true;
    }
    uint32_t texture(const VkDescriptorImageInfo& image) {
        size_t pos=((size_t(image.sampler)>>4)^(size_t(image.imageView)>>4))%buckets.size();
        while (buckets[pos]) {
            const auto id=buckets[pos]-1;
            const auto& prev=images[id];
            if (prev.imageView==image.imageView && prev.sampler==image.sampler &&
                prev.imageLayout==image.imageLayout) return id;
            pos=(pos+1)%buckets.size();
        }
        if (images.size()==imageCount) return imageCount;
        images.push_back(image);
        buckets[pos]=uint32_t(images.size());
        return buckets[pos]-1;
    }
};
struct Pipeline {
    RncGpuPipeline state;
    VkRenderPass pass;
    VkPipeline handle;
};
struct Program {
    uint32_t id;
    VkShaderModule vs,fs;
    bool rigidPosition;
};
struct Context {
    VkPhysicalDevice physical{};
    VkDevice device{};
    uint32_t family{},maxDraws{};
    bool mixed{},failed{},dirty{};
    VkPipelineLayout layout{};
    VkDescriptorSetLayout sets{};
    VkDescriptorPool descriptors{};
    VkShaderModule vs{},fs{},skinVS{};
    VkRenderPass pass{};
    std::vector<Pipeline> pipelines;
    std::unordered_map<VkShaderModule,Program> programs;
    uint32_t nextProgram{};
    Slot frames[2];
    Slot* frame{};
    Runs pending;

    bool setup(const RncGpuProgram&);
    bool allocate(Slot&);
    VkPipeline pipeline(const RncGpuPipeline&);
    void emit(VkCommandBuffer,const VkViewport&,const VkRect2D&,size_t,size_t);
    void flush(VkCommandBuffer);
    void close();
};
static Context context;

bool Context::setup(const RncGpuProgram& program) {
    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,imageCount,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr}};
    VkDescriptorBindingFlags flags[]={0,VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT|VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,0};
    VkDescriptorSetLayoutBindingFlagsCreateInfo bits{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
    bits.bindingCount=3;
    bits.pBindingFlags=flags;
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,&bits};
    info.flags=VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    info.bindingCount=3;
    info.pBindings=bindings;
    if (vkCreateDescriptorSetLayout(device,&info,nullptr,&sets)) return false;
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount=1;
    pi.pSetLayouts=&sets;
    if (vkCreatePipelineLayout(device,&pi,nullptr,&layout)) return false;
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4},
                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2*imageCount}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.flags=VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    pool.maxSets=2;
    pool.poolSizeCount=2;
    pool.pPoolSizes=sizes;
    if (vkCreateDescriptorPool(device,&pool,nullptr,&descriptors)) return false;
    VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module.codeSize=program.vertexBytes;
    module.pCode=program.vertex;
    if (vkCreateShaderModule(device,&module,nullptr,&vs)) return false;
    if (program.skin) {
        module.codeSize=program.skinBytes;
        module.pCode=program.skin;
        if (vkCreateShaderModule(device,&module,nullptr,&skinVS)) skinVS=VK_NULL_HANDLE;
    }
    module.codeSize=program.fragmentBytes;
    module.pCode=program.fragment;
    return vkCreateShaderModule(device,&module,nullptr,&fs)==VK_SUCCESS;
}

bool Context::allocate(Slot& f) {
    if (!f.geometry.create(physical,device,geometryBytes,VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) ||
        !f.models.create(physical,device,sizeof(Model)*capacity,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) ||
        !f.poses.create(physical,device,maxPoses*poseBytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) ||
        !f.arguments.create(physical,device,sizeof(VkDrawIndexedIndirectCommand)*capacity,
                            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) return false;
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool=descriptors;
    alloc.descriptorSetCount=1;
    alloc.pSetLayouts=&sets;
    if (vkAllocateDescriptorSets(device,&alloc,&f.set)) return false;
    VkDescriptorBufferInfo models{f.models.buffer,0,sizeof(Model)*capacity};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet=f.set;
    write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo=&models;
    vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    VkDescriptorBufferInfo poses{f.poses.buffer,0,maxPoses*poseBytes};
    write.dstBinding=2;
    write.pBufferInfo=&poses;
    vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    if (mixed) {
        VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        p.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        p.queueFamilyIndex=family;
        if (vkCreateCommandPool(device,&p,nullptr,&f.pool)) mixed=false;
    }
    return true;
}
VkPipeline Context::pipeline(const RncGpuPipeline& state) {
    for (const auto& entry:pipelines)
        if (entry.pass==pass && !std::memcmp(&entry.state,&state,sizeof(state))) return entry.handle;
    VkShaderModule vertex=state.skin ? skinVS : vs,fragment=fs;
    if (state.program) {
        auto it=std::find_if(programs.begin(),programs.end(),[&](const auto& pair) {
            return pair.second.id==state.program;
        });
        if (it==programs.end()) return VK_NULL_HANDLE;
        vertex=it->second.vs;
        fragment=it->second.fs;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (unsigned i=0;i<2;++i) {
        stages[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage=i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].module=i ? fragment : vertex;
        stages[i].pName="main";
    }
    VkVertexInputBindingDescription binding{0,uint32_t(state.skin ? sizeof(SkinVertex) : sizeof(Vertex)),VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[]={
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,position)},
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,normal)},
        {2,0,VK_FORMAT_R8G8B8A8_UNORM,offsetof(Vertex,color)},
        {5,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv)},
        {3,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(SkinVertex,weights)},
        {4,0,VK_FORMAT_R8G8B8A8_UINT,offsetof(SkinVertex,joints)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount=1;
    vi.pVertexBindingDescriptions=&binding;
    vi.vertexAttributeDescriptionCount=state.skin ? 6 : 4;
    vi.pVertexAttributeDescriptions=attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology=state.topology;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount=vp.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode=VK_POLYGON_MODE_FILL;
    rs.cullMode=state.cull;
    rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth=1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples=state.samples;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable=state.depthTest || state.depthWrite;
    ds.depthWriteEnable=state.depthWrite;
    ds.depthCompareOp=state.depthTest ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_ALWAYS;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask=15;
    blend.blendEnable=state.blend;
    blend.srcColorBlendFactor=state.src;
    blend.dstColorBlendFactor=state.dst;
    blend.srcAlphaBlendFactor=state.alphaReplace ? VK_BLEND_FACTOR_ONE : state.src;
    blend.dstAlphaBlendFactor=state.alphaReplace ? VK_BLEND_FACTOR_ZERO : state.dst;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount=1;
    cb.pAttachments=&blend;
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount=2;
    dyn.pDynamicStates=states;
    VkGraphicsPipelineCreateInfo p{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    p.stageCount=2;
    p.pStages=stages;
    p.pVertexInputState=&vi;
    p.pInputAssemblyState=&ia;
    p.pViewportState=&vp;
    p.pRasterizationState=&rs;
    p.pMultisampleState=&ms;
    p.pDepthStencilState=&ds;
    p.pColorBlendState=&cb;
    p.pDynamicState=&dyn;
    p.layout=layout;
    p.renderPass=pass;
    VkPipeline handle{};
    if (vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&p,nullptr,&handle)) handle=VK_NULL_HANDLE;
    pipelines.push_back({state,pass,handle});
    return handle;
}

void Context::close() {
    for (auto& f:frames) {
        if (f.pool) vkDestroyCommandPool(device,f.pool,nullptr);
        f.geometry.close(device);
        f.arguments.close(device);
        f.models.close(device);
        f.poses.close(device);
    }
    for (auto& p:pipelines) if (p.handle) vkDestroyPipeline(device,p.handle,nullptr);
    for (auto& pair:programs) {
        vkDestroyShaderModule(device,pair.second.vs,nullptr);
        vkDestroyShaderModule(device,pair.second.fs,nullptr);
    }
    if (skinVS) vkDestroyShaderModule(device,skinVS,nullptr);
    if (vs) vkDestroyShaderModule(device,vs,nullptr);
    if (fs) vkDestroyShaderModule(device,fs,nullptr);
    if (descriptors) vkDestroyDescriptorPool(device,descriptors,nullptr);
    if (layout) vkDestroyPipelineLayout(device,layout,nullptr);
    if (sets) vkDestroyDescriptorSetLayout(device,sets,nullptr);
    *this={};
}

void Context::emit(VkCommandBuffer cmd,const VkViewport& vp,const VkRect2D& sc,size_t first,size_t end) {
    auto& f=*frame;
    const VkDeviceSize zero=0;
    vkCmdSetViewport(cmd,0,1,&vp);
    vkCmdSetScissor(cmd,0,1,&sc);
    vkCmdBindVertexBuffers(cmd,0,1,&f.geometry.buffer,&zero);
    vkCmdBindIndexBuffer(cmd,f.geometry.buffer,0,VK_INDEX_TYPE_UINT16);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&f.set,0,nullptr);
    VkPipeline bound{};
    for (size_t i=first;i<end;++i) {
        const auto& run=pending.items[i];
        if (bound!=run.pipeline) vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bound=run.pipeline);
        vkCmdDrawIndexedIndirect(cmd,f.arguments.buffer,run.first*sizeof(VkDrawIndexedIndirectCommand),
                                 run.count,sizeof(VkDrawIndexedIndirectCommand));
        RncCoreHit(10);
        if (run.count>1) RncCoreHit(27);
    }
}

void Context::flush(VkCommandBuffer cmd) {
    if (!frame || frame->owner!=cmd || pending.items.empty()) return;
    auto& f=*frame;
    if (f.written<f.images.size()) {
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet=f.set;
        w.dstBinding=1;
        w.dstArrayElement=f.written;
        w.descriptorCount=uint32_t(f.images.size())-f.written;
        w.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo=f.images.data()+f.written;
        vkUpdateDescriptorSets(device,1,&w,0,nullptr);
        f.written=uint32_t(f.images.size());
    }
    auto& state=*recordings.find(cmd);
    const auto vp=state.viewport.value;
    const auto sc=state.scissor.value;
    size_t covered=0;
    if (mixed && f.pool) {
        covered=f.replay.submit(pending.items,4,
            [&](Segment& segment) -> std::vector<Run>& {
                auto& key=segment.key;
                if (!key.matches(pass,vp,sc)) {
                    segment.valid=false;
                    key.pass=pass;
                    key.viewport=vp;
                    key.scissor=sc;
                    key.runs.clear();
                }
                return key.runs;
            },
            [](const Run& a,const Run& b) { return a==b; },
            [&](Segment& segment,size_t first,size_t end) {
                VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
                alloc.commandPool=f.pool;
                alloc.level=VK_COMMAND_BUFFER_LEVEL_SECONDARY;
                alloc.commandBufferCount=1;
                VkCommandBufferInheritanceInfo inherit{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO};
                inherit.renderPass=pass;
                VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
                begin.flags=VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
                begin.pInheritanceInfo=&inherit;
                const auto ready=segment.cmd ? vkResetCommandBuffer(segment.cmd,0)
                                             : vkAllocateCommandBuffers(device,&alloc,&segment.cmd);
                if (ready || vkBeginCommandBuffer(segment.cmd,&begin)) return false;
                emit(segment.cmd,vp,sc,first,end);
                return vkEndCommandBuffer(segment.cmd)==VK_SUCCESS;
            },
            [&](Segment& segment,bool hit,uint32_t) {
                vkCmdExecuteCommands(cmd,1,&segment.cmd);
                RncCoreHit(hit ? 29 : 28);
            });
    }
    if (covered<pending.items.size()) emit(cmd,vp,sc,covered,pending.items.size());
    pending.items.clear();
    // A secondary invalidates primary bindings. Re-establish the region even
    // when the next operation is another batch, an overlay or a partial change.
    state.begin(cmd);
    if (covered) {
        vkCmdSetViewport(cmd,0,1,&vp);
        vkCmdSetScissor(cmd,0,1,&sc);
    }
    state.viewport.changed(vp);
    state.scissor.changed(sc);
    dirty=true;
}

static void begin(VkCommandBuffer cmd) {
    for (auto& f:context.frames) if (f.owner==cmd) {
        f.restart();
        break;
    }
}
} // namespace rnc::batch

extern "C" bool RncGpuBatchAvailable() {
    auto& b=rnc::batch::context;
    return b.device && !b.failed;
}

extern "C" void RncGpuRegisterProgram(VkShaderModule source,const RncGpuProgram* program) {
    auto& b=rnc::batch::context;
    auto it=b.programs.find(source);
    if (it!=b.programs.end()) {
        vkDestroyShaderModule(b.device,it->second.vs,nullptr);
        vkDestroyShaderModule(b.device,it->second.fs,nullptr);
        b.programs.erase(it);
    }
    // Pipelines keep their own compiled code. An ID is never recycled while
    // an old pipeline could still be referenced by a recorded segment.
    if (!program || !b.device || b.nextProgram==UINT32_MAX) return;
    rnc::batch::Program entry{++b.nextProgram};
    VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module.codeSize=program->vertexBytes;
    module.pCode=program->vertex;
    if (vkCreateShaderModule(b.device,&module,nullptr,&entry.vs)) return;
    module.codeSize=program->fragmentBytes;
    module.pCode=program->fragment;
    if (vkCreateShaderModule(b.device,&module,nullptr,&entry.fs)) {
        vkDestroyShaderModule(b.device,entry.vs,nullptr);
        return;
    }
    entry.rigidPosition=program->rigidPosition;
    b.programs.emplace(source,entry);
}

extern "C" bool RncGpuRigidPosition(VkShaderModule source) {
    auto& programs=rnc::batch::context.programs;
    auto it=programs.find(source);
    return it!=programs.end() && it->second.rigidPosition;
}

extern "C" uint32_t RncGpuProgramId(VkShaderModule source) {
    auto& programs=rnc::batch::context.programs;
    auto it=programs.find(source);
    return it==programs.end() ? 0 : it->second.id;
}

extern "C" bool RncGpuBeforeDirect(VkCommandBuffer cmd) {
    auto& b=rnc::batch::context;
    if (!b.frame || b.frame->owner!=cmd) return false;
    b.flush(cmd);
    bool changed=b.dirty;
    b.dirty=false;
    return changed;
}

extern "C" void RncGpuForgetMesh(VkBuffer buffer) {
    for (auto& f:rnc::batch::context.frames) f.shapes.erase(buffer);
}

extern "C" bool RncGpuLastIndirect(VkCommandBuffer cmd,VkBuffer* buffer,uint32_t* index) {
    auto* f=rnc::batch::context.frame;
    if (!f || f->owner!=cmd || !f->submitted) return false;
    *buffer=f->arguments.buffer;
    *index=f->submitted-1;
    return true;
}

extern "C" bool RncGpuBatchMesh(VkCommandBuffer cmd,const RncGpuMesh* mesh,const RncGpuMaterial* material,
        const RncGpuPipeline* pipe,const RncGpuProgram* program,uint32_t first,uint32_t count) {
    using namespace rnc::batch;
    auto& b=context;
    auto* s=recordings.find(cmd);
    if (!b.frame || b.frame->owner!=cmd || !b.pass || b.failed || !s || !s->viewport.valid || !s->scissor.valid ||
        (pipe->program && (!material->packed || material->packedBytes>offsetof(Model,texture))) ||
        !count || first>mesh->indexCount || count>mesh->indexCount-first ||
        (pipe->topology!=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST && pipe->topology!=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP))
        return false;
    auto& f=*b.frame;
    if (f.submitted>=capacity) return false;
    if ((!b.layout && !b.setup(*program)) || (!f.set && !b.allocate(f))) {
        b.failed=true;
        return false;
    }
    Shape shape;
    if (pipe->skin && (!b.skinVS || !material->bones || pipe->program)) return false;
    if (!f.pack(*mesh,pipe->skin!=0,shape)) return false;
    const auto pipeline=b.pipeline(*pipe);
    if (!pipeline) return false;
    const uint32_t texture=f.texture(material->image);
    if (texture>=imageCount) return false;
    unsigned pose=0;
    if (pipe->skin && !f.palette.append(f.poses.data,material->bones,pose)) return false;
    const auto index=f.submitted++;
    auto& model=static_cast<Model*>(f.models.data)[index];
    if (pipe->program) {
        std::memcpy(&model,material->packed,material->packedBytes);
    } else {
        std::memcpy(model.scene,material->scene,sizeof(model.scene));
        std::memcpy(model.object,material->object,sizeof(model.object));
        std::memcpy(model.draw,material->draw,sizeof(model.draw));
    }
    model.texture=texture;
    model.lighting=material->lighting;
    model.alphaTest=material->alphaTest;
    model.pose=pose;
    static_cast<VkDrawIndexedIndirectCommand*>(f.arguments.data)[index]=
        {count,1,shape.first+first,int32_t(shape.base),index};
    b.pending.append(pipeline,index,b.maxDraws);
    RncCoreHit(26);
    return true;
}

// Only the direct archives route device and render-pass lifetime here.
// Preserve their original creation request if any optional capability fails.
RESULT(CreateDevice)(VkPhysicalDevice physical,const VkDeviceCreateInfo* original,
                     const VkAllocationCallbacks* allocator,VkDevice* out) {
    using namespace rnc::batch;
    auto fallback=[&] { return vkCreateDevice(physical,original,allocator,out); };
    if (context.device || original->pNext || !original->pEnabledFeatures ||
        original->queueCreateInfoCount!=1 || std::getenv("RNC_DISABLE_GPU_BATCH")) return fallback();
    uint32_t count=0;
    if (vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr)) return fallback();
    std::vector<VkExtensionProperties> extensions(count);
    if (vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,extensions.data())) return fallback();
    auto supports=[&](const char* name) {
        for (const auto& ext:extensions) if (!std::strcmp(ext.extensionName,name)) return true;
        return false;
    };
    if (!supports(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME)) return fallback();
    VkPhysicalDeviceDescriptorIndexingProperties limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&limits};
    vkGetPhysicalDeviceProperties2(physical,&props);
    if (props.properties.apiVersion<VK_API_VERSION_1_1 ||
        limits.maxDescriptorSetUpdateAfterBindSamplers<imageCount ||
        limits.maxDescriptorSetUpdateAfterBindSampledImages<imageCount ||
        limits.maxPerStageDescriptorUpdateAfterBindSamplers<imageCount ||
        limits.maxPerStageDescriptorUpdateAfterBindSampledImages<imageCount ||
        limits.maxPerStageUpdateAfterBindResources<=imageCount ||
        limits.maxDescriptorSetUpdateAfterBindStorageBuffers<2 ||
        limits.maxPerStageDescriptorUpdateAfterBindStorageBuffers<2 ||
        limits.maxUpdateAfterBindDescriptorsInAllPools<2*(imageCount+2)) return fallback();
    VkPhysicalDeviceNestedCommandBufferFeaturesEXT nested{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_NESTED_COMMAND_BUFFER_FEATURES_EXT};
    VkPhysicalDeviceDescriptorIndexingFeatures indexing{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
    if (supports(VK_EXT_NESTED_COMMAND_BUFFER_EXTENSION_NAME)) indexing.pNext=&nested;
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&indexing};
    vkGetPhysicalDeviceFeatures2(physical,&features);
    if (!features.features.multiDrawIndirect || !features.features.drawIndirectFirstInstance ||
        !indexing.shaderSampledImageArrayNonUniformIndexing || !indexing.descriptorBindingPartiallyBound ||
        !indexing.descriptorBindingSampledImageUpdateAfterBind) return fallback();
    auto request=*original;
    auto enabled=*request.pEnabledFeatures;
    enabled.multiDrawIndirect=enabled.drawIndirectFirstInstance=VK_TRUE;
    request.pEnabledFeatures=&enabled;
    std::vector<const char*> names;
    for (uint32_t i=0;i<original->enabledExtensionCount;++i) names.push_back(original->ppEnabledExtensionNames[i]);
    names.push_back(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME);
    indexing={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
    indexing.shaderSampledImageArrayNonUniformIndexing=VK_TRUE;
    indexing.descriptorBindingPartiallyBound=VK_TRUE;
    indexing.descriptorBindingSampledImageUpdateAfterBind=VK_TRUE;
    if (nested.nestedCommandBuffer && !std::getenv("RNC_DISABLE_GPU_REPLAY")) {
        nested.nestedCommandBufferSimultaneousUse=VK_FALSE;
        indexing.pNext=&nested;
        names.push_back(VK_EXT_NESTED_COMMAND_BUFFER_EXTENSION_NAME);
    }
    request.pNext=&indexing;
    request.enabledExtensionCount=uint32_t(names.size());
    request.ppEnabledExtensionNames=names.data();
    if (vkCreateDevice(physical,&request,allocator,out)!=VK_SUCCESS) return fallback();
    context.device=*out;
    context.physical=physical;
    context.family=request.pQueueCreateInfos->queueFamilyIndex;
    context.mixed=indexing.pNext!=nullptr;
    context.maxDraws=props.properties.limits.maxDrawIndirectCount;
    return VK_SUCCESS;
}

GPU(DestroyDevice)(VkDevice device,const VkAllocationCallbacks* allocator) {
    auto& b=rnc::batch::context;
    if (b.device==device) b.close();
    vkDestroyDevice(device,allocator);
}
GPU(DestroyRenderPass)(VkDevice device,VkRenderPass pass,const VkAllocationCallbacks* allocator) {
    auto& b=rnc::batch::context;
    if (b.device==device) {
        // Direct renderer waits idle before tearing down its passes.
        for (auto& f:b.frames) f.replay.visit([&](auto& segment) {
            if (segment.key.pass==pass) { segment.valid=false; segment.key={}; }
        });
        std::erase_if(b.pipelines,[&](const auto& p) {
            if (p.pass!=pass) return false;
            if (p.handle) vkDestroyPipeline(device,p.handle,nullptr);
            return true;
        });
    }
    vkDestroyRenderPass(device,pass,allocator);
}
GPU(CmdBeginRenderPass)(VkCommandBuffer cmd,const VkRenderPassBeginInfo* info,VkSubpassContents contents) {
    auto& b=rnc::batch::context;
    if (b.device && !b.failed && contents==VK_SUBPASS_CONTENTS_INLINE && recordings.find(cmd)) {
        for (auto& f:b.frames) if (!f.owner || f.owner==cmd) {
            f.owner=cmd;
            b.frame=&f;
            b.pass=info->renderPass;
            if (b.mixed) contents=VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_EXT;
            break;
        }
    }
    vkCmdBeginRenderPass(cmd,info,contents);
}
GPU(CmdEndRenderPass)(VkCommandBuffer cmd) {
    auto& b=rnc::batch::context;
    if (b.frame && b.frame->owner==cmd) {
        b.flush(cmd);
        b.frame=nullptr;
        b.pass=VK_NULL_HANDLE;
        b.dirty=false;
    }
    vkCmdEndRenderPass(cmd);
}
GPU(CmdClearAttachments)(VkCommandBuffer cmd,uint32_t count,const VkClearAttachment* attachments,
                         uint32_t rectCount,const VkClearRect* rects) {
    rnc::batch::context.flush(cmd);
    vkCmdClearAttachments(cmd,count,attachments,rectCount,rects);
}
