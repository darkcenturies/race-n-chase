// Standalone, windowless Vulkan test. Compile with generated Occlusion*.inc
// from occlusioncore.shaders. Use RNC_TEST_HOSTED for its hosted_layout build.
#include "OcclusionDepth.h"
#include <cstdio>
#include <limits>
#include <vector>

using namespace rnc_occlusion;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Failed at %d: %s\n",__LINE__,#x); return 1; } } while (0)
#define VK(x) CHECK((x)==VK_SUCCESS)

int main()
{
    VkApplicationInfo app{};
    app.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo create{};
    create.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create.pApplicationInfo=&app;
    VkInstance instance{};
    VK(vkCreateInstance(&create,nullptr,&instance));
    uint32_t count=0;
    VK(vkEnumeratePhysicalDevices(instance,&count,nullptr));
    CHECK(count);
    std::vector<VkPhysicalDevice> devices(count);
    VK(vkEnumeratePhysicalDevices(instance,&count,devices.data()));
    VkPhysicalDevice physical=devices[0];
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical,&props);
    std::printf("Vulkan device %s\n",props.deviceName);
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,families.data());
    constexpr VkQueueFlags required=VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT;
    uint32_t family=0;
    while (family<count && (families[family].queueFlags&required)!=required) ++family;
    CHECK(family<count);
    const float priority=1;
    VkDeviceQueueCreateInfo q{};
    q.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    q.queueCount=1;
    q.queueFamilyIndex=family;
    q.pQueuePriorities=&priority;
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.pQueueCreateInfos=&q;
    deviceInfo.queueCreateInfoCount=1;
    VkDevice device{};
    VK(vkCreateDevice(physical,&deviceInfo,nullptr,&device));
    VkQueue queue{};
    vkGetDeviceQueue(device,family,0,&queue);

    constexpr VkExtent2D extent{257,193}; // partial right and bottom tiles
    constexpr VkFormat format=VK_FORMAT_D32_SFLOAT;
    VkImageCreateInfo imageInfo{};
    imageInfo.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType=VK_IMAGE_TYPE_2D;
    imageInfo.format=format;
    imageInfo.samples=VK_SAMPLE_COUNT_1_BIT;
    imageInfo.extent={extent.width,extent.height,1};
    imageInfo.mipLevels=imageInfo.arrayLayers=1;
    imageInfo.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage image{};
    VK(vkCreateImage(device,&imageInfo,nullptr,&image));
    VkMemoryRequirements mem{};
    vkGetImageMemoryRequirements(device,image,&mem);
    VkMemoryAllocateInfo allocation{};
    allocation.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize=mem.size;
    CHECK(mem.memoryTypeBits);
    while (!(mem.memoryTypeBits&(1u<<allocation.memoryTypeIndex))) ++allocation.memoryTypeIndex;
    VkDeviceMemory memory{};
    VK(vkAllocateMemory(device,&allocation,nullptr,&memory));
    VK(vkBindImageMemory(device,image,memory,0));

    Depth depth;
    CHECK(depth.open(physical,device,image,format,extent));
    Buffer grouped;
    CHECK(grouped.create(physical,device,8*sizeof(VkDrawIndexedIndirectCommand),true,VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT));
    auto* batch=static_cast<VkDrawIndexedIndirectCommand*>(grouped.cpu);
    VkAttachmentDescription attachment{};
    attachment.format=format;
    attachment.samples=VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ref{0,attachment.finalLayout};
    VkSubpassDescription subpass{};
    subpass.pDepthStencilAttachment=&ref;
    VkRenderPassCreateInfo passInfo{};
    passInfo.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    passInfo.attachmentCount=passInfo.subpassCount=1;
    passInfo.pAttachments=&attachment;
    passInfo.pSubpasses=&subpass;
    VkRenderPass pass{};
    VK(vkCreateRenderPass(device,&passInfo,nullptr,&pass));
    VkFramebufferCreateInfo targetInfo{};
    targetInfo.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    targetInfo.renderPass=pass;
    targetInfo.width=extent.width;
    targetInfo.height=extent.height;
    targetInfo.layers=targetInfo.attachmentCount=1;
    targetInfo.pAttachments=&depth.view;
    VkFramebuffer target{};
    VK(vkCreateFramebuffer(device,&targetInfo,nullptr,&target));
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex=family;
    VkCommandPool pool{};
    VK(vkCreateCommandPool(device,&poolInfo,nullptr,&pool));
    VkCommandBufferAllocateInfo cmdInfo{};
    cmdInfo.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdInfo.commandPool=pool;
    cmdInfo.commandBufferCount=1;
    VkCommandBuffer cmd{};
    VK(vkAllocateCommandBuffers(device,&cmdInfo,&cmd));

    for (unsigned frame=0;frame<4;++frame) {
        Frame& f=depth.slots[frame%Slots];
        f.begin();
        CHECK(f.queuedCount==0 && f.commands()->count==0);
        f.grouped=grouped.handle;
        VkCommandBufferBeginInfo begin{};
        begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        VK(vkBeginCommandBuffer(cmd,&begin));
        const bool clear=frame>=2;
        VkClearValue value{};
        value.depthStencil.depth=clear ? 1.f : .25f;
        VkRenderPassBeginInfo render{};
        render.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        render.renderPass=pass;
        render.framebuffer=target;
        render.renderArea.extent=extent;
        render.clearValueCount=1;
        render.pClearValues=&value;
        vkCmdBeginRenderPass(cmd,&render,VK_SUBPASS_CONTENTS_INLINE);
        // A single uncovered sample must keep the entire bounding box.
        VkClearAttachment hole{};
        hole.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
        hole.clearValue.depthStencil.depth=1.f;
        VkClearRect rect{{{128,48},{1,1}},0,1};
        vkCmdClearAttachments(cmd,1,&hole,1,&rect);
        vkCmdEndRenderPass(cmd);
        depth.dispatch(cmd,f,VK_IMAGE_ASPECT_DEPTH_BIT);

        // Just as in the renderer, draw data arrives after recording the
        // compute pass but before submitting this command buffer.
        float scene[32]{};
        for (int i=0;i<16;i+=5) scene[i]=scene[i+16]=1.f;
        float world[16]{};
        for (int i=0;i<16;i+=5) world[i]=1;
#ifdef RNC_TEST_HOSTED
        constexpr float y=-.5f;
#else
        constexpr float y=.5f;
#endif
        const float nan=std::numeric_limits<float>::quiet_NaN();
        auto add=[&](float x,float cy,float z,float r,int group=-1) {
            const Bounds box{{x-r,cy-r,z,0},{x+r,cy+r,z+.01f,0}};
#ifdef RNC_TEST_HOSTED
            (void)group;
            struct Hosted { float matrices[48],extra[124]; Bounds b; uint32_t flags[4]; };
            static_assert(sizeof(Hosted)==736);
            const uint32_t id=f.commands()->count++;
            auto& m=static_cast<Hosted*>(f.models.cpu)[id];
            std::memcpy(m.matrices,scene,sizeof(scene));
            std::memcpy(m.matrices+32,world,sizeof(world));
            m.b=box;
            m.flags[2]=id==7 ? 0u : 1u;
#else
            const int id=f.append(box,scene,world,group);
#endif
            f.commands()->commands[id]={3,1,1,0,0};
        };
        batch[3]={12,1,45,2,3};
        add(-.7f,y,0,.02f);      // hidden
        add(0,y,0,.02f);         // one pixel hole
        add(0,-y,0,.02f);        // mirrored position, hidden
        add(.3f,0,-.5f,.02f);    // equal
        add(.3f,0,-.6f,.02f);    // closer
        add(.3f,0,-1,.02f);      // near plane
        add(nan,0,0,.02f);       // unknown bounds
        add(.4f,0,0,.02f,3);     // grouped in direct, disabled in hosted
        add(.4f,0,0,.14f);       // medium tiles
        add(0,0,0,.45f);         // coarse tiles cross hole
        add(.99f,0,0,.01f);      // partial edge tile
        add(-.52f,0,0,.4f);       // coarse tiles fully blocked
        // Perspective projections translated far from the origin. Every box
        // contains the camera ray through the hole. The centre of its pixel
        // is exactly at 128.5, 48.5 in the odd-sized render target.
        scene[11]=1;
        scene[14]=-.2f;
        scene[15]=0;
        scene[28]=-2048;
        scene[29]=1024;
        scene[30]=-700;
        const float holeY=y*192.f/193.f;
        for (int i=0;i<512;++i) {
            const float distance=2.f+i*.5f;
            world[12]=2048;
            world[13]=-1024+distance*holeY;
            world[14]=700+distance;
            const float r=.002f*distance;
            add((i&1 ? .9f : -.9f)*r,(i&2 ? .9f : -.9f)*r,0,r);
        }
        f.active=false;
        CHECK(f.append({},scene,world,-1)<0);
#ifndef RNC_TEST_HOSTED
        CHECK(f.queuedCount && f.queuedCount==f.commands()->count);
#endif
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{};
        submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount=1;
        submit.pCommandBuffers=&cmd;
        VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        VK(vkQueueWaitIdle(queue));
        const auto* a=f.commands();
        std::printf("frame %u tested %u rejected %u\n",frame,a->tested,a->rejected);
        for (unsigned i=0;i<a->count;++i) {
            const bool hidden=!clear && (i==0 || i==2 || i==8 || i==11);
            CHECK(a->commands[i].instanceCount==(hidden ? 0u : 1u));
            CHECK(a->commands[i].indexCount==3 && a->commands[i].firstIndex==1);
        }
#ifdef RNC_TEST_HOSTED
        CHECK(a->tested==521 && a->rejected==(clear ? 0u : 4u));
        CHECK(batch[3].instanceCount==1);
#else
        CHECK(a->tested==522 && a->rejected==(clear ? 0u : 5u));
        CHECK(batch[3].instanceCount==(clear ? 1u : 0u));
#endif
        CHECK(batch[3].firstInstance==3 && batch[3].firstIndex==45 && batch[3].vertexOffset==2);
        VK(vkResetCommandPool(device,pool,0));
    }
    vkDestroyCommandPool(device,pool,nullptr);
    vkDestroyFramebuffer(device,target,nullptr);
    vkDestroyRenderPass(device,pass,nullptr);
    grouped.close(device);
    depth.close();
    vkDestroyImage(device,image,nullptr);
    vkFreeMemory(device,memory,nullptr);
    vkDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
    return 0;
}
