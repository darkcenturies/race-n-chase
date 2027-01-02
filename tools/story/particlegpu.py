"""Replay billboard topology on the actual Vulkan command paths.

The direct renderer owns the live Im2D state. Hosted effects are already
serialized into a self-contained vertex stream at dispatch. Never carry
a game-side thread-local particle flag across that queue.
"""


def once(text, key, new):
    if text.count(key) != 1:
        raise ValueError(f"Check billboard replay binding: {key}")
    return text.replace(key, new)


def direct(name, text):
    if name == "vkimmed.cpp":
        key = "bool rncLayer2D(VkPrimitiveTopology,int32,const void*,int32,const void*,int32);"
        text = once(text, key, key + "\nbool rncSprites2D(VkPrimitiveTopology,int32,const void*,int32);")
        key = "if (rncLayer2D(primTypeMap[primType],im2dLayout,vertices,numVertices,nil, 0)) return;"
        return once(text, key, """if (rncSprites2D(primTypeMap[primType],im2dLayout,vertices,numVertices)) return;
        """ + key)
    if name != "vkdraw.cpp":
        return text
    key = '#include "HudDirect.inc"'
    text = once(text, key, key + """
static rnc::particle::Packet rncSpritesPacket;
static VkBuffer rncSpritesBuffer;

bool rncSprites2D(VkPrimitiveTopology topology,int32 layout,const void* vertices,int32 count)
{
    if(topology!=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST || count<=0 || count%6 ||
       rncMesh || vkGsMode() || currentShader!=im2dShader || !rwStateCache.ztest ||
       rwStateCache.zwrite || rwStateCache.stencilenable) return false;
    static_assert(sizeof(Im2DVertex)==28, "Check screen billboard layout");
    VkBuffer buffer;
    if(!rncHud().sprites(vertices,unsigned(count),rnc::particle::Layout::Screen,
                         rncSpritesPacket,buffer)) return false;
    vkSetVertexBuffers(buffer,rncSpritesPacket.vertices,buffer,rncSpritesPacket.indices);
    rncSpritesBuffer=buffer;
    vkDraw(topology,layout,count,0,true);
    rncSpritesBuffer=VK_NULL_HANDLE;
    return true;
}
""")
    key = "if (rncScreenPending) rncEmitLayer(cmd);"
    return once(text, key, key + """
    else if (rncSpritesBuffer) rnc::hud::Vulkan::replay(cmd,rncSpritesBuffer,rncSpritesPacket);""")


def hosted(text):
    key = "    VkBuffer source;\n    VkDeviceSize base, indices;"
    # Match the actual consumed attributes. The immediate format contains
    # an uninitialized normal, never fetched by this layout.
    text = once(text, key, key + """
    const auto& layout=draw->layout;
    const auto& inputs=layout.inputs;
    rnc::particle::Packet sprite{};
    const bool billboard=!stored && draw->primitive==3 && !draw->indexCount &&
        !(flags&(RWVK_MESH_LIT|RWVK_MESH_ENV|RWVK_MESH_SKIN)) &&
        layout.stride==36 && layout.mask==((1u<<RWVK_IN_POSITION)|(1u<<RWVK_IN_COLOR)|(1u<<RWVK_IN_TEXCOORD0)) &&
        inputs[RWVK_IN_POSITION].offset==0 && inputs[RWVK_IN_POSITION].format==VK_FORMAT_R32G32B32_SFLOAT &&
        inputs[RWVK_IN_COLOR].offset==24 && inputs[RWVK_IN_COLOR].format==VK_FORMAT_B8G8R8A8_UNORM &&
        inputs[RWVK_IN_TEXCOORD0].offset==28 && inputs[RWVK_IN_TEXCOORD0].format==VK_FORMAT_R32G32_SFLOAT &&
        rncImmediate.sprites(draw->vertices,draw->vertexCount,rnc::particle::Layout::World,sprite,source);""")
    key = "        indices = stored->indices;"
    text = once(text, key, key + """
    } else if (billboard) {
        base=sprite.vertices;
        indices=sprite.indices;""")
    key = "    const bool indexed = draw->indexCount != 0;"
    # Keep both passes of console alpha split. Rebind the streams after
    # each pipeline preparation just as the standard world draw does.
    head, tail = text.split(key)
    call = "rwvkWorldDraw(World(), Cmd(), &bindings, indexed ? source : VkBuffer(VK_NULL_HANDLE), indexed ? indices : 0, 0,"
    if tail.count(call) != 2:
        raise ValueError("Check hosted mesh pass count")
    for spaces in (23, 22):
        tail = once(tail, call + "\n" + " "*spaces + "indexed ? draw->indexCount : draw->vertexCount, false)",
                    "emitMesh()")
    return head + key + """
    const auto emitMesh=[&]() {
        if(!billboard)
            return rwvkWorldDraw(World(), Cmd(), &bindings, indexed ? source : VkBuffer(VK_NULL_HANDLE),
                                 indexed ? indices : 0, 0, indexed ? draw->indexCount : draw->vertexCount, false);
        const auto cmd=Cmd();
        for(unsigned i=0;i<RWVK_IN_COUNT;) {
            if(!buffers[i]) { ++i; continue; }
            const unsigned start=i;
            while(i<RWVK_IN_COUNT && buffers[i]) ++i;
            vkCmdBindVertexBuffers(cmd,start,i-start,buffers+start,offsets+start);
        }
        vkCmdBindIndexBuffer(cmd,source,indices,VK_INDEX_TYPE_UINT16);
        rnc::hud::Vulkan::replay(cmd,source,sprite);
        return true;
    };""" + tail
