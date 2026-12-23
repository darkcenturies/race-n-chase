"""Native material/reference operations; surface/atlas rules stay in .val."""
from tools.source_vehicle_pipelines import patch_vehicle_pipelines


def patch(files):
    for path in ('src/core/Game.cpp','src/modelinfo/VehicleModelInfo.cpp'):
        files[path]=patch_vehicle_pipelines(path.rsplit('/',1)[-1],files[path].decode('latin1')).encode('latin1')
