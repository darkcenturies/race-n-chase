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
    return _body(text, "operator*" + args,
                 lambda _: f"\n    return rnc_cpu::point({m}, {m}.{pos}, {v});")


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
