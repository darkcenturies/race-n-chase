"""Build the common world batches from each live renderer's visible slots."""
from pathlib import Path
import re


def traversal(road, sa):
    # Both loops still execute the native per-entity material and alpha policy.
    prefix = "int i" if sa else "i"
    pass_name = "roadBatches" if road else "worldBatches"
    slot = "run" if road else "RNC_SCENE_BLOCK - 1 - run"
    return f"""
    for (int base = 0; base < ms_nNoOfVisibleEntities; base += RNC_SCENE_BLOCK) {{
        const RncSceneBlock& block = rncBatches[base / RNC_SCENE_BLOCK];
        for (int run = 0; run < block.{pass_name}; ++run) {{
            const RncSceneRange span = block.batches[{slot}];
            for ({prefix} = base + span.first; i < base + span.end; ++i) {{"""


def patch(key: str, root: Path) -> None:
    sa = key == "sa"
    path = root / "src" / ("Game/Core/Renderer.cpp" if sa else "renderer/Renderer.cpp")
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if '#include "SceneCore.h"' in text:
        return
    capacity = "MAX_VISIBLE_ENTITY_PTRS" if sa else "NUMVISIBLEENTITIES"
    definition = f"CEntity *CRenderer::ms_aVisibleEntityPtrs[{capacity}];"
    if text.count(definition) != 1:
        raise ValueError(f"{key}: visible array changed")
    text = '#include "SceneCore.h"\n' + text.replace(definition, definition + """
static RncSceneBlock rncBatches[(CAPACITY + RNC_SCENE_BLOCK - 1) / RNC_SCENE_BLOCK];
static int rncPrepared = -1;""".replace("CAPACITY", capacity))
    # A new scene, including a mirror, invalidates the road-to-world handoff.
    text = text.replace("ms_nNoOfVisibleEntities = 0;", "rncPrepared = -1;\n    ms_nNoOfVisibleEntities = 0;")
    start = text.index("CRenderer::RenderRoads(")
    next_fn = text.index("CRenderer::RenderEverythingBarRoads(", start)
    r = text.index("for (int32 i = 0;" if sa else "for(i = 0;", start, next_fn)
    w = text.index("for (int32 i = 0;" if sa else "for(i = 0;", next_fn)
    if sa:
        classifier = text[text.index("if (pEntity->GetIsTypeBuilding()", r):text.index("\n            RenderOneRoad", r)]
        if text.count(classifier) < 2:
            raise ValueError("Mismatched wet road rules")
        road_body = "\n                RenderOneRoad(ms_aVisibleEntityPtrs[i]);"
        road_end = text.index("\n    }", r) + 6
        world_body = "\n                CEntity *pEntity = ms_aVisibleEntityPtrs[i];"
        body_start = text.index("continue;", w) + len("continue;")
        body_end = text.index("\n    }\n\n    float oldZShift", body_start)
    else:
        classifier = "if (IsRoad(pEntity))"
        road_end = text.index("\n\t}\n\tPOP_RENDERGROUP", r) + 3
        if key == "iii":
            road_body = "\n                t = (CTreadable*)ms_aVisibleEntityPtrs[i];" + text[
                text.index("if(IsRoad(t)){", r) + len("if(IsRoad(t)){"):text.rindex("\n\t\t}", r, road_end)]
        else:
            road_body = "\n                e = ms_aVisibleEntityPtrs[i];\n                RenderOneRoad(e);"
        world_body = "\n                e = ms_aVisibleEntityPtrs[i];"
        body_start = text.index("continue;", text.index("if(IsRoad(e))", w)) + len("continue;")
        body_end = text.index("\n\t}\n", body_start)
    if ("RenderOneRoad" not in text[r:road_end] or "RenderOneNonRoad" not in text[body_start:body_end]
            or "ms_aVisibleEntityPtrs[i]" not in text[w:body_start]):
        raise ValueError(f"{key}: render loops changed")
    build = """
        uint64_t roadMask[sizeof(rncBatches)/sizeof(*rncBatches)];
        for (int base=0; base < ms_nNoOfVisibleEntities; base+=RNC_SCENE_BLOCK) {
            uint64_t mask = 0;
            const int remaining = ms_nNoOfVisibleEntities - base;
            const int limit = remaining < RNC_SCENE_BLOCK ? remaining : RNC_SCENE_BLOCK;
            for (int k=0; k<limit; ++k) {
                CEntity* pEntity = ms_aVisibleEntityPtrs[base+k];
                CLASSIFY mask |= uint64_t(1) << k;
            }
            roadMask[base/RNC_SCENE_BLOCK] = mask;
        }
        RncSceneBuild(rncBatches, roadMask, ms_nNoOfVisibleEntities);""".replace("CLASSIFY", classifier)
    close = "\n            }\n        }\n    }"
    roads = "{" + build + "\n        rncPrepared = ms_nNoOfVisibleEntities;\n    }" + traversal(True, sa) + road_body + close
    world = ("if (rncPrepared != ms_nNoOfVisibleEntities) {" + build + "\n    }\n    rncPrepared = -1;"
             + traversal(False, sa) + world_body + text[body_start:body_end] + close)
    text = text[:r] + roads + text[road_end:w] + world + text[body_end+len("\n    }" if sa else "\n\t}"):]
    if b"\r\n" in raw:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("latin1"))
