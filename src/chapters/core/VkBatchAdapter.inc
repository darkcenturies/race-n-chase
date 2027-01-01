// Included in the direct renderer after its material and uniform helpers.
bool rncSampledImage(Raster*, uint32, VkDescriptorImageInfo*);

static void rncRestoreDraw(VkCommandBuffer cmd)
{
    if (!RncGpuBeforeDirect(cmd)) return;
    // The primary lost its bindings, but existing uniform slices still refer
    // to the current ring. Preserve dirty blocks instead of repacking all
    // bones and scene data at every transition to an unbatched material.
    bool dirty[UB_NUM];
    memcpy(dirty,uniformDirty,sizeof(dirty));
    vkResetDrawState();
    memcpy(uniformDirty,dirty,sizeof(dirty));
}

void vkSetVertexBuffers(VkBuffer vbuf, VkDeviceSize voff, VkBuffer ibuf, VkDeviceSize ioff)
{
    rncMesh = nil;
    rncRestoreDraw(vkGetDrawCmd());
    rncBindBuffers(vbuf, voff, ibuf, ioff);
}

static bool rncQueueMesh(VkCommandBuffer cmd, VkShaderData* sh, VkPrimitiveTopology topology,
                         int32 layout, uint32 first, uint32 count)
{
    // Keep unsupported programs, environment, GS splits, stencil and
    // render-to-texture on the unmodified draw path.
    if (!RncGpuBatchAvailable()) return false;
    const auto custom=sh->generic ? RncGpuProgramId(sh->vs) : 0;
    if ((sh->generic ? !custom : sh->id < SH_DEFAULT || sh->id > SH_SKIN_FL_NOAT) ||
        vkGsMode() || vkRenderingToTarget() || rwStateCache.stencilenable ||
        rncMesh->vk->layout != layout || !rncMesh->vertexBuffer || !rncMesh->indexBuffer ||
        !rncMesh->numAttribs || !count) return false;
    static_assert(sizeof(UniformScene)==128 && sizeof(UniformObject)==592 && sizeof(UniformDraw)==208 &&
                  sizeof(UniformBones)==4096,
                  "Review shader block layout");
    RncGpuMesh geo = {rncMesh->vk->vbuf,rncMesh->vk->ibuf,rncMesh->vertexBuffer,
        rncMesh->indexBuffer,rncMesh->totalNumVertex,rncMesh->totalNumIndex,
        rncMesh->attribDesc[0].stride,~0u,~0u,~0u,~0u,~0u,~0u};
    for (int i=0; i<rncMesh->numAttribs; ++i) {
        const auto& a=rncMesh->attribDesc[i];
        if (a.stride!=geo.stride) return false;
        switch (a.index) {
        case ATTRIB_POS:
            if (a.type!=VK_FORMAT_R32G32B32_SFLOAT) return false;
            geo.position=a.offset; break;
        case ATTRIB_NORMAL:
            if (a.type!=VK_FORMAT_R32G32B32_SFLOAT) return false;
            geo.normal=a.offset; break;
        case ATTRIB_COLOR:
            if (a.type!=VK_FORMAT_R8G8B8A8_UNORM) return false;
            geo.color=a.offset; break;
        case ATTRIB_WEIGHTS:
            if (a.type!=VK_FORMAT_R32G32B32A32_SFLOAT) return false;
            geo.weights=a.offset; break;
        case ATTRIB_INDICES:
            if (a.type!=VK_FORMAT_R8G8B8A8_UINT) return false;
            geo.joints=a.offset; break;
        case ATTRIB_TEXCOORDS0:
            if (a.type!=VK_FORMAT_R32G32_SFLOAT) return false;
            geo.uv=a.offset; break;
        }
    }
    RncGpuMaterial material = {};
    if (!rncSampledImage(rwStateCache.texstage[0].raster,samplerKey(0),&material.image)) return false;
    updateStateUniforms();
    material.scene=&uniformScene;
    material.object=&uniformObject;
    material.draw=&uniformDraw;
    material.lighting=sh->id==SH_DEFAULT_FL || sh->id==SH_DEFAULT_FL_NOAT ||
                      sh->id==SH_SKIN_FL || sh->id==SH_SKIN_FL_NOAT;
    material.alphaTest=sh->id==SH_DEFAULT || sh->id==SH_DEFAULT_FL ||
                       sh->id==SH_SKIN || sh->id==SH_SKIN_FL;
    const auto& s=rwStateCache;
    uint32 cull=s.cullmode==CULLBACK ? 1 : s.cullmode==CULLFRONT ? 2 : 0;
    if (ps2::haveNativeGeometry) cull=rwvk::gsCull(rwvk::GS_RENDERWARE,cull);
    RncGpuPipeline pipe = {};
    unsigned char packed[928];
    if (custom) {
        if (sh->blockSize>sizeof(packed)) return false;
        vkPackGenericUniforms(sh,packed);
        material.packed=packed;
        material.packedBytes=sh->blockSize;
        pipe.program=custom;
    }
    if (!custom && sh->id>=SH_SKIN) {
        pipe.skin=1;
        material.bones=&uniformBones;
    }
    pipe.topology=topology;
    pipe.cull=cull==0 ? VK_CULL_MODE_NONE : cull==1 ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_FRONT_BIT;
    pipe.samples=vkGlobals.samples;
    pipe.depthTest=!!s.ztest;
    pipe.depthWrite=!!s.zwrite;
    if (s.blendEnable) {
        pipe.blend=1;
        pipe.src=blendMap[s.srcblend];
        pipe.dst=blendMap[s.destblend];
        pipe.alphaReplace=!!alphaReplace;
    }
    static const RncGpuProgram program={rnc_vert,rnc_frag,sizeof(rnc_vert),sizeof(rnc_frag),
                                        false,rnc_skin,sizeof(rnc_skin)};
    if (!RncGpuBatchMesh(cmd,&geo,&material,&pipe,&program,first,count)) return false;
#ifdef RNC_BATCH_SUBMITTED
    RNC_BATCH_SUBMITTED(cmd, rncMesh->vk->vbuf);
#endif
    return true;
}
