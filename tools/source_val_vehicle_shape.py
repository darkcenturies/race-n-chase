"""Native geometry ownership and copied collision/deformation capability."""
from pathlib import PurePosixPath
from tools.source_vehicle_deform import patch_vehicle_deform, once


def patch(files):
    for path, data in tuple(files.items()):
        name = PurePosixPath(path).name
        if name not in {'Physical.cpp', 'Automobile.cpp', 'Entity.cpp', 'Game.cpp'}:
            continue
        source = data.decode('latin1')
        if name == 'Game.cpp':
            source = '#include "VehicleShapeHost.h"\n' + source
            source = once(source, 'bool CGame::ShutDown(void)\n{',
                          'bool CGame::ShutDown(void)\n{\n    Re3VehicleShapeShutdown();')
        else:
            source = patch_vehicle_deform(name, source)
            source = source.replace('#include "VehicleDeform.h"', '#include "VehicleShapeHost.h"')
            source = source.replace('#include "VehicleCollisionDamage.h"\n', '')
            source = source.replace('Gta2kVehicleDeformContact', 'Re3VehicleShapeContact')
            source = source.replace('Gta2kVehicleDeformApply', 'Re3VehicleShapeApply')
            source = source.replace('Gta2kVehicleDeformReset', 'Re3VehicleShapeReset')
            source = source.replace('gta2k::CollisionDetachesWheel', 'Re3VehicleWheelDetaches')
        files[path] = source.encode('latin1')
