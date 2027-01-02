"""Bind chapter resource indexes and packed math in the story scratch tree."""
from pathlib import Path
import re


def _once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected CPU bridge anchor: {old}")
    return text.replace(old, new)


def _edit(path, transform, marker):
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if marker in text:
        return
    updated = transform(text)
    if marker not in updated:
        raise ValueError(f"Missing CPU binding in {path}")
    if b"\r\n" in raw:
        updated = updated.replace("\n", "\r\n")
    path.write_bytes(updated.encode("latin1"))


def _body(text, signature, transform):
    if text.count(signature + "\n{") != 1:
        raise ValueError(f"Unexpected CPU function: {signature}")
    start = text.index(signature + "\n{") + len(signature) + 2
    end = text.index("\n}", start)
    return text[:start] + transform(text[start:end]) + text[end:]


def _models(text, sa, hashed):
    if sa:
        text = _once(text, '#include "../modern.h"', '#include "ModernCpu.h"')
        text = _once(text, "static resa_mc::Models<NUM_MODEL_INFOS> modelIndex;",
                     "static RncModelStorage<NUM_MODEL_INFOS> modelIndex;")
        # Existing SA setters call ResaModelsChanged on replacement and rename.
        read = """[](int32_t i, uint32_t* keyOut) -> int {
            auto* entry = ms_modelInfoPtrs[i];
            if (!entry) return 0;
            *keyOut = entry->GetHashKey();
            return 1;
        }"""
        for key, limits in [("hashKey", "0, NUM_MODEL_INFOS-1, ms_lastPositionSearched"),
                            ("key", "0, NUM_MODEL_INFOS-1, 0"), ("hashKey", "start, end, start")]:
            text = _once(text, f"modelIndex.find(ms_modelInfoPtrs, {key}, {limits})",
                         f"RncModelFind(modelIndex.get(), NUM_MODEL_INFOS, {read},\n"
                         f"        {key}, nullptr, nullptr, {limits}, 1)")
        return text

    anchor = '#include "ModelInfo.h"'
    text = _once(text, anchor, anchor + """
#include "ModernCpu.h"
static RncModelStorage<MODELINFOSIZE> modelIndex;
void RncModelsChanged() { modelIndex.changed(); }
""")
    for func in ("Initialise", "ShutDown"):
        text = _body(text, f"CModelInfo::{func}(void)", lambda old: "\n\tRncModelsChanged();" + old)
    assign = "CModelInfo::ms_modelInfoPtrs[id] = modelinfo;"
    if text.count(assign) != 6:
        raise ValueError("Check model registration sites")
    text = text.replace(assign, "RncModelsChanged();\n\t" + assign)
    if hashed:
        text = _once(text, "ms_modelInfoPtrs = modelInfos;", "RncModelsChanged();\n\tms_modelInfoPtrs = modelInfos;")
    count = "msNumModelInfos" if hashed else "MODELINFOSIZE"
    key = "entry->GetNameHashKey()" if hashed else "RncModelNameKey(entry->GetModelName(), MAX_MODEL_NAME)"
    query = "hashKey, nullptr, nullptr" if hashed else """RncModelNameKey(name, MAX_MODEL_NAME), name,
        [](int32_t i, const char* value) -> int {
            return !CGeneral::faststricmp(ms_modelInfoPtrs[i]->GetModelName(), value);
        }"""

    def lookup(old):
        ranged = "minIndex" in old
        limits = "minIndex, maxIndex, minIndex" if ranged else f"0, {count}-1, 0"
        output = "" if ranged else "if (id) *id = match;"
        before = "\tCBaseModelInfo *modelinfo;"
        return _once(old, before, f"""    const int match = RncModelFind(modelIndex.get(), {count},
        [](int32_t i, uint32_t* keyOut) -> int {{
            auto* entry = ms_modelInfoPtrs[i];
            if (!entry) return 0;
            *keyOut = {key};
            return 1;
        }}, {query}, {limits}, 1);
    if (match != RNC_MODEL_SCAN) {{
        if (match < 0) return nil;
        {output}
        return ms_modelInfoPtrs[match];
    }}
""" + before)

    text = _body(text, "CModelInfo::GetModelInfo(const char *name, int *id)", lookup)
    if "CModelInfo::GetModelInfo(const char *name, int minIndex" in text:
        text = _body(text, "CModelInfo::GetModelInfo(const char *name, int minIndex, int maxIndex)", lookup)
    if hashed:
        text = _body(text, "CModelInfo::GetModelInfoFromHashKey(uint32 hashKey, int *id)", lookup)
    return text


def _textures(text, sa, chunk):
    capacity = "TXDSTORE_SIZE" if sa else "TXDSTORESIZE"
    anchor = '#include "TxdStore.h"'
    text = _once(text, anchor, anchor + f'\n#include "ModernCpu.h"\nstatic RncModelStorage<{capacity}> txdIndex;')
    for func in ("Initialise", "Shutdown"):
        text = _body(text, f"CTxdStore::{func}({'' if sa else 'void'})",
                     lambda old: "\n    txdIndex.changed();" + old)
    if chunk:
        text = _once(text, "ms_pTxdPool = pool;", "txdIndex.changed();\n\tms_pTxdPool = pool;")
    deletion = "ms_pTxdPool->Delete(ms_pTxdPool->GetSlot(index));" if sa else "ms_pTxdPool->Delete(def);"
    text = _once(text, deletion, deletion + "\n    txdIndex.changed();")
    entry = "pTxdDef" if sa else "def"
    slot = f"ms_pTxdPool->GetJustIndex({entry})"
    value = "pTxdDef->m_hashKey" if sa else "RncModelNameKey(def->name, sizeof(def->name))"
    text = _once(text, f"return {slot};", f"""const int allocated = {slot};
    RncModelInsert(txdIndex.get(), allocated, {value});
    return allocated;""")

    def lookup(old):
        cursor = sa and "ms_lastSlotFound" in old
        if sa:
            query = "key" if cursor else "static_cast<uint32_t>(hashKey)"
            query += ", nullptr, nullptr"
            read = "slot->m_hashKey"
            anchor = "    for (int32 i = "
        else:
            query = """RncModelNameKey(name, sizeof(TxdDef::name)), name,
        [](int32_t i, const char* value) -> int {
            return !CGeneral::faststricmp(GetSlot(i)->name, value);
        }"""
            read = "RncModelNameKey(slot->name, sizeof(slot->name))"
            anchor = "\tfor(int i = "
        start = old.index(anchor)
        order = "ms_lastSlotFound, -1" if cursor else "0, 1"
        update = "if (match >= 0) ms_lastSlotFound = match;" if cursor else ""
        return old[:start] + f"""    const int count = ms_pTxdPool->GetSize();
    const int match = RncModelFind(txdIndex.get(), count,
        [](int32_t i, uint32_t* keyOut) -> int {{
            auto* slot = ms_pTxdPool->GetSlot(i);
            if (!slot) return 0;
            *keyOut = {read};
            return 1;
        }}, {query}, 0, count - 1, {order});
    if (match != RNC_MODEL_SCAN) {{
        {update}
        return match;
    }}
""" + old[start:]

    name = "pName" if sa else "name"
    text = _body(text, f"CTxdStore::FindTxdSlot(const char *{name})", lookup)
    if sa:
        text = _body(text, "CTxdStore::FindTxdSlotFromHashKey(const int32 hashKey)", lookup)
    return text


def _math(text, sa, matrix):
    if sa:
        text = _once(text, '#include "../modern.h"', '')
    text = '#include "ModernCpuMath.h"\n' + text
    pos = "GetTranslate()" if sa else "GetPosition()"
    if matrix:
        source, target = ("m", "output") if sa else ("src", "dst")

        def invert(old):
            body = f"""
    rnc_cpu::invert({target}, {target}.{pos}, {source}, {source}.{pos});
    return {target};"""
            if "#ifndef FIX_BUGS" in old:
                # The non-fixed build deliberately writes matrix flag lanes.
                body = "\n#ifdef FIX_BUGS" + body + "\n#else" + old + "\n#endif"
            return body

        text = _body(text, f"Invert(const CMatrix &{source}, CMatrix &{target})", invert)
        return _body(text, "operator*(const CMatrix &m1, const CMatrix &m2)", lambda _: f"""
    CMatrix out;
    rnc_cpu::compose(out, out.{pos}, m1, m1.{pos}, m2, m2.{pos});
    return out;""")
    text = _body(text, "CrossProduct(const CVector &v1, const CVector &v2)",
                 lambda _: "\n    return rnc_cpu::cross(v1, v2);")
    m, v = ("m", "v") if sa else ("mat", "vec")
    args = f"(const CMatrix &{m}, const CVector &{v})"
    text = _body(text, "Multiply3x3" + args,
                 lambda _: f"\n    return rnc_cpu::vector<CVector>(rnc_cpu::transform({m}, {v}));")
    text = _body(text, f"Multiply3x3(const CVector &{v}, const CMatrix &{m})",
                 lambda _: f"\n    return rnc_cpu::vector<CVector>(rnc_cpu::Rows({m}).multiply({v}, false));")
    return _body(text, "operator*" + args,
                 lambda _: f"\n    return rnc_cpu::point({m}, {m}.{pos}, {v});")


def _quaternion(text, sa):
    text = '#include "ModernCpuMath.h"\n' + text
    old = ("\n        ".join(f"{c} = fBeta * quatStart.{c} + fAlpha * quatEnd.{c};" for c in "xyzw")
           if sa else "*this = w1 * q1 + w2 * q2;")
    args = "quatStart, quatEnd, fBeta, fAlpha" if sa else "q1, q2, w1, w2"
    return _once(text, old, f"rnc_cpu::blendQuaternion(*this, {args});")


def _sight(text, sa):
    # Keep filtering, nearest-hit order and the tail in the native loop.
    if sa:
        loop = "for (int32 i = 0; i < pColData->m_nNoOfTriangles; i++)\n    {"
        count, array = "pColData->m_nNoOfTriangles", "pColData->m_pTrianglePlaneArray"
        ends, height = "lineTransform.m_vecStart, lineTransform.m_vecEnd", "p.GetNormalOffset()"
    else:
        loop = "for(i = 0; i < model.numTriangles; i++){"
        count, array = "model.numTriangles", "model.trianglePlanes"
        ends, height = "newline.p0, newline.p1", "p.dist"
    for method in ("Test", "Process"):
        start = text.index("CCollision::" + method + "LineOfSight(")
        end = text.index("\n}", start)
        site = text.rindex(loop, start, end)
        if method + "LineTriangle(" not in text[site:end]:
            raise ValueError("Check sight line candidates")
        replacement = f"""{{
    unsigned rncSkip = 0;
    {loop}
        if ((i & 3) == 0)
            rncSkip = {count} - i < 4 ? 0 : rnc_cpu::separatedPlanes(
                {ends}, {array} + i, RncPlaneOffset);
        if (rncSkip & (1u << (i & 3))) continue;"""
        close = text.index("\n    }" if sa else "\n\t}", site) + (6 if sa else 3)
        text = text[:site] + replacement + text[site+len(loop):close] + "\n    }" + text[close:]
    method = text.index("CCollision::TestLineOfSight(")
    start = text.rindex("\n", 0, method)+1
    if not sa:
        start = text.rindex("\n", 0, start-1)+1
    return text[:start] + f"static inline float RncPlaneOffset(const CColTrianglePlane& p) {{ return {height}; }}\n" + text[start:]


def _collision(text, sa):
    text = '#include "ModernCpuMath.h"\n' + text
    vec, previous, sqrt, a, b = (
        ("vec", "fDistanceSqr", "CMaths::Sqrt", "sphereA.m_fRadius", "sphereB.m_fRadius") if sa
        else ("dist", "mindistsq", "Sqrt", "s1.radius", "s2.radius"))
    distance = ("float fMagnitude" if sa else "float d") + f" = {vec}.Magnitude() - {b};"
    text = _once(text, distance, f"""const float separationSq = rnc_cpu::lengthSquared({vec});
    if (rnc_cpu::separated(separationSq, {a}, {b}, {previous})) return false;
    """ + distance.replace(f"{vec}.Magnitude()", f"{sqrt}(separationSq)"))
    delta = "sphereA.m_vecCentre - sphereB.m_vecCentre" if sa else "s1.center - s2.center"
    text = _once(text, f"return ({delta}).MagnitudeSqr() <", f"return rnc_cpu::lengthSquared({delta}) <")

    def line(body):
        direction, offset, c, start = (
            ("vecDirection", "vec", "sphere.m_vecCentre", "line.m_vecStart") if sa
            else ("v01", "v0c", "sph.center", "line.p0"))
        dot = f"DotProduct({direction}, {offset})"
        pos = body.rindex("\n", 0, body.index(dot))
        center = f"CVECTORHACK({c})" if "CVECTORHACK(" in body else c
        for i, expr in enumerate((dot, f"{center}.MagnitudeSqr()", f"DotProduct({c}, {start})",
                                  f"{start}.MagnitudeSqr()")):
            body = _once(body, expr, f"ray.value[{i}]")
        return body[:pos] + f"""
    const auto ray = rnc_cpu::dots<CVector>({direction}, {offset}, {center}, {center},
                                            {center}, {start}, {start}, {start});""" + body[pos:]

    sphere = "sphere" if sa else "sph"
    text = _body(text, f"CCollision::TestLineSphere(const CColLine &line, const CColSphere &{sphere})", line)
    if not sa:
        old = ("CVector2D c(DotProduct(vec1, vac), DotProduct(vec2, vac));\n"
               "\tCVector2D s(DotProduct(vec1, vas), DotProduct(vec2, vas));")
        if text.count(old) != 2:
            raise ValueError("Check sphere/triangle coordinate projections")
        return text.replace(old, """const auto uv = rnc_cpu::dots(vec1, vac, vec2, vac, vec1, vas, vec2, vas);
    CVector2D c(uv.value[0], uv.value[1]);
    CVector2D s(uv.value[2], uv.value[3]);""")

    # Test and Process use opposite operand order. Preserve the chapter's
    # coordinate convention and keep its edge, corner and surface tests.
    for reverse in (False, True):
        x, y = ("vecAxisA, vec", "vecAxisB, vec") if reverse else ("vec, vecAxisA", "vec, vecAxisB")
        ordered = ("vecAxisA, edge, vecAxisB, edge, vecAxisA, vec, vecAxisB, vec" if reverse else
                   "edge, vecAxisA, edge, vecAxisB, vec, vecAxisA, vec, vecAxisB")
        text = _once(text, f"""CVector vec = vec3 - vec1;
    float fCoorVec2A = DotProduct({x});
    float fCoorVec2B = DotProduct({y});

    vec = sphere.m_vecCentre - vec1;
    float fCoorPointA = DotProduct({x});
    float fCoorPointB = DotProduct({y});""", f"""CVector edge = vec3 - vec1;
    CVector vec = sphere.m_vecCentre - vec1;
    const auto uv = rnc_cpu::dots({ordered});
    float fCoorVec2A = uv.value[0];
    float fCoorVec2B = uv.value[1];
    float fCoorPointA = uv.value[2];
    float fCoorPointB = uv.value[3];""")
    return _sight(text, sa)


def _references(text, sa):
    capacity = "NUM_REFERENCES" if sa else "NUMREFERENCES"
    anchor = f"CReference CReferences::aRefs[{capacity}];"
    text = _once(text, anchor, anchor + f"""
#include "ModernCpu.h"
typedef rnc_cpu::ReferenceReserve<CReference, {capacity}> RncReferenceReserve;
static RncReferenceReserve referenceReserve;""")
    text = _body(text, "CReferences::Init(" + ("" if sa else "void") + ")",
                 lambda old: "\n    referenceReserve.reset();" + old)
    # Keep SA's emergency scan when both the free list and reserve run dry.
    # Classic previously dropped the registration with no scan on exhaustion.
    anchor = "CEntity *pEntity;" if sa else "ref = CReferences::pEmptyList;"
    refill = f"""if (!CReferences::pEmptyList) {{
        CReference* extra = referenceReserve.take();
        if (extra) {{
            extra->{'pNext' if sa else 'next'} = 0;
            CReferences::pEmptyList = extra;
        }}
    }}
    """
    text = _body(text, "CEntity::RegisterReference(CEntity **" + ("ppAddress)" if sa else "pent)"),
                 lambda old: _once(old, anchor, refill + anchor))
    if not sa:
        text += """
static RncReferenceReserve savedReferences;
void RncStoreReferenceReserve() { savedReferences = referenceReserve; }
void RncRestoreReferenceReserve() { referenceReserve = savedReferences; }
"""
    address = "&" if sa else ""
    return text + f"""
void RncPruneReferenceSlice()
{{
    const unsigned phase = referenceReserve.advance();
    rnc_cpu::pruneSlice({address}CPools::GetPedPool(), phase);
    rnc_cpu::pruneSlice({address}CPools::GetVehiclePool(), phase);
    rnc_cpu::pruneSlice({address}CPools::GetObjectPool(), phase);
}}
"""


def _replay(text):
    # The classic replay snapshot keeps raw links into the reference array.
    # Copy the auxiliary slots and cursor alongside it at both boundaries.
    for action, anchor in (("Store", "pEmptyReferences = CReferences::pEmptyList;"),
                           ("Restore", "CReferences::pEmptyList = pEmptyReferences;")):
        name = f"Rnc{action}ReferenceReserve"
        text = _once(text, anchor, anchor + f"\n    extern void {name}();\n    {name}();")
    return text


def _world(text, sa):
    old = ("// Every 64 frames\n    if (EVERY_N_FRAMES(64))\n        " if sa else
           "if(!(CTimer::GetFrameCounter() & 63)) ") + "CReferences::PruneAllReferencesInWorld();"
    return _once(text, old, "extern void RncPruneReferenceSlice();\n    RncPruneReferenceSlice();")


def _check_registrations(src):
    # These two formats have an inline setter, so the owner of every call
    # must either register a new slot or invalidate the index on rename.
    loader = (src / "core/FileLoader.cpp").read_text(encoding="latin1")
    registered = re.findall(r"(\w+) = CModelInfo::Add\w+Model\(.*?\);\s+\1->SetModelName\(", loader)
    if not registered or len(registered) != loader.count("->SetModelName("):
        raise ValueError("Check model index invalidation in FileLoader")


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported CPU source: {key}")
    sa, chunk = key == "sa", key == "openlcs"
    src = root / ("src/Game" if sa else "src")
    if not sa and not chunk:
        _check_registrations(src)
    models = src / ("ModelInfo" if sa else "modelinfo")
    _edit(models / "ModelInfo.cpp", lambda s: _models(s, sa, chunk), "RncModelFind(")
    _edit(src / ("RwStuff" if sa else "rw") / "TxdStore.cpp",
          lambda s: _textures(s, sa, chunk), "RncModelInsert(")
    if not sa:
        # FileLoader sets names immediately after Add* registration. Later
        # renames use the special-model streamer or the chunk model setter.
        if chunk:
            path, anchor = models / "BaseModelInfo.cpp", "m_nameKey = CKeyGen::GetUppercaseKey(name);"
        else:
            path, anchor = src / "core/Streaming.cpp", "mi->SetModelName(modelName);"
        _edit(path, lambda s: _once(s, anchor, "extern void RncModelsChanged();\n\tRncModelsChanged();\n\t" + anchor),
              "RncModelsChanged();")
    maths = src / ("Maths" if sa else "math")
    _edit(maths / "Matrix.cpp", lambda s: _math(s, sa, True), "rnc_cpu::compose(")
    _edit(maths / "Vector.cpp", lambda s: _math(s, sa, False), "rnc_cpu::cross(")
    _edit(maths / "Quaternion.cpp", lambda s: _quaternion(s, sa), "rnc_cpu::blendQuaternion(")
    _edit(src / ("Collision" if sa else "collision") / "Collision.cpp",
          lambda s: _collision(s, sa), "rnc_cpu::separated(")
    core = src / ("Core" if sa else "core")
    _edit(core / ("references.cpp" if sa else "References.cpp"),
          lambda s: _references(s, sa), "RncPruneReferenceSlice(")
    _edit(core / "World.cpp", lambda s: _world(s, sa), "RncPruneReferenceSlice(")
    if not sa:
        _edit(src / "control/Replay.cpp", _replay, "RncStoreReferenceReserve(")
