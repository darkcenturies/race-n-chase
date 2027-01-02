// Windowless Vulkan integration fixture. No game inputs or swapchain.
#include "VulkanCommands.cpp"
#include "VkBatchShaders.inc"
#include <cstdio>
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
#define VK(x) CHECK((x)==VK_SUCCESS)
static unsigned hits[32]{};
void RncCoreHit(unsigned i) { ++hits[i]; }

struct Image {
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory memory{};
    void create(VkPhysicalDevice physical,VkDevice device,VkImageUsageFlags use) {
        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType=VK_IMAGE_TYPE_2D;
        i.format=VK_FORMAT_R8G8B8A8_UNORM;
        i.extent={64,64,1};
        i.mipLevels=i.arrayLayers=1;
        i.samples=VK_SAMPLE_COUNT_1_BIT;
        i.usage=use;
        VK(vkCreateImage(device,&i,nullptr,&image));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device,image,&req);
        VkPhysicalDeviceMemoryProperties mem;
        vkGetPhysicalDeviceMemoryProperties(physical,&mem);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize=req.size;
        while (!(req.memoryTypeBits&(1u<<a.memoryTypeIndex))) ++a.memoryTypeIndex;
        VK(vkAllocateMemory(device,&a,nullptr,&memory));
        VK(vkBindImageMemory(device,image,memory,0));
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image=image;
        v.viewType=VK_IMAGE_VIEW_TYPE_2D;
        v.format=i.format;
        v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VK(vkCreateImageView(device,&v,nullptr,&view));
    }
    void close(VkDevice device) {
        vkDestroyImageView(device,view,nullptr);
        vkDestroyImage(device,image,nullptr);
        vkFreeMemory(device,memory,nullptr);
    }
};

int main() try {
    using namespace rnc::batch;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo=&app;
    VkInstance instance;
    VK(vkCreateInstance(&ci,nullptr,&instance));
    unsigned n=0;
    VK(vkEnumeratePhysicalDevices(instance,&n,nullptr));
    CHECK(n>0);
    std::vector<VkPhysicalDevice> devices(n);
    VK(vkEnumeratePhysicalDevices(instance,&n,devices.data()));
    VkPhysicalDevice physical=devices.front();
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physical,&props);
    printf("%s\n",props.deviceName);
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,nullptr);
    std::vector<VkQueueFamilyProperties> families(n);
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,families.data());
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    float priority=1;
    q.queueCount=1;
    q.pQueuePriorities=&priority;
    while (q.queueFamilyIndex<n && !(families[q.queueFamilyIndex].queueFlags&VK_QUEUE_GRAPHICS_BIT)) ++q.queueFamilyIndex;
    CHECK(q.queueFamilyIndex<n);
    VkPhysicalDeviceFeatures enabled{};
    VkDeviceCreateInfo req{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    req.queueCreateInfoCount=1;
    req.pQueueCreateInfos=&q;
    req.pEnabledFeatures=&enabled;
    VkDevice device;
    VK(RncGpuCreateDevice(physical,&req,nullptr,&device));
    if (!context.device) {
        RncGpuDestroyDevice(device,nullptr);
        vkDestroyInstance(instance,nullptr);
        puts("Direct fallback selected");
        return std::getenv("RNC_DISABLE_GPU_BATCH") ? 0 : 77;
    }
    VkQueue queue;
    vkGetDeviceQueue(device,q.queueFamilyIndex,0,&queue);
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex=q.queueFamilyIndex;
    poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkCommandPool pool;
    VK(vkCreateCommandPool(device,&poolInfo,nullptr,&pool));
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool=pool;
    alloc.commandBufferCount=2;
    VkCommandBuffer commands[2]{};
    VK(vkAllocateCommandBuffers(device,&alloc,commands));
    Image output,texture;
    output.create(physical,device,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    texture.create(physical,device,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    VkSampler sampler;
    VK(vkCreateSampler(device,&si,nullptr,&sampler));
    VkAttachmentDescription color{};
    color.format=VK_FORMAT_R8G8B8A8_UNORM;
    color.samples=VK_SAMPLE_COUNT_1_BIT;
    color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    color.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.colorAttachmentCount=1;
    sub.pColorAttachments=&ref;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount=rp.subpassCount=1;
    rp.pAttachments=&color;
    rp.pSubpasses=&sub;
    VkRenderPass pass;
    VK(vkCreateRenderPass(device,&rp,nullptr,&pass));
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass=pass;
    fi.attachmentCount=1;
    fi.pAttachments=&output.view;
    fi.width=fi.height=64;
    fi.layers=1;
    VkFramebuffer fb;
    VK(vkCreateFramebuffer(device,&fi,nullptr,&fb));
    Buffer read;
    CHECK(read.create(physical,device,64*64*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT));
    Buffer second;
    CHECK(second.create(physical,device,4,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT));
    struct Point { float x,y,z; uint32_t color; float weights[4]; uint32_t joints; };
    Point vertices[]={{-.20f,-.2f,0,~0u},{.2f,-.2f,0,~0u},{-.2f,.2f,0,~0u},{.2f,.2f,0,~0u}};
    uint16_t indices[]={0,1,2,2,1,3};
    for (auto& vertex:vertices) vertex.weights[0]=1;
    // The test only uses the two buffer handles as unique mesh identifiers.
    RncGpuMesh mesh{read.buffer,read.buffer,reinterpret_cast<unsigned char*>(vertices),indices,
                    4,6,sizeof(Point),0,~0u,12,~0u,16,32};
    RncGpuPipeline pipe{};
    pipe.samples=VK_SAMPLE_COUNT_1_BIT;
    pipe.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const RncGpuProgram shader{rnc_vert,rnc_frag,sizeof(rnc_vert),sizeof(rnc_frag),
                                false,rnc_skin,sizeof(rnc_skin)};
    float bones[64*16]{};
    for (int i=0;i<16;i+=5) bones[i]=1;
    float scene[32]{},object[148]{},draw[52]{};
    for (int i=0;i<16;i+=5) scene[i]=scene[16+i]=object[i]=1;
    draw[0]=-1; draw[1]=2; draw[7]=1; draw[15]=1;
    RncGpuMaterial material{{sampler,texture.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},scene,object,draw,0,1};
    material.bones=bones;
    for (int frame=0;frame<8;++frame) {
        auto cmd=commands[frame%2];
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK(RncGpuBeginCommandBuffer(cmd,&begin));
        if (!frame) {
            VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            bar.image=texture.image;
            bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            bar.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            bar.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,
                                 0,nullptr,0,nullptr,1,&bar);
            VkClearColorValue white{{1,1,1,1}};
            vkCmdClearColorImage(cmd,texture.image,bar.newLayout,&white,1,&bar.subresourceRange);
            bar.oldLayout=bar.newLayout;
            bar.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            bar.srcAccessMask=bar.dstAccessMask;
            bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,
                                 0,nullptr,0,nullptr,1,&bar);
        }
        VkClearValue black{};
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass=pass;
        render.framebuffer=fb;
        render.renderArea.extent={64,64};
        render.clearValueCount=1;
        render.pClearValues=&black;
        RncGpuCmdBeginRenderPass(cmd,&render,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp{0,64,64,-64,0,1};
        RncGpuCmdSetViewport(cmd,0,1,&vp);
        RncGpuCmdSetScissor(cmd,0,1,&render.renderArea);
        CHECK(!RncGpuBatchMesh(cmd,&mesh,&material,&pipe,&shader,1,6));
        scene[28]=(frame>=4 ? .25f : 0);
        // Keep the bottom row stationary in world space while the camera
        // moves. Replayed commands must pick up the opposing bone movement.
        bones[12]=-scene[28];
        if (frame==6) {
            RncGpuForgetMesh(read.buffer);
            RncGpuForgetMesh(second.buffer);
            for (auto& vertex:vertices) vertex.color=0xff808080;
        }
        for (unsigned i=0;i<4;i++) {
            pipe.skin=i>=2;
            mesh.vertex=pipe.skin ? second.buffer : read.buffer;
            object[12]=(i&1) ? .5f : -.5f;
            object[13]=(i&2) ? -.5f : .5f;
            draw[12]=float(i&1); draw[13]=float((i>>1)&1); draw[14]=(frame>=4 ? 1.f : 0.f);
            CHECK(RncGpuBatchMesh(cmd,&mesh,&material,&pipe,&shader,0,6));
            VkBuffer args{};
            uint32_t slot=0;
            CHECK(RncGpuLastIndirect(cmd,&args,&slot) && args && slot==i);
        }
        // Add then remove an unstable tail on both frame slots. The first
        // four draws should replay, the fifth must use live data or disappear.
        const bool extra=frame==4 || frame==5;
        if (extra) {
            object[12]=-scene[28];
            object[13]=0;
            pipe.skin=0;
            mesh.vertex=read.buffer;
            draw[12]=draw[13]=draw[14]=1;
            CHECK(RncGpuBatchMesh(cmd,&mesh,&material,&pipe,&shader,0,6));
        }
        CHECK(RncGpuBeforeDirect(cmd));
        CHECK(!RncGpuBeforeDirect(cmd));
        RncGpuCmdEndRenderPass(cmd);
        VkMemoryBarrier memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        memory.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        memory.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0,1,&memory,0,nullptr,0,nullptr);
        VkBufferImageCopy copy{};
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent={64,64,1};
        vkCmdCopyImageToBuffer(cmd,output.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,read.buffer,1,&copy);
        memory.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        memory.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&memory,0,nullptr,0,nullptr);
        VK(RncGpuEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;
        submit.pCommandBuffers=&cmd;
        VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        VK(vkQueueWaitIdle(queue));
        CHECK(static_cast<uint32_t*>(read.data)[32+32*64]==(extra ? ~0u : 0u));
        for (unsigned i=0;i<4;++i) {
            unsigned pixel=(16+(i&1)*32)+(16+(i>>1)*32)*64;
            const auto* pixels=static_cast<uint32_t*>(read.data);
            bool moved=frame>=4 && i<2;
            if (moved) CHECK(pixels[pixel]==0);
            unsigned value=frame>=6 ? 128 : 255;
            unsigned expected=0xff000000u|(i&1 ? value : 0)|(i&2 ? value<<8 : 0)|(frame>=4 ? value<<16 : 0);
            CHECK(pixels[pixel+(moved ? 8 : 0)]==expected);
        }
    }
    printf("Meshes %u, recorded multi-draws %u, secondary recordings %u, replays %u\n",
           hits[26],hits[27],hits[28],hits[29]);
    CHECK(hits[26]==34 && hits[27]>0);
    if (context.mixed) CHECK(hits[28]==2 && hits[29]==4);
    else CHECK(!hits[28] && !hits[29]);
    second.close(device);
    read.close(device);
    vkDestroyCommandPool(device,pool,nullptr);
    vkDestroyFramebuffer(device,fb,nullptr);
    RncGpuDestroyRenderPass(device,pass,nullptr);
    vkDestroySampler(device,sampler,nullptr);
    texture.close(device);
    output.close(device);
    RncGpuDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
    puts("PASS");
    return 0;
} catch(const std::exception& e) {
    fprintf(stderr,"FAIL: %s\n",e.what());
    return 1;
}
