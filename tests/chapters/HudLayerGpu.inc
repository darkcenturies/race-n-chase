// Windowless pixel check on the real coherent indirect, vertex and index buffer.
#include "HudVert.inc"
#include "HudFrag.inc"

enum class Pass { Hud, Screen, World };
static void rasterPass(VkPhysicalDevice physical,VkDevice device,Vulkan& cache,Pass mode) {
    constexpr unsigned size=32;
    VkQueue queue{};
    vkGetDeviceQueue(device,0,0,&queue);
    auto memory=[&](VkMemoryRequirements req,VkMemoryPropertyFlags flags) {
        VkPhysicalDeviceMemoryProperties mem{};
        vkGetPhysicalDeviceMemoryProperties(physical,&mem);
        VkMemoryAllocateInfo a{};
        a.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        a.allocationSize=req.size;
        while(a.memoryTypeIndex<mem.memoryTypeCount &&
              (!(req.memoryTypeBits&(1u<<a.memoryTypeIndex)) ||
               (mem.memoryTypes[a.memoryTypeIndex].propertyFlags&flags)!=flags)) ++a.memoryTypeIndex;
        CHECK(a.memoryTypeIndex<mem.memoryTypeCount);
        VkDeviceMemory out{};
        CHECK(vkAllocateMemory(device,&a,nullptr,&out)==VK_SUCCESS);
        return out;
    };
    VkBufferCreateInfo bi{};
    bi.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.size=size*size*4;
    VkBuffer read{};
    CHECK(vkCreateBuffer(device,&bi,nullptr,&read)==VK_SUCCESS);
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device,read,&req);
    auto readMem=memory(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    CHECK(vkBindBufferMemory(device,read,readMem,0)==VK_SUCCESS);
    void* pixels{};
    CHECK(vkMapMemory(device,readMem,0,bi.size,0,&pixels)==VK_SUCCESS);

    VkImageCreateInfo image{};
    image.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType=VK_IMAGE_TYPE_2D;
    image.extent={size,size,1};
    image.format=VK_FORMAT_R8G8B8A8_UNORM;
    image.arrayLayers=image.mipLevels=1;
    image.samples=VK_SAMPLE_COUNT_1_BIT;
    image.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VkImage target{};
    CHECK(vkCreateImage(device,&image,nullptr,&target)==VK_SUCCESS);
    vkGetImageMemoryRequirements(device,target,&req);
    auto colorMem=memory(req,0);
    CHECK(vkBindImageMemory(device,target,colorMem,0)==VK_SUCCESS);
    VkImageViewCreateInfo view{};
    view.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image=target;
    view.viewType=VK_IMAGE_VIEW_TYPE_2D;
    view.format=image.format;
    view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkImageView attachment{};
    CHECK(vkCreateImageView(device,&view,nullptr,&attachment)==VK_SUCCESS);

    VkAttachmentDescription color{};
    color.format=image.format;
    color.samples=image.samples;
    color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    color.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.colorAttachmentCount=1;
    sub.pColorAttachments=&ref;
    VkRenderPassCreateInfo pass{};
    pass.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount=pass.subpassCount=1;
    pass.pAttachments=&color;
    pass.pSubpasses=&sub;
    VkRenderPass rp{};
    CHECK(vkCreateRenderPass(device,&pass,nullptr,&rp)==VK_SUCCESS);
    VkFramebufferCreateInfo fi{};
    fi.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass=rp;
    fi.pAttachments=&attachment;
    fi.attachmentCount=fi.layers=1;
    fi.width=fi.height=size;
    VkFramebuffer fb{};
    CHECK(vkCreateFramebuffer(device,&fi,nullptr,&fb)==VK_SUCCESS);

    VkPipelineLayoutCreateInfo li{};
    li.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    VkPipelineLayout layout{};
    CHECK(vkCreatePipelineLayout(device,&li,nullptr,&layout)==VK_SUCCESS);
    auto stage=[&](const auto& code,VkShaderStageFlagBits type) {
        VkShaderModuleCreateInfo info{};
        info.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize=sizeof(code);
        info.pCode=code;
        VkPipelineShaderStageCreateInfo out{};
        out.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        out.stage=type;
        out.pName="main";
        CHECK(vkCreateShaderModule(device,&info,nullptr,&out.module)==VK_SUCCESS);
        return out;
    };
    const VkPipelineShaderStageCreateInfo shader[]={stage(hudVert,VK_SHADER_STAGE_VERTEX_BIT),
                                                   stage(hudFrag,VK_SHADER_STAGE_FRAGMENT_BIT)};
    VkVertexInputBindingDescription binding{0,28,VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[]={{0,0,VK_FORMAT_R32G32_SFLOAT,0},{1,0,VK_FORMAT_R8G8B8A8_UNORM,16}};
    if(mode==Pass::World) {
        binding.stride=36;
        attrs[1].offset=24;
        attrs[1].format=VK_FORMAT_B8G8R8A8_UNORM;
    }
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount=1;
    vi.pVertexBindingDescriptions=&binding;
    vi.vertexAttributeDescriptionCount=2;
    vi.pVertexAttributeDescriptions=attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkViewport viewport{0,0,float(size),float(size),0,1};
    VkRect2D rect{{0,0},{size,size}};
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.scissorCount=vp.viewportCount=1;
    vp.pScissors=&rect;
    vp.pViewports=&viewport;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples=image.samples;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask=15;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount=1;
    cb.pAttachments=&blend;
    VkGraphicsPipelineCreateInfo gp{};
    gp.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp.stageCount=2;
    gp.pStages=shader;
    gp.pVertexInputState=&vi;
    gp.pInputAssemblyState=&ia;
    gp.pViewportState=&vp;
    gp.pRasterizationState=&rs;
    gp.pMultisampleState=&ms;
    gp.pColorBlendState=&cb;
    gp.layout=layout;
    gp.renderPass=rp;
    VkPipeline pipe{};
    CHECK(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gp,nullptr,&pipe)==VK_SUCCESS);
    VkCommandPoolCreateInfo pc{};
    pc.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    VkCommandPool pool{};
    CHECK(vkCreateCommandPool(device,&pc,nullptr,&pool)==VK_SUCCESS);
    VkCommandBufferAllocateInfo ai{};
    ai.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool=pool;
    ai.commandBufferCount=1;
    VkCommandBuffer cmd{};
    CHECK(vkAllocateCommandBuffers(device,&ai,&cmd)==VK_SUCCESS);
    unsigned copies=0;
    for(unsigned frame=0;frame<6;++frame) {
        cache.begin(frame%2,physical,device);
        CHECK(vkResetCommandPool(device,pool,0)==VK_SUCCESS);
        VkCommandBufferBeginInfo begin{};
        begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        CHECK(vkBeginCommandBuffer(cmd,&begin)==VK_SUCCESS);
        VkClearValue clear{};
        VkRenderPassBeginInfo render{};
        render.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        render.renderPass=rp;
        render.framebuffer=fb;
        render.renderArea=rect;
        render.clearValueCount=1;
        render.pClearValues=&clear;
        vkCmdBeginRenderPass(cmd,&render,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
        auto quad=[&](float x,float right,uint32_t rgba) {
            struct Vertex { float x,y,z,w; uint32_t color; float u,v; };
            Vertex vertices[]={{x,-1,0,1,rgba,0,0},{right,-1,0,1,rgba,0,0},
                               {right,1,0,1,rgba,0,0},{x,1,0,1,rgba,0,0}};
            if(mode!=Pass::Hud) {
                using rnc::particle::Layout;
                rnc::particle::Packet packet{};
                VkBuffer buffer{};
                if(mode==Pass::Screen) {
                    const Vertex list[]={vertices[0],vertices[1],vertices[2],vertices[3],vertices[0],vertices[2]};
                    CHECK(cache.sprites(list,6,Layout::Screen,packet,buffer));
                } else {
                    struct World { float x,y,z,nx,ny,nz; uint32_t color; float u,v; };
                    World list[6]{};
                    const unsigned corner[]={0,2,1,2,0,3};
                    for(unsigned i=0;i<6;++i) {
                        list[i].x=vertices[corner[i]].x;
                        list[i].y=vertices[corner[i]].y;
                        list[i].nx=float(i+frame);
                        list[i].color=(rgba&0xff00ff00u)|((rgba&255u)<<16)|((rgba>>16)&255u);
                    }
                    CHECK(cache.sprites(list,6,Layout::World,packet,buffer));
                }
                copies+=packet.changed;
                const VkDeviceSize offset=packet.vertices;
                vkCmdBindVertexBuffers(cmd,0,1,&buffer,&offset);
                vkCmdBindIndexBuffer(cmd,buffer,packet.indices,VK_INDEX_TYPE_UINT16);
                Vulkan::replay(cmd,buffer,packet);
                return;
            }
            Packet packet{};
            VkBuffer buffer{};
            CHECK(cache.stage({vertices,sizeof(vertices),nullptr,0,Format::Raw},Primitive::Fan,packet,buffer,
                [&](void* dst,const void* src,unsigned n) {
                    ++copies;
                    std::memcpy(dst,src,n*sizeof(Vertex));
                    return true;
                }));
            VkDeviceSize offset=Vulkan::vertexBase;
            vkCmdBindVertexBuffers(cmd,0,1,&buffer,&offset);
            vkCmdBindIndexBuffer(cmd,buffer,Vulkan::indexBase,VK_INDEX_TYPE_UINT16);
            cache.emit(cmd,packet,true);
        };
        quad(-1,1,0xff0000ffu);
        const uint32_t right=frame<4 ? 0xff00ff00u : 0xff00ffffu;
        quad(0,1,right);
        cache.barrier();
        quad(-0.25f,0.25f,0xffff0000u);
        vkCmdEndRenderPass(cmd);
        VkMemoryBarrier barrier{};
        barrier.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        VkBufferImageCopy copy{};
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent=image.extent;
        vkCmdCopyImageToBuffer(cmd,target,color.finalLayout,read,1,&copy);
        barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        CHECK(vkEndCommandBuffer(cmd)==VK_SUCCESS);
        VkSubmitInfo submit{};
        submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount=1;
        submit.pCommandBuffers=&cmd;
        CHECK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE)==VK_SUCCESS);
        CHECK(vkQueueWaitIdle(queue)==VK_SUCCESS);
        for(unsigned i=0;i<size*size;++i) {
            const unsigned x=i%size;
            CHECK(static_cast<const uint32_t*>(pixels)[i]==(x<12 ? 0xff0000ffu : x<20 ? 0xffff0000u : right));
        }
    }
    CHECK(copies==8);
    std::printf("%s: 6 frames, 6144 checked pixels, 18 ordered quads, 8 uploads\n",
                mode==Pass::Hud ? "HUD" : mode==Pass::Screen ? "Screen particles" : "World particles");
    cache.close();
    vkDestroyCommandPool(device,pool,nullptr);
    vkDestroyPipeline(device,pipe,nullptr);
    for(auto& sh:shader) vkDestroyShaderModule(device,sh.module,nullptr);
    vkDestroyPipelineLayout(device,layout,nullptr);
    vkDestroyFramebuffer(device,fb,nullptr);
    vkDestroyRenderPass(device,rp,nullptr);
    vkDestroyImageView(device,attachment,nullptr);
    vkDestroyImage(device,target,nullptr);
    vkFreeMemory(device,colorMem,nullptr);
    vkUnmapMemory(device,readMem);
    vkDestroyBuffer(device,read,nullptr);
    vkFreeMemory(device,readMem,nullptr);
}

static void rasterTest(VkPhysicalDevice physical,VkDevice device,Vulkan& cache) {
    rasterPass(physical,device,cache,Pass::Hud);
    rasterPass(physical,device,cache,Pass::Screen);
    rasterPass(physical,device,cache,Pass::World);
}
