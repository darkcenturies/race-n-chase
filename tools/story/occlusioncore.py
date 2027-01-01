"""Bind native silhouette tests and reject confirmed off-corner static geometry."""
from pathlib import Path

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
