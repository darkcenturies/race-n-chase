"""Connect the existing FPS correction sites to required campaign timing policy."""
from pathlib import PurePosixPath
from tools.source_frame_rate import patch_source_frame_rate
from tools.patch_frame_rate import PATCHES
from tools.source_fps_details import NAMES

def patch(files):
    visited=set()
    for path,data in list(files.items()):
        if not path.startswith('src/'):continue
        name=PurePosixPath(path).name
        if name not in PATCHES and name not in NAMES:continue
        files[path]=patch_source_frame_rate(name,data.decode('latin1')).encode('latin1');visited.add(name)
    if visited!=set(PATCHES)|NAMES:raise ValueError('Incomplete FPS host adapter coverage')
