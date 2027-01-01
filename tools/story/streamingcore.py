"""Bind native request lists and CD channels to the shared sector scheduler."""
from pathlib import Path
import re
from textwrap import dedent, indent


def _once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise ValueError(f"Unexpected streaming source: {old!r}")
    return text.replace(old, new)


def _between(text: str, start: str, end: str) -> str:
    left = text.index(start)
    return text[left:text.index(end, left + len(start))]


def _choose(text: str, extended: bool) -> str:
    signature = "CStreaming::GetNextFileOnCd(int32 "
    start = text.index("{", text.index(signature))
    end = text.index("\n}", start)
    old = text[start:end]
    if extended:
        cursor, priority = "cdPosn", "bUsePriority"
        head, tail, advance = "ms_pStartRequestedList->GetNext()", "ms_pEndRequestedList", "pRequest->GetNext()"
        node, index = "pRequest", "index"
        # Preserve native parent-dictionary, animation and cutscene rules.
        rules = _between(old, "        if (index < RESOURCE_ID_TXD)", "        posn = ms_aInfoForModel[index]")
        rules = re.sub(r"(?m)^[ \t]*pRequest = pNextRequest;\n", "", rules)
        rules = "if (onlyPriority && !pRequest->IsFlagSet(STRFLAG_PRIORITY_LOAD)) return -2;\n" + dedent(rules)
        finish = "*sector = pRequest->GetCdPosn();\nreturn index;"
    else:
        cursor, priority = "lastPosn", "priority"
        head, tail, advance = "ms_startRequestedList.m_next", "&ms_endRequestedList", "si->m_next"
        node, index = "si", "streamId"
        rules = _between(old, "\t\tif(streamId < STREAM_OFFSET_TXD)", "\t\tif(ms_aInfoForModel[streamId].GetCdPosnAndSize")
        rules = "if (onlyPriority && !si->IsPriority()) return -2;\n" + dedent(rules)
        finish = """\
uint32 size;
if (si->GetCdPosnAndSize(*sector, size)) return streamId;
DecrementRef(streamId);
si->RemoveFromList();
si->m_loadState = STREAMSTATE_LOADED;
return -2;"""
    # Save next before any dependency insertions or removals, just as the
    # native iterator did. The scheduler fetches priorityCount on every step.
    visit = rules.replace("continue;", "return -2;") + finish
    if "pNextRequest" in visit or "continue;" in visit:
        raise ValueError("Unexpected queue traversal")
    return text[:start] + f"""{{
    CStreamingInfo* current = nullptr;
    return RncStreamChoose((uint32){cursor}, {priority}, &ms_numPriorityRequests, &current,
        [](void* state, int restart, int onlyPriority, uint32_t* sector) -> int32_t {{
            CStreamingInfo*& next = *static_cast<CStreamingInfo**>(state);
            if (restart) next = {head};
            if (next == {tail}) return -1;
            CStreamingInfo* {node} = next;
            next = {advance};
            const int32 {index} = (int32)({node} - ms_aInfoForModel);
{indent(visit, '            ')}
        }});""" + text[end:]


def _channel(old: str, extended: bool) -> str:
    if extended:
        ids, offsets, first, pos = "currentLoading", "bufferOffset", "index", "startPosn"
        # IFP resources impose a large-file restriction on their successors,
        # but are themselves allowed after a large resource.
        dependencies = _between(old, "            int32 txd = pModelInfo->GetTexDictionary()",
                                "        else if (bIsLoadingLargeFile && size")
        checks = """\
if (info.GetStatus() != STRINFO_LOADREQUESTED) return 0;
if (!info.GetCdPosnAndSize(item->sector, item->sectors)) return 0;
if (ms_numPriorityRequests && !info.IsFlagSet(STRFLAG_PRIORITY_LOAD)) return 0;
if (index < RESOURCE_ID_TXD) {
    CBaseModelInfo* pModelInfo = CModelInfo::GetModelInfo(index);
    const auto type = pModelInfo->GetModelType();
    if (type == MI_TYPE_PED) item->flags |= RNC_STREAM_PED;
    if (type == MI_TYPE_VEHICLE) item->flags |= RNC_STREAM_LARGE;
""" + dedent(dependencies).replace("break;", "return 0;") + """\
if (index >= RESOURCE_ID_TXD && item->sectors > STREAMING_LARGE_FILE_SECTORS) {
    item->flags |= RNC_STREAM_LARGE;
    if (index >= RESOURCE_ID_IFP && index < RESOURCE_ID_RRR) item->flags |= RNC_STREAM_ALLOW_LARGE;
}"""
        commit = """\
info.SetStatus(STRINFO_LOADING);
info.RemoveFromList();
--ms_numModelsRequested;
if (info.IsFlagSet(STRFLAG_PRIORITY_LOAD)) {
    info.ClearFlag(STRFLAG_PRIORITY_LOAD);
    --ms_numPriorityRequests;
}
return info.GetNextModelOnCd();"""
        mask = "0u"
    else:
        ids, offsets, first, pos = "streamIds", "offsets", "streamId", "posn"
        large = re.search(r"haveBigFile && size > (\d+)", old)[1]
        anim = "if (AnimNotLoaded(model->GetAnimFileIndex())) return 0;" if "AnimNotLoaded(" in old else ""
        checks = f"""\
if (info.m_loadState != STREAMSTATE_INQUEUE) return 0;
if (!info.GetCdPosnAndSize(item->sector, item->sectors)) return 0;
if (ms_numPriorityRequests && !info.IsPriority()) return 0;
if (index < STREAM_OFFSET_TXD) {{
    auto* model = CModelInfo::GetModelInfo(index);
    const auto type = model->GetModelType();
    if (type == MITYPE_PED) item->flags |= RNC_STREAM_PED;
    if (type == MITYPE_VEHICLE) item->flags |= RNC_STREAM_LARGE;
    if (TxdNotLoaded(model->GetTxdSlot())) return 0;
    {anim}
}} else if (item->sectors > {large}) item->flags |= RNC_STREAM_LARGE;"""
        commit = """\
info.m_loadState = STREAMSTATE_READING;
info.RemoveFromList();
DecrementRef(index);
return info.m_nextID;"""
        mask = "0xff000000u"  # high byte of packed IMG position
    return f"""\
    const uint32 capacity = (uint32)ms_streamingBufferSize;
    RncStreamChannel output = {{
        ms_channel[ch].{ids}, ms_channel[ch].{offsets},
        sizeof(ms_channel[ch].{ids}) / sizeof(ms_channel[ch].{ids}[0]),
        capacity, size > capacity ? capacity * 2u : capacity, {mask}
    }};
    const int32 totalSize = RncStreamCoalesce(&output, {first}, {pos}, nullptr,
        [](void*, int32_t index, RncStreamItem* item) -> int {{
            CStreamingInfo& info = ms_aInfoForModel[index];
{indent(checks, '            ')}
            return 1;
        }},
        [](void*, int32_t index) -> int32_t {{
            CStreamingInfo& info = ms_aInfoForModel[index];
{indent(commit, '            ')}
        }});
    if (!totalSize) {{
        if (size > capacity) ms_bLoadingBigModel = false;
        return;
    }}
"""


def _batch(text: str, extended: bool) -> str:
    start = text.index("{", text.index("CStreaming::RequestModelStream(int32 ch)"))
    end = text.index("\n}", start)
    body = text[start:end]
    if extended:
        declarations = _between(body, "    CStreamingInfo *pToLoad;", "    index = GetNextFileOnCd(cdPosn, true);")
        body = _once(body, declarations, """\
    uint32 startPosn, size;
    int32 index;
    int32 cdPosn = CdStreamGetLastPosn();
""")
        old = _between(body, "    for (i = 0; i < NUM_STREAMING_CHANNEL_MODELS", "    CdStreamRead(ch,")
    else:
        declarations = _between(body, "\tint totalSize;", "\tlastPosn = CdStreamGetLastPosn();")
        body = _once(body, declarations, "\tuint32 posn, size;\n\n")
        old = _between(body, "\t// Load up to 4 adjacent files", "\t// Now read the data")
    body = _once(body, old, _channel(old, extended))
    return text[:start] + body + text[end:]


def _sector(text: str, extended: bool) -> str:
    start = text.index("{", text.index("CStreaming::ProcessEntitiesInSectorList(CPtrList &list, float "))
    end = text.index("\n}", start)
    body = text[start:end]
    if extended:
        anchor = "    float radiusSqr = radius * radius;"
        body = _once(body, anchor, anchor + """
    const RncStreamArea area = {CenterX, CenterY, MinX, MinY, MaxX, MaxY, radiusSqr};""")
        lookup = "            pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());"
        body = _once(body, lookup, """            const CVector& position = pEntity->GetPosition();
            if (!area.measure(position.x, position.y, DistanceSqr)) continue;
""" + lookup)
        old = _between(body, "            if (pEntity->GetPosition().x > MinX", "                if (DistanceSqr < maxDist)")
        body = _once(body, old, "            {\n")
    else:
        # Only the chunk loader has a separate handheld streaming envelope.
        def standard(code):
            return "#ifndef _3DS\n" + code + "#endif\n" if "IsEntityInsideStreamingEnvelope(" in body else code

        body = _once(body, "\tCVector2D pos;\n", standard(
            "    const RncStreamArea area = {x, y, xmin, ymin, xmax, ymax, sq(STREAM_DIST)};\n"))
        lookup = "\t\t\tCTimeModelInfo *mi = (CTimeModelInfo*)CModelInfo::GetModelInfo(e->GetModelIndex());"
        body = _once(body, lookup, standard("""            const CVector& position = e->GetPosition();
            float distanceSquared;
            if (!area.measure(position.x, position.y, distanceSquared)) continue;
""") + lookup)
        body = _once(body, "\t\t\t\tpos = CVector2D(e->GetPosition());\n", "")
        body = _once(body, """if(xmin < pos.x && pos.x < xmax &&
\t\t\t\t   ymin < pos.y && pos.y < ymax &&
\t\t\t\t   (CVector2D(x, y) - pos).MagnitudeSqr() < lodDistSq)""",
                     "if (distanceSquared < lodDistSq)")
    return text[:start] + body + text[end:]


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported streaming source: {key}")
    extended = key == "sa"
    path = root / ("src/Game/Renderer/streaming.cpp" if extended else "src/core/Streaming.cpp")
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if '#include "StreamingCore.h"' in text:
        if any(text.count(marker) != 1 for marker in ("RncStreamChoose(", "RncStreamCoalesce(", "RncStreamArea area")):
            raise ValueError("Incomplete streaming bridge")
        return
    text = _once(text, '#include "Streaming.h"', '#include "Streaming.h"\n#include "StreamingCore.h"')
    text = _sector(_batch(_choose(text, extended), extended), extended)
    path.write_bytes(text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1"))
