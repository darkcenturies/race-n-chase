// Called only for the built-in screen shader, after acquiring this slot.
static rnc::hud::Packet rncScreenPacket;
static bool rncScreenPending;

bool rncLayer2D(VkPrimitiveTopology topology,int32 layout,const void* vertices,int32 count,
                const void* indices,int32 indexCount)
{
    if(vkGsMode() || vkRenderingToTarget() || rwStateCache.ztest || rwStateCache.zwrite ||
       rwStateCache.stencilenable || count<=0 || indexCount<0 || currentShader!=im2dShader)
        return false;
    rnc::hud::Primitive shape;
    switch(topology) {
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST: shape=rnc::hud::Primitive::List; break;
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP: shape=rnc::hud::Primitive::Strip; break;
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN: shape=rnc::hud::Primitive::Fan; break;
        default: return false;
    }
    static_assert(sizeof(Im2DVertex)==28, "Check retained screen stride");
    VkBuffer buffer;
    if(!rncHud().stage({vertices,uint64_t(count)*sizeof(Im2DVertex),indices,uint64_t(indexCount)*2,
                         rnc::hud::Format::Raw},shape,rncScreenPacket,buffer,
                         [](void* dst,const void* src,unsigned n) {
                             memcpy(dst,src,n*sizeof(Im2DVertex)); return true;
                         })) return false;

    vkSetVertexBuffers(buffer,rnc::hud::Vulkan::vertexBase,buffer,rnc::hud::Vulkan::indexBase);
    rncScreenPending=true;
    vkDraw(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,layout,rncScreenPacket.count,0,true);
    rncScreenPending=false;
    return true;
}

static void rncEmitLayer(VkCommandBuffer cmd)
{
    // At this point the live pipeline, uniforms and texture descriptors
    // have already been resolved. Never compare mutable raster pointers.
    static VkCommandBuffer lastCmd;
    static VkPipeline pipeline;
    static VkDescriptorSet globals,textures[2];
    static uint32 offsets[UB_NUM_BINDINGS];
    const bool match=cmd==lastCmd && boundPipeline==pipeline && boundUboSet==globals &&
        !memcmp(textures,boundTexSet,sizeof(textures)) && !memcmp(offsets,uboOffsets,sizeof(offsets));
    rncHud().emit(cmd,rncScreenPacket,match);
    lastCmd=cmd;
    pipeline=boundPipeline;
    globals=boundUboSet;
    memcpy(textures,boundTexSet,sizeof(textures));
    memcpy(offsets,uboOffsets,sizeof(offsets));
}
