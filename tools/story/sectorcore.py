"""Replay projected rows without retaining sector contents across frames."""
from pathlib import Path


def adapt(text, hosted):
    method = "CWorldScan::ScanWorld(RwV2d" if hosted else "CRenderer::ScanSectorPoly(RwV2d"
    begin = text.index(method)
    end = text.index("\n}", begin)
    # The hosted function removes duplicate points in place. Preserve that
    # mutation on both paths and bypass caching for supplemental scans.
    start = text.index("    // find the convex hull", begin) if hosted else text.index("\n{", begin) + 2
    body = text[start:end]
    if hosted:
        guard, args = "NumExtraBlocks == 0", "Points, NumPoints"
        hit = "HitFunc(column, row.y);"
        anchor = "        for (C = tempLeftValue; C <= tempRightValue; C++)"
        values = "tempLeftValue, tempRightValue, i"
    else:
        guard, args = "true", "poly, numVertices"
        hit = "scanfunc(CWorld::GetSector(column, row.y)->m_lists);"
        anchor = "\t\t// scan one x-line"
        values = "xstart < 0 ? 0 : xstart, xend < NUMSECTORS_X ? xend : NUMSECTORS_X-1, y"
    if body.count(anchor) != 1:
        raise ValueError("Unexpected sector scan loop")
    probe = """
    static_assert(sizeof(RwV2d) == sizeof(float)*2, "Review projection layout");
    static RncSectorCache retained;
    RncSectorPlan plan;
    plan.points = plan.count = 0;
    if (GUARD && RncSectorBegin(&retained, &plan, INPUT)) {
        for (unsigned n=0; n<plan.count; ++n) {
            const RncSectorRow& row = plan.rows[n];
            for (int column=row.first; column<=row.last; ++column) {
                CALLBACK
            }
        }
        return;
    }
""".replace("GUARD", guard).replace("INPUT", args).replace("CALLBACK", hit)
    record = """        if (plan.points && ELIGIBLE) {
            if (plan.count == RNC_PLAN_ROWS) plan.points = 0;
            else { const RncSectorRow line = {VALUES}; plan.rows[plan.count++] = line; }
        }
""".replace("ELIGIBLE", "true" if hosted else "y >= 0").replace("VALUES", values)
    return ('#include "SceneCore.h"\n' + text[:start] + probe + body.replace(anchor, record + anchor)
            + "\n    RncSectorCommit(&retained, &plan);" + text[end:])


def patch(key: str, root: Path) -> None:
    hosted = key == "sa"
    path = root / "src" / ("Game/Renderer/worldscan.cpp" if hosted else "renderer/Renderer.cpp")
    data = path.read_bytes()
    text = data.decode("latin1").replace("\r\n", "\n")
    if "RncSectorBegin(" in text:
        return
    updated = adapt(text, hosted)
    if b"\r\n" in data:
        updated = updated.replace("\n", "\r\n")
    path.write_bytes(updated.encode("latin1"))
