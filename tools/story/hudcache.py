"""Retain HUD geometry, merge adjacent compatible draws and bind live shading."""


def _once(src, anchor, replacement):
    if src.count(anchor) != 1:
        raise ValueError(f"Unexpected immediate geometry source: {anchor}")
    return src.replace(anchor, replacement)


def direct(name, text):
    if name == "vkdevice.cpp":
        text = _once(text, '#include "vkcore.h"', '#include "vkcore.h"\n#include "HudVulkan.h"')
        text = _once(text, "static int curFrame;", """static int curFrame;
static rnc::hud::Vulkan rncImmediate;
rnc::hud::Vulkan& rncHud() { return rncImmediate; }
static_assert(VK_NUM_FRAMES==2, "Check immediate buffer lifetime");""")
        key = "VKCHECK(core.begin(curFrame));"
        text = _once(text, key, key + "\n    rncImmediate.begin(curFrame,vkGlobals.physDevice,vkGlobals.device);")
        for key in ("endPass(bool final)", "submitCmds(bool endOfFrame, bool present)",
                    "clearCameraPass(Camera *cam, RGBA *col, uint32 mode)"):
            key += "\n{"
            text = _once(text, key, key + "\n    rncImmediate.barrier();")
        key = "static void\nensureCmd(void)"
        text = _once(text, key, """bool rncImmediateGeometry(const void* vertices, uint64_t bytes, const void* indices,
                          uint64_t indexBytes, VkBuffer& buf, VkDeviceSize& offset)
{
    beginFrameSlot();
    return rncImmediate.raw({vertices,bytes,indices,indexBytes,rnc::hud::Format::Raw},buf,offset);
}

""" + key)
        return _once(text, "\tcloseIm2D();", "\tcloseIm2D();\n    rncImmediate.close();")
    if name == "vkdraw.cpp":
        text = _once(text, '#include "vkborrow.h"', '#include "vkborrow.h"\n#include "HudVulkan.h"')
        key = "static VkPipeline boundPipeline;"
        text = _once(text, key, key + "\nrnc::hud::Vulkan& rncHud();")
        for key in ("vkResetDrawState(void)", "vkSetViewportRect(int x, int y, int w, int h)"):
            key += "\n{"
            text = _once(text, key, key + "\n    rncHud().barrier();")
        key = "static int32 lastDrawLayout = -1;"
        text = _once(text, key, '#include "HudDirect.inc"\n' + key)
        key = "vkDraw(VkPrimitiveTopology topo, int32 layout, uint32 count, uint32 first, bool indexed)\n{"
        text = _once(text, key, key + "\n    if (!rncScreenPending) rncHud().barrier();")
        key = "if (!rncDepthEligible || !boundVbuf || boundVoff ||"
        return _once(text, key, "if (rncScreenPending) rncEmitLayer(cmd);\n    else " + key)
    if name != "vkimmed.cpp":
        return text
    key = "static int32 im2dLayout, im3dLayout;"
    text = _once(text, key, key + """
bool rncLayer2D(VkPrimitiveTopology,int32,const void*,int32,const void*,int32);
bool rncImmediateGeometry(const void*,uint64_t,const void*,uint64_t,VkBuffer&,VkDeviceSize&);
static bool rncImmediate2D(const void* vertices,uint64_t size,const void* indices,uint64_t indexSize)
{
    VkBuffer buffer;
    VkDeviceSize offset;
    if(!rncImmediateGeometry(vertices,size,indices,indexSize,buffer,offset)) return false;
    vkSetVertexBuffers(buffer,offset,indices ? buffer : VK_NULL_HANDLE,indices ? offset+size : 0);
    return true;
}""")
    for args in ("nil, 0", "indices, numIndices"):
        key = f"uploadIm2D(vertices, numVertices, {args});"
        text = _once(text, key, f"""if (!im2dOverrideShader) {{
        im2dShader->use();
        im2DSetXform();
        if (rncLayer2D(primTypeMap[primType],im2dLayout,vertices,numVertices,{args})) return;
    }}
    """ + key)
    key = "VkBuffer vbuf, ibuf = VK_NULL_HANDLE;"
    text = _once(text, key, """if(rncImmediate2D(vertices,uint64_t(numVertices)*sizeof(Im2DVertex),
                      indices,uint64_t(numIndices)*2)) return;
    """ + key)
    begin = text.index("VkBuffer vbuf, ibuf;")
    end = text.index("if(im2dOverrideShader)", begin)
    text = text[:begin] + """if(!rncImmediate2D(vertices,uint64_t(numVertices)*stride,indices,uint64_t(numIndices)*2)){
    """ + text[begin:end] + """}
    """ + text[end:]
    key = "void *dst = vkRingAlloc(numVertices*sizeof(Im3DVertex), 16, &im3dVbuf, &im3dVoff);"
    text = _once(text, key, """if(rncImmediateGeometry(vertices,uint64_t(numVertices)*sizeof(Im3DVertex),
                            nil,0,im3dVbuf,im3dVoff)) return;
    """ + key)
    key = "void *dst = vkRingAlloc(numIndices*2, 4, &ibuf, &ioff);\n\tmemcpy(dst, indices, numIndices*2);"
    return _once(text, key, """if(!rncImmediateGeometry(indices,uint64_t(numIndices)*2,nil,0,ibuf,ioff)){
        """ + key + "\n    }")


def hosted(draw, submit):
    draw = _once(draw, '#include "hosted.h"', '#include "hosted.h"\n#include "HudVulkan.h"')
    draw = _once(draw, '#include "batch.inc"', """static rnc::hud::Vulkan rncImmediate;
static bool rncHaveBlock;
static RwvkScreenBlock rncLastBlock;
#include "batch.inc" """.rstrip())
    key = "void BatchFrame(unsigned slot) {"
    submit = _once(submit, key, key + """
    rncImmediate.begin(slot,physicalDevice,device);
    rncHaveBlock=false;""")
    key = "void BatchClose() {"
    submit = _once(submit, key, key + """
    rncImmediate.close();
    rncHaveBlock=false;""")
    key = "void BatchFlush() {"
    submit = _once(submit, key, key + "\n    rncImmediate.barrier();")
    key = "void DrawMesh(const RwvkMesh *draw, uint32_t changed)\n{"
    draw = _once(draw, key, key + "\n    rncImmediate.barrier();")
    key = "void DrawScreen(const RwvkScreen *draw)\n{\n    BatchFlush();"
    draw = _once(draw, key, """#include "HudHosted.inc"
void DrawScreen(const RwvkScreen *draw)
{
    // An open screen run cannot coexist with a queued mesh. DrawMesh,
    // target changes, clears and viewport changes terminate it.
    if (!rncImmediate.joinable()) BatchFlush();""")
    begin = draw.index("    const RwvkSlice block = Allocate(sizeof(draw->block)")
    end = draw.index("    const RwvkSlice slice = Allocate(VkDeviceSize(vertices)", begin)
    draw = draw[:begin] + """    Cmd(); // Acquire this frame before querying either cache.
    if (!rncHaveBlock || memcmp(&rncLastBlock,&draw->block,sizeof(draw->block))) {
""" + draw[begin:end] + """        memcpy(&rncLastBlock,&draw->block,sizeof(draw->block));
        rncHaveBlock=true;
    }
    if (rncDrawLayer(draw)) return;
    rncImmediate.barrier();
    if (screenProgram && draw->primitive>=1 && draw->primitive<=5 &&
        draw->vertexCount<=UINT32_MAX/RWVK_SCREEN_VERTEX && draw->indexCount<=UINT32_MAX/2) {
        VkBuffer buffer;
        void *mapped;
        VkDeviceSize offset;
        const auto result=rncImmediate.find({draw->vertices,vertices,draw->indices,indices,
                                             rnc::hud::Format::Screen},buffer,offset,mapped);
        if (result==rnc::hud::Result::Upload) {
            // Validate and convert via the native uploader. Publish only successful submissions.
            const RwvkIm2DBatch cached={draw->primitive,draw->vertices,vertices,draw->indices,
                draw->indexCount,indices,buffer,offset,VkDeviceSize(vertices)+indices,mapped,PrepareScreen};
            if (rwvkSubmitIm2D(&cached)) rncImmediate.commit(offset);
            else fprintf(stderr,"rwvk: rejected retained 2D draw\\n");
            return;
        }
        if (result==rnc::hud::Result::Reuse) {
            static const VkPrimitiveTopology topologies[]={VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
                VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN};
            static_assert(RWVK_SCREEN_VERTEX==28, "Check hosted XYZW RGBA UV layout");
            const RwvkIm2DLayout layout={RWVK_SCREEN_VERTEX,16,20};
            const VkCommandBuffer cmd=PrepareScreen(topologies[draw->primitive-1],&layout);
            if (!cmd) return;
            const VkBuffer buffers[]={buffer,buffer,VK_NULL_HANDLE,buffer};
            const VkDeviceSize offsets[]={offset,offset+layout.uv,0,offset+layout.color};
            const RwvkStreams streams={4,buffers,offsets};
            rwvkRecordDraw(cmd,&streams,indices ? buffer : VK_NULL_HANDLE,offset+vertices,
                0,indices ? draw->indexCount : draw->vertexCount,indices!=0);
            return;
        }
    }
""" + draw[end:]
    begin = draw.index("        const RwvkSlice slice = Allocate(indices + VkDeviceSize(draw->indexCount)")
    end = draw.index("        indices += base;", begin)
    draw = draw[:begin] + """        if (!rncImmediate.raw({draw->vertices,bytes,draw->indices,
                              VkDeviceSize(draw->indexCount)*2,rnc::hud::Format::Raw},source,base)) {
""" + draw[begin:end] + """        }
""" + draw[end:]
    return draw, submit
