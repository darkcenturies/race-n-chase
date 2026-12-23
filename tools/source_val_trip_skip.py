"""Trip policy is module-owned; travel executes after pads on the engine thread."""
from pathlib import Path
from tools.source_val_campaign import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    path='src/core/Game.cpp';s='#include "TripSkipHost.h"\n'+files[path].decode('utf8')
    s=one(s,'\tCPad::UpdatePads();','\tCPad::UpdatePads();\n    Re3TripSkipUpdate();')
    for site in ('bool CGame::ShutDown(void)\n{','void CGame::ShutDownForRestart(void)\n{'):s=one(s,site,site+'\n    Re3TripSkipReset();')
    files[path]=s.encode('utf8')
    path='src/renderer/Hud.cpp';s='#include "TripSkipHost.h"\n'+files[path].decode('utf8');s=one(s,'CHud::Draw()\n{','CHud::Draw()\n{\n    Re3TripSkipDraw();');files[path]=s.encode('utf8')
    for name in ('TripSkipService.h','TripSkipHost.h','TripSkipHost.cpp'):files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
