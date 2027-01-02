// Called after Cmd() acquires a fence slot and the screen block is current.
static bool rncDrawLayer(const RwvkScreen* draw)
{
    const RwvkRenderState& state=State();
    if(!screenProgram || currentTarget || ConsoleMath() || state.depthTest || state.depthWrite ||
       state.stencil || draw->primitive<3 || draw->primitive>5) return false;
    static_assert(RWVK_SCREEN_VERTEX==28, "Check retained screen stride");
    const auto primitive=draw->primitive==3 ? rnc::hud::Primitive::List :
        draw->primitive==4 ? rnc::hud::Primitive::Strip : rnc::hud::Primitive::Fan;
    rnc::hud::Packet packet;
    VkBuffer buffer;
    if(!rncImmediate.stage({draw->vertices,uint64_t(draw->vertexCount)*RWVK_SCREEN_VERTEX,
                            draw->indices,uint64_t(draw->indexCount)*2,rnc::hud::Format::Screen},
                           primitive,packet,buffer,[](void* dst,const void* src,unsigned count) {
                               RwvkIm2DLayout actual{};
                               return rwvkIm2D(src,dst,count,RWVK_SCREEN_VERTEX,&actual) &&
                                   actual.stride==RWVK_SCREEN_VERTEX && actual.uv==20 && actual.color==16;
                           })) return false;

    const RwvkIm2DLayout layout={RWVK_SCREEN_VERTEX,16,20};
    auto cmd=PrepareScreen(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,&layout);
    if(!cmd) return false;

    // State is re-resolved for every incoming record. Use only a neighboring
    // run with the same actual texture, uniforms, target and raster state.
    static VkCommandBuffer lastCmd;
    static const Program* lastProgram;
    static VkDescriptorBufferInfo lastBlock;
    static VkDescriptorImageInfo lastImage;
    static VkImage lastTarget;
    static RwvkRenderState last;
    VkDescriptorImageInfo image{};
    if(screenProgram->samplers) TextureDescriptor(0,image);
    const auto target=TargetColor().image;
    const bool match=lastCmd==cmd && lastTarget==target && lastProgram==screenProgram &&
        image.sampler==lastImage.sampler && image.imageView==lastImage.imageView &&
        image.imageLayout==lastImage.imageLayout && lastBlock.buffer==screenBlock.buffer &&
        lastBlock.offset==screenBlock.offset && lastBlock.range==screenBlock.range &&
        state.blend==last.blend && state.src==last.src && state.dst==last.dst &&
        state.srcAlpha==last.srcAlpha && state.dstAlpha==last.dstAlpha &&
        state.colorWriteMask==last.colorWriteMask && state.cullDisabled==last.cullDisabled &&
        state.depthBias==last.depthBias && state.cullMode==last.cullMode && state.winding==last.winding;
    if(!match || !rncImmediate.joinable()) {
        const VkDeviceSize base=rnc::hud::Vulkan::vertexBase;
        const VkBuffer buffers[]={buffer,buffer};
        const VkDeviceSize offsets[]={base,base+layout.uv,base+layout.color};
        vkCmdBindVertexBuffers(cmd,0,2,buffers,offsets);
        vkCmdBindVertexBuffers(cmd,3,1,buffers,offsets+2);
        vkCmdBindIndexBuffer(cmd,buffer,rnc::hud::Vulkan::indexBase,VK_INDEX_TYPE_UINT16);
    }
    rncImmediate.emit(cmd,packet,match);
    lastCmd=cmd;
    lastTarget=target;
    lastProgram=screenProgram;
    lastBlock=screenBlock;
    lastImage=image;
    last=state;
    return true;
}
