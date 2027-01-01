"""Bind the base chapter's post-physics snapshot in the disposable source."""
from pathlib import Path


def patch(key, root):
    if key in {"vc", "openlcs", "sa"}:
        # These sources already publish RncWorldStep via NativeStory.
        return
    if key != "iii":
        raise ValueError(f"Unknown chapter {key}")
    win = Path(root) / "src/skel/win/win.cpp"
    code = win.read_bytes()
    if b'RncModStop();' not in code:
        shutdown = b'RsEventHandler(rsTERMINATE, nil);'
        if code.count(shutdown) != 2:
            raise ValueError("Unexpected shutdown path")
        win.write_bytes(b'extern "C" void RncModStop();\n' + code.replace(shutdown, b'RncModStop(); ' + shutdown))
    path = Path(root) / "src/core/Game.cpp"
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if '#include "WorldStep.inc"' in text:
        if "#define RncWorldStep RncChapterModStep" in text:
            return
        raise ValueError("Unexpected existing world binding")
    include = '#include "Script.h"'
    world = 'CWorld::Process();'
    if (text.count(include) != 1 or text.count(world) != 1 or
            not text.index("struct FrameBindings") < text.index(world) < text.index("RncSimulate(&ops")):
        raise ValueError("Expected a single shared world update after loop.patch")
    text = text.replace(include, include + '\n#include "PlayerInfo.h"\n#include "Vehicle.h"')
    text = text.replace(world, world + """
#define RncWorldListening RncChapterModListening
#define RncWorldStep RncChapterModStep
#include "WorldStep.inc"
#undef RncWorldStep
#undef RncWorldListening""")
    if b"\r\n" in raw:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("latin1"))
