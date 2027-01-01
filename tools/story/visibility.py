"""Use the common clipping predicates from the disposable chapter sources."""
from pathlib import Path


_INCLUDE = '#include "Visibility.h"'
_VIEW = """	const RncVisibilityFrustum view = {
		CDraw::GetNearClipZ(), CDraw::GetFarClipZ(),
		m_vecFrustumNormals[0].x, m_vecFrustumNormals[0].y,
		m_vecFrustumNormals[1].x, m_vecFrustumNormals[1].y,
		m_vecFrustumNormals[2].y, m_vecFrustumNormals[2].z,
		m_vecFrustumNormals[3].y, m_vecFrustumNormals[3].z
	};
"""


def _classic(text: str) -> str:
    # Keep the engine's transform, including the in-place box transformation
    # used by callers. Only the camera-space tests go through the shared ABI.
    for function, anchor, radius in (
        ("IsPointVisible", "if(c.y < CDraw::GetNearClipZ())", "0.0f"),
        ("IsSphereVisible", "if(c.y + radius < CDraw::GetNearClipZ())", "radius"),
        ("IsBoxVisible", "for(i = 0; i < 8; i++){\n\t\tif(box[i].y <", None),
    ):
        start = text.index("CCamera::" + function + "(")
        end = text.index("\n}", start)
        block = text[start:end]
        cut = block.index("\t" + anchor)
        old = block[cut:]
        if old.count("CDraw::GetFarClipZ()") != 1 or old.count("m_vecFrustumNormals[") != 8:
            raise ValueError(f"Unrecognized camera predicates in {function}")
        if radius:
            call = f"\treturn RncVisibilitySphere(&view, c.x, c.y, c.z, {radius}) != 0;"
        else:
            if old.count("frustumTests[") != 7:
                raise ValueError("Unrecognized camera box test")
            call = """	RncVisibilityPoint corners[8];
	for (i = 0; i < 8; ++i) {
		corners[i].x = box[i].x;
		corners[i].y = box[i].y;
		corners[i].z = box[i].z;
	}
	return RncVisibilityBox(&view, corners) != 0;"""
        prefix = block[:cut].replace("\tint frustumTests[6] = { 0 };\n", "")
        text = text[:start] + prefix + _VIEW + call + text[end:]
    return text


def _sa(text: str) -> str:
    # Camera.h implements its predicate inline. Adapt the renderer's entity
    # queries at the call site while retaining both extra camera views.
    old = "    return TheCamera.IsSphereVisible(centre, GetBoundRadius());"
    if text.count(old) != 1:
        raise ValueError("Unrecognized entity visibility path")
    return text.replace(old, """    const RncVisibilityFrustum view = {
        CDraw::GetNearClipZ(), CDraw::GetFarClipZ(),
        TheCamera.GetLeftFrustumNormal().x, TheCamera.GetLeftFrustumNormal().y,
        TheCamera.GetRightFrustumNormal().x, TheCamera.GetRightFrustumNormal().y,
        TheCamera.GetBottomFrustumNormal().y, TheCamera.GetBottomFrustumNormal().z,
        TheCamera.GetTopFrustumNormal().y, TheCamera.GetTopFrustumNormal().z
    };
    const float radius = GetBoundRadius();
    const CMatrix *views[3] = {&TheCamera.GetInverseMatrix(), NULL, NULL};
    int count = 1;
    if (CCamera::ms_bTestLastView) views[count++] = &CCamera::ms_matLastInverse;
    if (TheCamera.m_bMirrorActive) views[count++] = &TheCamera.GetMirrorInverseMatrix();
    for (int i = 0; i < count; ++i)
    {
        CVector local(centre.x, centre.y, centre.z);
        RwV3dTransformPoints(&local, &local, 1, (const RwMatrix *)views[i]);
        if (RncVisibilitySphere(&view, local.x, local.y, local.z, radius)) return true;
    }
    return false;""")


def patch(key: str, root: Path) -> None:
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(f"Unsupported chapter {key}")
    path = root / ("src/Game/Core/Entity.cpp" if key == "sa" else "src/core/Camera.cpp")
    original = path.read_bytes()
    text = original.decode("utf-8").replace("\r\n", "\n")
    if _INCLUDE not in text:
        include = '#include "Camera.h"'
        if text.count(include) != 1:
            raise ValueError(f"Unexpected camera include in {path}")
        text = text.replace(include, include + "\n" + _INCLUDE)
        text = _sa(text) if key == "sa" else _classic(text)
    if (text.count(_INCLUDE) != 1 or
            text.count("RncVisibilitySphere(") != (1 if key == "sa" else 2) or
            text.count("RncVisibilityBox(") != (0 if key == "sa" else 1)):
        raise ValueError(f"Incomplete visibility integration in {path}")
    if b"\r\n" in original:
        text = text.replace("\n", "\r\n")
    if original != text.encode("utf-8"):
        path.write_bytes(text.encode("utf-8"))
