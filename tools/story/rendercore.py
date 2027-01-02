"""Batch alpha submissions in native storage, sort at each draw/read boundary."""
from pathlib import Path
import re


_ADAPTER = """
#include "RenderCore.h"
namespace {
typedef CLink<CVisibilityPlugins::AlphaObjectInfo> RncAlphaLink;
static void* RncAlphaNext(void* p) { return static_cast<RncAlphaLink*>(p)->NEXT; }
static float RncAlphaDepth(void* p) { return static_cast<RncAlphaLink*>(p)->item.DEPTH; }
static void RncAlphaMove(void* p, void* prev) {
    RncAlphaLink* link = static_cast<RncAlphaLink*>(p);
    link->Remove();
    static_cast<RncAlphaLink*>(prev)->Insert(link);
}
static void RncOrderAlpha(CLinkList<CVisibilityPlugins::AlphaObjectInfo>& queue) {
    static const RncRenderOps ops = { RncAlphaNext, RncAlphaDepth, RncAlphaMove };
    RncRenderOrder(HEAD, TAIL, &ops);
}
}
"""


def patch(key: str, root: Path) -> None:
    # Counts guard against silently missing a producer or consumer on upgrades.
    producers = {"iii": 2, "vc": 5, "openlcs": 6, "sa": 8}[key]
    sa = key == "sa"
    adapter = (_ADAPTER.replace("NEXT", "GetNext()" if sa else "next")
               .replace("DEPTH", "dist" if sa else "sort")
               .replace("HEAD", "queue.GetFirst()" if sa else "&queue.head")
               .replace("TAIL", "queue.GetLast()" if sa else "&queue.tail"))
    files = ("Game/RwStuff/VisibilityPlugins.cpp", "Game/Core/Renderer.cpp") if sa else (
        "rw/VisibilityPlugins.cpp", "renderer/Renderer.cpp")
    changes = {}
    for index, file in enumerate(files):
        path = root / "src" / file
        text = path.read_bytes().decode("latin1")
        if '#include "RenderCore.h"' in text:
            continue
        newline = "\r\n" if "\r\n" in text else "\n"
        text = text.replace("\r\n", "\n")
        anchor = re.search(r'^#include "(?:\.\./RwStuff/)?VisibilityPlugins\.h"$', text, re.M)
        if not anchor:
            raise ValueError(f"{path}: missing visibility header")
        text = text[:anchor.end()] + adapter + text[anchor.end():]
        if not index:
            head = "queue.GetFirst()" if sa else "&queue.head"
            extra = """
#include "AlphaReserve.h"
static RncAlphaReserve<RncAlphaLink> rncAlphaReserve;
static RncAlphaLink* RncAlphaInsert(CLinkList<CVisibilityPlugins::AlphaObjectInfo>& queue,
                                   const CVisibilityPlugins::AlphaObjectInfo& item) {
    return rncAlphaReserve.insert(queue, HEAD, item);
}
""".replace("HEAD", head)
            text = text.replace(adapter, adapter + extra, 1)
            shutdown = "m_alphaList.Shutdown();"
            if text.count(shutdown) != 1:
                raise ValueError(f"{path}: unexpected alpha teardown")
            text = text.replace(shutdown, "rncAlphaReserve.release();\n    " + shutdown)
            text, count = re.subn(
                r"^([ \t]*[^/\n \t][^\n]*?)(m_alpha\w*List|list)\.InsertSorted\((item|info)\)",
                r"\1RncAlphaInsert(\2, \3)", text, flags=re.M)
            if count != producers:
                raise ValueError(f"{path}: unexpected alpha submissions ({count})")

        # A comma expression stays inside the original for initializer, even
        # when only one arm of a renderer branch consumes this list.
        if sa:
            start = (r"(pLists\[i\]->|list\.|CVisibilityPlugins::GetAlpha(?:Underwater)?List\(\)\.)"
                     r"(?:GetFirst\(\)->GetNext\(\)|GetLast\(\)->GetPrevious\(\))")
        else:
            start = (r"((?:CVisibilityPlugins::)?m_alpha\w*List\.|list\.)"
                     r"(?:head\.next|tail\.prev)")

        def order(match):
            queue = "*pLists[i]" if match[1].endswith("->") else match[1][:-1]
            return f"(RncOrderAlpha({queue}), {match[0]})"

        text, count = re.subn(start, order, text)
        if count != ((3 if sa else 4) if index else 2):
            raise ValueError(f"{path}: unexpected alpha reads ({count})")
        changes[path] = text.replace("\n", newline).encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
