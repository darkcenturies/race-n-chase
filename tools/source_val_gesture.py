"""Native actor/animation primitives; campaign DLL owns gesture policy/state."""
from tools.source_player_insult import patch_player_insult


def patch(files):
    for path in ('src/core/Game.cpp','src/peds/Ped.cpp'):
        files[path]=patch_player_insult(path.rsplit('/',1)[-1],files[path].decode('latin1')).encode('latin1')
