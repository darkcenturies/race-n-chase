"""Performer lifecycle/pose hooks for the campaign's copied-fact service."""
from pathlib import PurePosixPath
from tools.source_buskers import patch_buskers


def patch(files):
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name not in {'Pickups.cpp','Pools.cpp','Game.cpp','Ped.cpp'}:
            continue
        source=patch_buskers(name,data.decode('latin1'))
        for old,new in {'Buskers.h':'BuskerHost.h','Gta2kBuskersUpdate':'Re3BuskersUpdate',
                        'Gta2kBuskersClear':'Re3BuskersClear','Gta2kBuskersPause':'Re3BuskersPause',
                        'Gta2kBuskersReset':'Re3BuskersReset','Gta2kBuskerPose':'Re3BuskerPose'}.items():
            source=source.replace(old,new)
        files[path]=source.encode('latin1')
