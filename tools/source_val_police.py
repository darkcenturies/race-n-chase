"""Nearby vehicle facts for module-owned police radar artwork and policy."""
from pathlib import Path
from tools.source_ios_tutorials import patch_ios_tutorials
ROOT=Path(__file__).resolve().parents[1]


def patch(files):
    for name in ('PoliceService.h','PoliceHost.h','PoliceHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Radar.cpp'
    source=patch_ios_tutorials('Radar.cpp',files[path].decode('latin1'))
    source=source.replace('PoliceRadar.h','PoliceHost.h').replace('Gta2kPoliceRadarShutdown','Re3PoliceRadarRelease').replace('Gta2kDrawPoliceRadar','Re3PoliceRadarDraw')
    files[path]=source.encode('latin1')
