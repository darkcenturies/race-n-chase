"""Expose spawn candidates to the campaign mod without runtime code patching."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]

def patch(files):
    for name in ('SpawnPolicyHost.h','SpawnPolicyHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    car='src/control/CarCtrl.cpp'
    files[car]=b'#include "SpawnPolicyHost.h"\n'+files[car]
    marker=b'\tint16 colliding;\n\tCWorld::FindObjectsKindaColliding(spawnPosition, 10.0f'
    if files[car].count(marker)!=1:raise ValueError('Pinned traffic candidate changed')
    files[car]=files[car].replace(marker,b'\tif(carClass==COPS && pWanted->GetWantedLevel()>=1 && Re3SuppressPoliceSpawn(spawnPosition.x,spawnPosition.y,spawnPosition.z,false))return;\n'+marker)
    road='src/control/RoadBlocks.cpp'
    files[road]=b'#include "SpawnPolicyHost.h"\n'+files[road]
    marker=b'\t\tCVector2D vecDistance = FindPlayerCoors() - mapObject->GetPosition();'
    if files[road].count(marker)!=1:raise ValueError('Pinned roadblock candidate changed')
    files[road]=files[road].replace(marker,b'\t\tconst auto& pos=mapObject->GetPosition();\n\t\tif(Re3SuppressPoliceSpawn(pos.x,pos.y,pos.z,true)){InOrOut[nRoadblockNode]=true;continue;}\n'+marker)
