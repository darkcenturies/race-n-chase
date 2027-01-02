"""Validate indexed source spans before direct, retained and fallback submissions."""


def replace(text, key, new):
    if text.count(key) != 1:
        raise ValueError(f"Check geometry binding {key}")
    return text.replace(key, new)


def before(text, name, statement):
    key = "\n" + name + "("
    if text.count(key) != 1:
        raise ValueError(f"Unexpected draw signature {name}")
    start = text.index(key)
    opening = text.index("\n{", start) + 2
    if ";" in text[start:opening]:
        raise ValueError(f"Expected definition of {name}")
    return text[:opening] + "\n    " + statement + text[opening:]


def direct(name, text):
    if name not in ("vkimmed.cpp", "vkpipe.cpp"):
        return text
    text = '#include "DrawBounds.h"\n' + text
    if name == "vkpipe.cpp":
        text = before(text, "drawInstIndexedBy", """if (!header || !indices ||
        !rnc_draw::inside(indices->totalNumIndex,1,first,num)) return;""")
        text = before(text, "drawInst_simple", """if (!header || !inst || (inst->offset & 1u) ||
        !rnc_draw::inside(header->totalNumIndex,1,inst->offset/2,inst->numIndex)) return;""")
        key = "vmaGetAllocationInfo(vkGlobals.allocator, alloc, &ai);"
        text = replace(text, key, key + """
    if (!ai.pMappedData || !data || !size || !rnc_draw::inside(ai.size,1,offset,size)) return;""")
        # A partial in-place change also invalidates the previously packed copy.
        text = replace(text, "updateBuffer(header->vk->ialloc, offset, size, data);",
                       "RncGpuForgetMesh(header->vk->vbuf); updateBuffer(header->vk->ialloc, offset, size, data);")
        return replace(text, "rncDepthForget(header->vk->vbuf); updateBuffer(",
                       "RncGpuForgetMesh(header->vk->vbuf); rncDepthForget(header->vk->vbuf); updateBuffer(")
    for name in ("im2DRenderPrimitive", "im2DRenderIndexedPrimitive", "im2DRenderIndexedPrimitiveCustom",
                 "im3DRenderPrimitive", "im3DRenderIndexedPrimitive"):
        text = before(text, name, "if (!primType || unsigned(primType)>=sizeof(primTypeMap)/sizeof(primTypeMap[0])) return;")
    for name, count in (("im2DRenderLine", 2), ("im2DRenderTriangle", 3)):
        checks = " || ".join(f"!rnc_draw::index(numVertices,vert{i+1})" for i in range(count))
        text = before(text, name, f"if (!vertices || {checks}) return;")
    text = before(text, "im2DRenderPrimitive", """if (!rnc_draw::immediate(vertices,numVertices,sizeof(Im2DVertex),0,0)) return;""")
    text = before(text, "im2DRenderIndexedPrimitive", """if (!rnc_draw::immediate(vertices,numVertices,sizeof(Im2DVertex),indices,numIndices)) return;""")
    text = before(text, "im2DRenderIndexedPrimitiveCustom", """if (!attribs || numAttribs<=0 ||
        !rnc_draw::immediate(vertices,numVertices,attribs[0].stride,indices,numIndices)) return;""")
    text = before(text, "im3DTransform", """if (!rnc_draw::immediate(vertices,numVertices,sizeof(Im3DVertex),0,0)) {
        num3DVertices=0;
        return;
    }""")
    return before(text, "im3DRenderIndexedPrimitive", """if (!rnc_draw::indexRange(num3DVertices,indices,numIndices)) return;""")


def hosted(text):
    text = '#include "DrawBounds.h"\n' + text
    key = "struct Geometry { VkBuffer buffer; VkDeviceSize indices;"
    text = replace(text, key, key + " uint32_t vertexBytes, indexBytes;")
    key = "bool UploadGeometry(const RwvkGeometry *g)\n{"
    text = replace(text, key, key + """
    if (!g || !g->handle || !g->vertices || !g->vertexBytes ||
        (g->indexBytes & 1u) || (g->indexBytes && !g->indices)) return false;""")
    key = "stored->indices = indices;"
    text = replace(text, key, key + """
    stored->vertexBytes = g->vertexBytes;
    stored->indexBytes = g->indexBytes;""")
    # The stream already consumed the block delta. Keep it dirty even when
    # rejecting this mesh so the next valid submission uploads the new state.
    block = "if (changed & RWVK_MESH_BLOCK_CHANGED) changedBlocks[0] = changedBlocks[1] = true;"
    bones = "if (changed & RWVK_MESH_BONES_CHANGED) changedBlocks[1] = true;"
    text = replace(replace(text, "    " + block + "\n", ""), "    " + bones + "\n", "")
    key = "void DrawMesh(const RwvkMesh *draw, uint32_t changed)\n{"
    text = replace(text, key, key + "\n    " + block + "\n    " + bones)
    key = "    " + bones
    text = replace(text, key, key + """
    if (!draw || draw->primitive<1 || draw->primitive>5) return;
    if (const Geometry* source=static_cast<const Geometry*>(draw->geometry)) {
        if (!source->buffer || !rnc_draw::mesh(source->vertexBytes,source->indexBytes,draw->layout.stride,
                                               draw->vertexCount,draw->indexCount)) return;
    } else if (!rnc_draw::immediate(draw->vertices,draw->vertexCount,draw->layout.stride,
                                   draw->indices,draw->indexCount)) return;""")
    key = "void DrawScreen(const RwvkScreen *draw)\n{"
    return replace(text, key, key + """
    if (!draw || draw->primitive<1 || draw->primitive>5 ||
        !rnc_draw::immediate(draw->vertices,draw->vertexCount,RWVK_SCREEN_VERTEX,
                             draw->indices,draw->indexCount)) return;""")
