"""Bind the original pickup/camera primitives to required campaign policy."""
from pathlib import PurePosixPath
from tools.source_world_restorations import patch_world_restorations


def patch(files):
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        # Game shutdown is already dispatched by ModHost before native pools
        # are destroyed. Population/gang policy is a separate migration group.
        if name in ('Pickups.cpp','Camera.cpp','GenericGameStorage.cpp'):
            files[path]=patch_world_restorations(name,data.decode('latin1')).encode('latin1')
