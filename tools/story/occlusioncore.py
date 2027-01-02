"""Bind native silhouette tests and reject confirmed off-corner static geometry."""
from pathlib import Path
import os
import shlex
import shutil
import subprocess

_INCLUDE = '#include "OcclusionCore.h"'
_ADAPTER = """
#include "OcclusionCore.h"
static bool RncOutsideCorner(CEntity *ent)
{
    if (!ELIGIBLE) return false;
    const CVector centre = ent->GetBoundCentre();
    const CMatrix& camera = CAMERA;
    CVector local;
    RwV3dTransformPoints(&local, &centre, 1, (const RwMatrix*)&camera);
    const RncVisibilityFrustum view = {
        CDraw::GetNearClipZ(), CDraw::GetFarClipZ(),
        LEFT.x, LEFT.y, RIGHT.x, RIGHT.y,
        BOTTOM.y, BOTTOM.z, TOP.y, TOP.z
    };
    RncVisibilityPoint n;
    const RncVisibilityPoint point = {local.x, local.y, local.z};
    if (!RncOcclusionCorner(&view, point, ent->GetBoundRadius(), &n))
        return false;

    // Collision bounds can disagree with the displayed LOD. Confirm that
    // every vertex is strictly outside the SAME plane before skipping it.
    RwObject *obj = OBJECT;
    if (!obj || RwObjectGetType(obj) != rpATOMIC) return false;
    RpAtomic *atomic = (RpAtomic*)obj;
    RpGeometry *geo = RpAtomicGetGeometry(atomic);
    RwFrame *frame = RpAtomicGetFrame(atomic);
    if (!frame || !geo || geo->numMorphTargets != 1 || geo->numVertices <= 0) return false;
    RpMorphTarget *target = RpGeometryGetMorphTarget(geo, 0);
    if (!target) return false;
    const RwV3d *verts = RpMorphTargetGetVertices(target);
    const RwMatrix *world = RwFrameGetLTM(frame);
    if (!world || !verts) return false;
    for (int i = 0; i < geo->numVertices; ++i) {
        RwV3d w, v;
        RwV3dTransformPoints(&w, verts+i, 1, world);
        RwV3dTransformPoints(&v, &w, 1, (const RwMatrix*)&camera);
        const float slack = 64.0f * FLT_EPSILON *
            (1.0f + fabsf(w.x) + fabsf(w.y) + fabsf(w.z) + fabsf(v.x) + fabsf(v.y) + fabsf(v.z));
        if (!(v.y > view.nearY && v.x*n.x + v.y*n.y + v.z*n.z > slack)) return false;
    }
    return true;
}
"""


def _renderer(key, text):
    sa = key == "sa"
    # Wind and other pre-render effects can move geometry after this query.
    if sa:
        eligible = ("ent->GetIsTypeBuilding() && !ent->m_nFlags.bHasPreRenderEffects && "
                    "!CCamera::ms_bTestLastView && !TheCamera.m_bMirrorActive")
    elif key == "iii":
        eligible = ("ent->IsBuilding() && !IsTreeModel(ent->GetModelIndex()) && "
                    "!IsBannerModel(ent->GetModelIndex())")
    else:
        eligible = "ent->IsBuilding() && !ent->bHasPreRenderEffects"
    adapter = _ADAPTER.replace("ELIGIBLE", "(" + eligible + ")")
    adapter = adapter.replace("OBJECT", "ent->GetRwObject()" if sa else "ent->m_rwObject")
    adapter = adapter.replace("CAMERA", "TheCamera.GetInverseMatrix()" if sa else "TheCamera.GetCameraMatrix()")
    for i, side in enumerate(("Left", "Right", "Bottom", "Top")):
        adapter = adapter.replace(side.upper(), "TheCamera." + (
            f"Get{side}FrustumNormal()" if sa else f"m_vecFrustumNormals[{i}]"))
    start = text.index("CRenderer::SetupMapEntityVisibility(" if sa else "CRenderer::SetupEntityVisibility(")
    end = text.index("\n}", start)
    body = text[start:end]
    if sa:
        old = "pEntity->GetIsOnScreen() && !pEntity->IsEntityOccluded()"
        new = old + " && !RncOutsideCorner(pEntity)"
    else:
        old = "!ent->GetIsOnScreen()" + ("" if key == "iii" else " || ent->IsEntityOccluded()") + "){"
        new = old[:-2] + " || RncOutsideCorner(ent)){"
    if body.count(old) != (3 if key == "openlcs" else 2):
        raise ValueError(f"{key}: unexpected map visibility branches")
    # Insert before the function's return type, outside any class scope.
    pos = text.rfind("\n", 0, start) + 1
    if not sa:
        pos = text.rfind("\n", 0, pos - 1) + 1
    return (text[:pos] + "#include <float.h>\n#include <math.h>\n" + adapter +
            text[pos:start] + body.replace(old, new) + text[end:])


def _silhouette(sa, text):
    start = text.index("bool CActiveOccluder::IsPointWithinOcclusionArea(")
    begin = text.index("{", start)
    end = text.index("\n}", begin)
    if text[begin:end].count("IsPointInsideLine(") != 1:
        raise ValueError("Unexpected active silhouette predicate")
    if sa:
        count, args = "LinesUsed", "PointX, PointY, Radius"
        fields = "Lines[i].BaseX, Lines[i].BaseY, Lines[i].DeltaX, Lines[i].DeltaY"
    else:
        count, args = "linesCount", "pX, pY, area"
        fields = "lines[i].origin.x, lines[i].origin.y, lines[i].direction.x, lines[i].direction.y"
    body = f"""{{
    RncOcclusionEdge outline[6];
    if ({count} <= 0 || {count} > 6) return false;
    for (int i = 0; i < {count}; ++i) {{
        const RncOcclusionEdge edge = {{{fields}}};
        outline[i] = edge;
    }}
    return RncOcclusionCovered(outline, {count}, {args}) != 0;"""
    return text[:start] + _INCLUDE + "\n" + text[start:begin] + body + text[end:]


def patch(key: str, root: Path) -> None:
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(key)
    sa = key == "sa"
    files = ["Game/Core/Renderer.cpp" if sa else "renderer/Renderer.cpp"]
    if key != "iii":
        files.append("Game/Renderer/occlusion.cpp" if sa else "renderer/Occlusion.cpp")
    changes = {}
    for index, file in enumerate(files):
        path = root / "src" / file
        raw = path.read_bytes()
        newline = "\r\n" if b"\r\n" in raw else "\n"
        text = raw.decode("latin1").replace("\r\n", "\n")
        if _INCLUDE not in text:
            text = _silhouette(sa, text) if index else _renderer(key, text)
        symbol = "RncOcclusionCovered(" if index else "RncOcclusionCorner("
        if text.count(symbol) != 1 or text.count(_INCLUDE) != 1:
            raise ValueError(f"Incomplete occlusion integration in {file}")
        changes[path] = text.replace("\n", newline).encode("latin1")
    for path, data in changes.items():
        if path.read_bytes() != data:
            path.write_bytes(data)


def _one(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected Vulkan occlusion anchor {old!r}")
    return text.replace(old, new)


def shaders(core, out, *, hosted_layout=False):
    """Compile the two shared compute stages for the active uniform layout."""
    compiler = os.environ.get("GLSLANG_VALIDATOR") or shutil.which("glslangValidator") or (
        Path(__file__).resolve().parents[2] / "build/unified-sa/compiler/bin/glslang.exe")
    for stage in ("Reduce", "Cull"):
        src = core / f"Occlusion{stage}.comp"
        dest = out / f"Occlusion{stage}.inc"
        cmd = [compiler, "-V", "--target-env", "vulkan1.1", "--vn", "rnc" + stage]
        if hosted_layout:
            cmd.append("-DHOSTED=1")
        subprocess.run([*cmd, "-o", dest, src], check=True)


def hosted(llvm, work, core, folder, objs):
    """Replace the depth kernels and replay cache in hosted librw's existing indirect path."""
    out = work / "occlusion-hosted"
    out.mkdir(exist_ok=True)
    shaders(core, out, hosted_layout=True)
    lines = (folder / "build.ninja").read_text().splitlines()
    i, = (i for i, line in enumerate(lines) if line.startswith("build librw/") and
          "/vulkan/hosted/draw.cpp.obj: CXX_" in line)
    words = lines[i].split()
    slot = objs.index(folder / words[1][:-1])
    source = Path(words[3].replace("$:", ":")).parent
    flags = []
    for field in lines[i+1:i+10]:
        if not field.startswith("  "):
            break
        label, _, value = field.strip().partition(" = ")
        if label in ("DEFINES", "INCLUDES", "FLAGS"):
            flags.extend(shlex.split(value))

    def read(name):
        return (source / name).read_text(encoding="latin1")

    # Preserve the port's graphics shaders, descriptor ABI and fence ownership.
    batch = read("batch.inc")
    if "sizeof(Model)==736" not in batch or "sizeof(VkDrawIndexedIndirectCommand)==20" not in batch:
        raise ValueError("Check hosted indirect argument layout")
    batch = _one(batch, '#include "batch_spv.inc"', '''#include "batch_spv.inc"
#include "OcclusionReduce.inc"
#include "OcclusionCull.inc"''')
    for stage in ("Reduce", "Cull"):
        batch = _one(batch, "module(spv_" + stage.lower() + ")", "module(rnc" + stage + ")")
    submit = read("submit.inc")
    submit = _one(submit, "    if(host.rate && f.processed && f.submitted) {", """    if(f.processed && f.submitted)
        RncOcclusionResult(f.indirect()->tested, f.indirect()->rejected);
    if(host.rate && f.processed && f.submitted) {""")
    # Discard a depth snapshot after any non-monotone write, even if a port
    # maps a disabled test + enabled write to ALWAYS in its state conversion.
    draw = read("draw.cpp")
    for state in ("now", "State()"):
        guard = f"{state}.depthWrite && {state}.depthTest &&"
        draw = _one(draw, guard, f"{state}.depthWrite && !{state}.depthTest) BatchResetDepth();\n    if({guard}")
    import retainedreplay
    import hudcache
    import drawbounds
    import particlegpu
    batch, submit, commands = retainedreplay.adapt(batch, submit, read("commands.inc"))
    draw, submit = hudcache.hosted(draw, submit)
    draw = drawbounds.hosted(draw)
    draw = particlegpu.hosted(draw)
    for name, text in (("draw.cpp", '#include "OcclusionCore.h"\n#include "RetainedReplay.h"\n' + draw),
                       ("batch.inc", batch), ("submit.inc", submit), ("commands.inc", commands)):
        (out / name).write_bytes(text.encode("latin1"))
    obj = out / "draw.cpp.obj"
    subprocess.run([llvm / "bin/clang++.exe", *flags, "-iquote", source, "-I", core,
                    "-c", out / "draw.cpp", "-o", obj], check=True, cwd=folder)
    objs[slot] = obj


def adapt(name, text):
    """Apply before VkBatch.adapt on disposable direct librw translation units."""
    name = Path(name).name.lower()
    if name == "vkpipe.cpp":
        anchor = "void\nfreeInstanceData(Geometry *geometry)"
        text = _one(text, anchor, """void rncDepthUpload(VkBuffer,const unsigned char*,uint32,uint32);
void rncDepthForget(VkBuffer);
""" + anchor)
        anchor = "updateBuffer(header->vk->valloc, offset, size, data);"
        text = _one(text, anchor, "rncDepthForget(header->vk->vbuf); " + anchor)
        anchor = "\tuploadVertices(header);\n}\n\nvoid\ndefaultUninstanceCB"
        return _one(text, anchor, """    uploadVertices(header);
    if (header->numAttribs && attribs[0].index==ATTRIB_POS && !attribs[0].offset &&
        attribs[0].type==VK_FORMAT_R32G32B32_SFLOAT && header->totalNumVertex>0)
        rncDepthUpload(header->vk->vbuf,verts,header->totalNumVertex,attribs[0].stride);
}

void
defaultUninstanceCB""")
    if name == "vkdevice.cpp":
        text = _one(text, '#include "vkcore.h"', '''#include "vkcore.h"
#include <float.h>
#include <unordered_map>
#include "OcclusionDepth.h"''')
        anchor = "void\nvkDeferDestroyBuffer(VkBuffer buf, VmaAllocation alloc)\n{"
        text = _one(text, anchor, '#include "OcclusionDevice.inc"\n' + anchor + "\n    rncDepthForget(buf);")
        text = _one(text, "vkGlobals.queueFamily = i;",
                    "vkGlobals.queueFamily = i;\n                rncComputeFamily=(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)!=0;")
        text = _one(text, "VKCHECK(core.begin(curFrame));",
                    "VKCHECK(core.begin(curFrame));\n    rncDepthFrame();")
        anchor = "destroySwapchainResources(void)\n{"
        text = _one(text, anchor, anchor + "\n    rncSlot=nullptr;\n    rncDepth.close();")
        anchor = "if(!sceneMode)\n\t\tVKCHECK(vmaCreateImage(vkGlobals.allocator, &ici, &aci, &depthImage"
        text = _one(text, anchor, anchor.replace("!sceneMode", "!sceneMode && !rncSampleDepth(ici,aci)"))
        text = _one(text, "breakLastFrame ? rpClearStore : vkGlobals.renderPass",
                    "(rncDepth.device || breakLastFrame) ? rpClearStore : vkGlobals.renderPass")
        anchor = "vkCmdEndRenderPass(cmd);\n\tif(passTarget)"
        text = _one(text, anchor, "rncDepthInvalidate();\n\t" + anchor)
        anchor = "vkCmdClearAttachments(core.frame->cmd, n, ca, 1, &cr);"
        return _one(text, anchor, "if(ds & VK_IMAGE_ASPECT_DEPTH_BIT) rncDepthInvalidate();\n\t" + anchor)
    if name != "vkdraw.cpp":
        return text
    # VkBatch calls this only after a successful append. Record the same
    # argument slot the grouped submission (or command replay) will read.
    anchor = "static int32 lastDrawLayout = -1;"
    text = _one(text, anchor, """bool rncDepthConsider(VkCommandBuffer,const VkViewport&,bool,bool);
void rncDepthGroup(VkBuffer,VkBuffer,uint32,bool);
bool rncDepthDraw(VkCommandBuffer,VkBuffer,uint32,uint32);
static bool rncDepthEligible;
static void rncSubmitted(VkCommandBuffer cmd,VkBuffer vertex)
{
    VkBuffer args;
    uint32 index;
    if (RncGpuLastIndirect(cmd,&args,&index))
        rncDepthGroup(vertex,args,index,rncDepthEligible);
}
#define RNC_BATCH_SUBMITTED rncSubmitted
""" + anchor)
    anchor = "VkShaderData *sh = currentShader->vk;"
    text = _one(text, anchor, anchor + """
    const bool rigid=rncMesh && indexed && count && !vkGsMode() &&
        (sh->generic ? RncGpuRigidPosition(sh->vs) : (sh->id>=SH_DEFAULT && sh->id<=SH_DEFAULT_FL_NOAT)) &&
        (topo==VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST || topo==VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
    rncDepthEligible=rncDepthConsider(cmd,curViewport,
        rigid && rwStateCache.ztest && rwStateCache.zwrite && !rwStateCache.blendEnable &&
        !rwStateCache.stencilenable, !rwStateCache.ztest && rwStateCache.zwrite);""")
    anchor = "rwvkRecordDraw(cmd, nil, VK_NULL_HANDLE, 0, first, count, indexed);"
    return _one(text, anchor, """if (!rncDepthEligible || !boundVbuf || boundVoff ||
        !rncDepthDraw(cmd,boundVbuf,count,first))
        """ + anchor)
