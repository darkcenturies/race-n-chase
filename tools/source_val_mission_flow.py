"""Pinned native SCM consumers; graph/checkpoint policy lives in campaign .val."""
from pathlib import Path,PurePosixPath
from tools.source_mission_flow import patch_mission_flow,schema_header
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    expected=schema_header(files['src/control/ScriptCommands.h'].decode(),files['src/control/ScriptDebug.cpp'].decode()).replace(b'#include "MissionFlowGraph.h"',b'#include "../source/MissionFlowGraph.h"')
    if (ROOT/'src/val/MissionFlowSchema.h').read_bytes()!=expected:
        raise ValueError('Mission-flow opcode metadata differs from the pinned native VM')
    for path,data in tuple(files.items()):
        if not path.startswith('src/') or PurePosixPath(path).name not in {'Script.cpp','Script6.cpp','Game.cpp','main.cpp'}:continue
        source=patch_mission_flow(PurePosixPath(path).name,data.decode('utf8')).replace('#include "MissionFlow.h"','#include "MissionFlowHost.h"').replace('Gta2kMissionFlow','Re3MissionFlow')
        files[path]=source.encode('utf8')
    for name in ('MissionFlowService.h','MissionFlowHost.h','MissionFlowHost.cpp'):files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
