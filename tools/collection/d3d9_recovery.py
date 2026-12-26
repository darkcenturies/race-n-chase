"""Keep lost-device recovery between frames on the pinned D3D9 host."""


def patch(source, replace_once):
    def update(name, before, after):
        path = source / name
        text = path.read_text(encoding="latin-1")
        path.write_text(replace_once(text, before, after), encoding="latin-1")

    device = "vendor/librw/src/d3d/d3ddevice.cpp"
    update(device, "static void\nreleaseVideoMemory(void)\n{", """static bool videoMemoryReleased = false;
static UINT requestedInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

static void
releaseVideoMemory(void)
{
    if(videoMemoryReleased)
        return;
    videoMemoryReleased = true;""")
    update(device, "\t\td3ddevice->SetStreamSource(0, nil, 0, 0);",
           "\t\td3ddevice->SetStreamSource(i, nil, 0, 0);")
    # Reset drops the device's last reference to geometry that may already
    # have streamed out. The cache is non-owning. Rebind on the next draw.
    update(device, """\td3ddevice->SetVertexShader(deviceCache.vertexShader);
\td3ddevice->SetPixelShader(deviceCache.pixelShader);
\td3ddevice->SetVertexDeclaration(deviceCache.vertexDeclaration);
\td3ddevice->SetIndices(deviceCache.indices);
\tfor(i = 0; i < MAXNUMSTREAMS; i++)
\t\td3ddevice->SetStreamSource(i, deviceCache.vertexStreams[i].buffer, deviceCache.vertexStreams[i].offset, deviceCache.vertexStreams[i].stride);""",
           """    deviceCache.vertexShader = nil;
    deviceCache.pixelShader = nil;
    deviceCache.vertexDeclaration = nil;
    deviceCache.indices = nil;
    for(i = 0; i < MAXNUMSTREAMS; ++i)
        deviceCache.vertexStreams[i] = {};
    // Stream 2 supplies black vertex colour for meshes without prelighting.
    // This managed buffer lives until shutdown and no per-draw code binds it.
    if(constantVertexStream)
        setStreamSource(2, constantVertexStream, 0, 0);""")
    update(device, "initD3D(void)\n{\n\tint32 s, t;", """initD3D(void)
{
    videoMemoryReleased = false;
    requestedInterval = d3d9Globals.present.PresentationInterval;
\tint32 s, t;""")

    path = source / device
    content = path.read_text(encoding="latin-1")
    start = content.index("static void\nclearCamera(Camera *cam, RGBA *col, uint32 mode)")
    end = content.index("static bool32\nrasterRenderFast", start)
    clear = content[start:content.index("static void\nshowRaster", start)]
    resize = clear.index("\n\tRECT r;")
    targets = clear.index("\n\tsetRenderSurfaces(cam);", resize)
    clear = clear[:resize] + clear[targets:]
    recovery = """bool
prepareFrame(void)
{
    if(!d3ddevice)
        return true;
    if(IsIconic(d3d9Globals.window))
        return false;

    const HRESULT status = d3ddevice->TestCooperativeLevel();
    if(status != D3D_OK && status != D3DERR_DEVICENOTRESET)
        return false;

    auto next = d3d9Globals.present;
    if(next.Windowed){
        RECT area;
        if(!GetClientRect(d3d9Globals.window, &area) || area.right <= 0 || area.bottom <= 0)
            return false;
        next.BackBufferWidth = area.right;
        next.BackBufferHeight = area.bottom;
    }
    next.PresentationInterval = requestedInterval;
    if(status == D3D_OK && !videoMemoryReleased &&
       next.BackBufferWidth == d3d9Globals.present.BackBufferWidth &&
       next.BackBufferHeight == d3d9Globals.present.BackBufferHeight &&
       next.PresentationInterval == d3d9Globals.present.PresentationInterval)
        return true;

    releaseVideoMemory();
    // Reset may rewrite its argument. Keep the requested dimensions for
    // subsequent comparisons and retry without restoring on failure.
    auto parameters = next;
    if(FAILED(d3ddevice->Reset(&parameters)))
        return false;
    d3d9Globals.present = next;
    restoreVideoMemory();
    videoMemoryReleased = false;
    return true;
}

"""
    present = """static void
showRaster(Raster *raster, uint32 flag)
{
    requestedInterval = flag & Raster::FLIPWAITVSYNCH
        ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
    assert(raster);
    d3ddevice->Present(nil, nil, 0, nil);
}

"""
    path.write_text(content[:start] + recovery + clear + present + content[end:], encoding="latin-1")

    win = "src/skel/win/win.cpp"
    update(win, '#include "common.h"', '''#include "common.h"
#ifdef RW_D3D9
namespace rw { namespace d3d { bool prepareFrame(); } }
#endif''')
    update(win, "if (RwInitialised && gGameState == GS_PLAYING_GAME)\n\t\t\t{",
           """if (RwInitialised && gGameState == GS_PLAYING_GAME
#ifdef RW_D3D9
                && rw::d3d::prepareFrame()
#endif
            )
\t\t\t{""")
    update(win, "else if( ForegroundApp )\n\t\t\t{",
           """else if( ForegroundApp )
\t\t\t{
#ifdef RW_D3D9
                if (!rw::d3d::prepareFrame()) {
                    Sleep(10);
                    continue;
                }
#endif""")

    buffers = "vendor/librw/src/d3d/d3d.cpp"
    for kind, prefix in (("Index", "i"), ("Vertex", "v")):
        update(buffers, f"IDirect3D{kind}Buffer9 *{prefix}buf;\n\tif(dynamic)",
               f"IDirect3D{kind}Buffer9 *{prefix}buf = nil;\n\tif(dynamic)")
    for buffer, destination in (("ibuf", "indices"), ("vertbuf", "verts")):
        call = f"{buffer}->Lock(offset, size, (void**)&{destination}, flags)"
        update(buffers, f"{call};\n\treturn {destination};",
               f"return SUCCEEDED({call}) ? {destination} : nil;")
    immediate = "vendor/librw/src/d3d/d3dimmed.cpp"
    for kind, size in (("im2d", "Im2DVertex"), ("im3d", "Im3DVertex")):
        path = source / immediate
        line = f"\tuint8 *lockedvertices = lockVertices({kind}vertbuf, 0, numVertices*sizeof({size}), D3DLOCK_DISCARD);"
        text = path.read_text(encoding="latin-1")
        after = "\n\tif(!lockedvertices) return;"
        if kind == "im3d":
            after = "\n\tif(!lockedvertices){ num3DVertices = 0; return; }"
        path.write_text(text.replace(line, line + after), encoding="latin-1")
        line = f"\tuint16 *lockedindices = lockIndices({kind}indbuf, 0, numIndices*sizeof(uint16), D3DLOCK_DISCARD);"
        update(immediate, line, line + "\n\tif(!lockedindices) return;")
    for entry in ("im3DRenderPrimitive(PrimitiveType primType)",
                  "im3DRenderIndexedPrimitive(PrimitiveType primType, void *indices, int32 numIndices)"):
        update(immediate, entry + "\n{", entry + "\n{\n\tif(num3DVertices == 0) return;")
    stream_immediate_3d(source, replace_once)


def stream_immediate_3d(source, replace_once):
    """Append Im3D batches to the dynamic buffers. Keep each transform valid across draws."""
    immediate = source / "vendor/librw/src/d3d/d3dimmed.cpp"
    device = immediate.with_name("d3ddevice.cpp")
    text = immediate.read_text(encoding="latin-1")
    start = text.index("static int32 num3DVertices;")
    head, tail = text[:start], text[start:]
    tail = replace_once(tail, "static int32 num3DVertices;", """static int32 num3DVertices;
static int32 first3DVertex, next3DVertex, next3DIndex;

void
resetIm3DStream(void)
{
	num3DVertices = first3DVertex = next3DVertex = next3DIndex = 0;
}""")
    tail = replace_once(tail, "openIm3D(void)\n{", "openIm3D(void)\n{\n\tresetIm3DStream();")
    tail = replace_once(tail,
        "\tuint8 *lockedvertices = lockVertices(im3dvertbuf, 0, numVertices*sizeof(Im3DVertex), D3DLOCK_DISCARD);",
        """	// DISCARD renames the entire buffer, even for one small water tile.
	if(numVertices <= 0 || numVertices > NUMVERTICES){ num3DVertices = 0; return; }
	first3DVertex = next3DVertex <= NUMVERTICES-numVertices ? next3DVertex : 0;
	uint8 *lockedvertices = lockVertices(im3dvertbuf, first3DVertex*sizeof(Im3DVertex),
		numVertices*sizeof(Im3DVertex), first3DVertex ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD);""")
    tail = replace_once(tail, "\tunlockVertices(im3dvertbuf);",
        "\tunlockVertices(im3dvertbuf);\n\tnext3DVertex = first3DVertex + numVertices;")
    tail = replace_once(tail,
        "\tuint16 *lockedindices = lockIndices(im3dindbuf, 0, numIndices*sizeof(uint16), D3DLOCK_DISCARD);",
        """	if(numIndices <= 0 || numIndices > NUMINDICES) return;
	const int32 firstIndex = next3DIndex <= NUMINDICES-numIndices ? next3DIndex : 0;
	uint16 *lockedindices = lockIndices(im3dindbuf, firstIndex*sizeof(uint16),
		numIndices*sizeof(uint16), firstIndex ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD);""")
    tail = replace_once(tail, "\tunlockIndices(im3dindbuf);",
        "\tunlockIndices(im3dindbuf);\n\tnext3DIndex = firstIndex + numIndices;")
    # Include any extra draw replaying the same geometry. Stream offsets remain zero.
    for call in ("DrawPrimitive", "DrawIndexedPrimitive"):
        prefix = f"d3ddevice->{call}((D3DPRIMITIVETYPE)primTypeMap[primType], "
        if tail.count(prefix + "0,") not in (1, 2):
            raise ValueError(f"Unexpected Im3D {call} sites")
        tail = tail.replace(prefix + "0,", prefix + "first3DVertex,")
    first = "0, num3DVertices,\n\t                                "
    if tail.count(first + "0, primCount);") != tail.count("d3ddevice->DrawIndexedPrimitive("):
        raise ValueError("Unexpected Im3D start index")
    tail = tail.replace(first + "0, primCount);", first + "firstIndex, primCount);")
    reset = "\trecreateDynamicVBs();"
    recovery = replace_once(device.read_text(encoding="latin-1"), reset,
                            reset + "\n\textern void resetIm3DStream(void);\n\tresetIm3DStream();")
    immediate.write_text(head + tail, encoding="latin-1")
    device.write_text(recovery, encoding="latin-1")
