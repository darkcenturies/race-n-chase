// Included in the direct renderer. Static storage belongs to this backend,
// with the same render-thread and fenced slot ownership as its depth image.
static_assert(int(VK_NUM_FRAMES)==int(rnc_occlusion::Slots),"Review frame ownership");
static rnc_occlusion::Depth rncDepth;
static rnc_occlusion::Frame* rncSlot;
static bool rncComputeFamily;
static unsigned rncEligible;
static std::unordered_map<VkBuffer,rnc_occlusion::Bounds> rncBounds;

static void rncDepthInvalidate()
{
    if (rncSlot) rncSlot->active=false;
    rncEligible=0;
}

static void rncDepthFrame()
{
    rncEligible=0;
    rncSlot=rncDepth.device ? &rncDepth.slots[curFrame] : nullptr;
    if (rncSlot) rncSlot->begin();
}

static bool rncSampleDepth(VkImageCreateInfo& info,VmaAllocationCreateInfo& allocation)
{
    if (!rncComputeFamily || info.samples!=VK_SAMPLE_COUNT_1_BIT || getenv("RNC_DISABLE_HIZ")) return false;
    VkImageFormatProperties caps{};
    const auto usage=info.usage|VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkGetPhysicalDeviceImageFormatProperties(vkGlobals.physDevice,info.format,info.imageType,
        info.tiling,usage,info.flags,&caps)!=VK_SUCCESS ||
        caps.maxExtent.width<info.extent.width || caps.maxExtent.height<info.extent.height ||
        !(caps.sampleCounts&VK_SAMPLE_COUNT_1_BIT)) return false;
    auto sampled=info;
    sampled.usage=usage;
    if (vmaCreateImage(vkGlobals.allocator,&sampled,&allocation,&depthImage,&depthAlloc,nil)!=VK_SUCCESS)
        return false;
    if (!rncDepth.open(vkGlobals.physDevice,vkGlobals.device,depthImage,depthFormat,swapExtent))
        rncDepth.close();
    return true; // The attachment is usable even if compute setup failed.
}

void rncDepthForget(VkBuffer buffer)
{
    rncBounds.erase(buffer);
}

void rncDepthUpload(VkBuffer buffer,const unsigned char* vertices,uint32 count,uint32 stride)
{
    // Use the exact float3 stream at upload, not the collision sphere. Only
    // the default rigid instance callback supplies these vertex bounds.
    if (!buffer || !vertices || count<3 || stride<12 || !rncComputeFamily) return;
    rnc_occlusion::Bounds box{};
    for (uint32 i=0;i<count;++i) {
        float p[3];
        memcpy(p,vertices+size_t(i)*stride,sizeof(p));
        for (int j=0;j<3;++j) {
            if (!(p[j]>=-FLT_MAX && p[j]<=FLT_MAX)) return;
            if (!i || box.lo[j]>p[j]) box.lo[j]=p[j];
            if (!i || box.hi[j]<p[j]) box.hi[j]=p[j];
        }
    }
    rncBounds[buffer]=box;
}

// Runs before batching or binding this draw. The normal end/begin hooks
// flush any pending ordered meshes, reload the stored attachments and
// restore graphics state. Never split the pass after binding a draw.
static void endPass(bool);
bool rncDepthConsider(VkCommandBuffer cmd,const VkViewport& viewport,bool eligible,bool overwrites)
{
    if (!rncSlot || passTarget || !passActive || !swapAcquired || core.frame->cmd!=cmd) return false;
    if (overwrites) rncDepthInvalidate();
    if (!eligible || !haveSwapRect || viewport.x!=0 || viewport.y!=float(swapExtent.height) ||
        viewport.width!=float(swapExtent.width) || viewport.height!=-float(swapExtent.height) ||
        viewport.minDepth!=0 || viewport.maxDepth!=1 || swapRect.x || swapRect.y ||
        swapRect.w!=int(swapExtent.width) || swapRect.h!=int(swapExtent.height)) return false;
    if (rncSlot->used) return rncSlot->active;
    // Amortize the single split after enough opaque draws to establish depth.
    if (++rncEligible<=256) return false;
    endPass(false);
    rncDepth.dispatch(cmd,*rncSlot,depthAspect());
    return vkBeginRendering();
}

void rncDepthGroup(VkBuffer vertex,VkBuffer arguments,uint32 index,bool eligible)
{
    if (!rncSlot || !arguments) return;
    if (!rncSlot->used) {
        rncSlot->grouped=arguments;
        return;
    }
    if (!eligible || arguments!=rncSlot->grouped || index>=rnc_occlusion::MaxDraws) return;
    const auto found=rncBounds.find(vertex);
    if (found!=rncBounds.end())
        rncSlot->append(found->second,&uniformScene,&uniformObject.world,int(index));
}

bool rncDepthDraw(VkCommandBuffer cmd,VkBuffer vertex,uint32 count,uint32 first)
{
    if (!rncSlot || !rncSlot->active) return false;
    const auto found=rncBounds.find(vertex);
    if (found==rncBounds.end()) return false;
    const int id=rncSlot->append(found->second,&uniformScene,&uniformObject.world,-1);
    if (id<0) return false;
    rncSlot->commands()->commands[id]={count,1,first,0,0};
    const VkDeviceSize offset=offsetof(rnc_occlusion::Arguments,commands)+id*sizeof(VkDrawIndexedIndirectCommand);
    vkCmdDrawIndexedIndirect(cmd,rncSlot->args.handle,offset,1,sizeof(VkDrawIndexedIndirectCommand));
    return true;
}
