"""Compose a bounded vehicle clip layer before the production animation loader."""
from tools.patch_character_rigs import replace_once


def patch_vehicle_poses(name, source):
    if name == 'Vehicle.h':
        marker='\tAnimationId GetDriverAnim(void) { return IsCar() && bLowVehicle ? ANIM_STD_CAR_SIT_LO : (IsBoat() && GetModelIndex() != MI_SPEEDER ? ANIM_STD_BOAT_DRIVE : ANIM_STD_CAR_SIT); }'
        source=replace_once(source,marker,marker+'\n\tAnimationId GetPassengerAnim(void) { return IsCar() ? (bLowVehicle ? ANIM_STD_CAR_SIT_P_LO : ANIM_STD_CAR_SIT_P) : GetDriverAnim(); }')
    if name == 'Script2.cpp':
        start=source.index('\tcase COMMAND_CREATE_CHAR_AS_PASSENGER:')
        end=source.index('\tcase COMMAND_SET_CHAR_OBJ_KILL_CHAR_ON_FOOT:',start)
        body=source[start:end]
        body=replace_once(body,'pVehicle->GetDriverAnim()','pVehicle->GetPassengerAnim()')
        body=replace_once(body,'pVehicle->bLowVehicle ? ANIM_STD_CAR_SIT_LO : ANIM_STD_CAR_SIT','pVehicle->GetPassengerAnim()')
        source=source[:start]+body+source[end:]
    if name == 'Ped.cpp':
        # The old loop repeatedly calls BlendAnimation while the association
        # is below full weight. BlendAnimation restarts a finished clip, so a
        # held reverse input can repeatedly replay the look-back movement.
        reverse='''						if ((TheCamera.Cams[TheCamera.ActiveCam].Mode != CCam::MODE_1STPERSON
							|| TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking != LOOKING_LEFT)
							&& (!lbAssoc || lbAssoc->blendAmount < 1.0f)) {
							CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_LOOKBEHIND, 4.0f);
						}'''
        source=replace_once(source,reverse,'''                        if (TheCamera.Cams[TheCamera.ActiveCam].Mode != CCam::MODE_1STPERSON ||
                            TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking != LOOKING_LEFT) {
                            if (!lbAssoc)
                                CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_LOOKBEHIND, 4.0f);
                            else if (lbAssoc->blendDelta < 0.0f)
                                lbAssoc->blendDelta = 4.0f * (1.0f - lbAssoc->blendAmount);
                        }''')
        start=source.index('void\nCPed::WarpPedIntoCar(CVehicle *car)')
        end=source.index('\n}\n',start)+3
        body=source[start:end]
        body=body.replace('car->GetDriverAnim()', '(car->pDriver == this ? car->GetDriverAnim() : car->GetPassengerAnim())')
        normal='\t\tif (car->bLowVehicle)\n\t\t\tm_pVehicleAnim = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_SIT_LO, 100.0f);\n\t\telse\n\t\t\tm_pVehicleAnim = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_SIT, 100.0f);'
        body=replace_once(body,normal,'\t\tm_pVehicleAnim = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD,\n\t\t\tcar->pDriver == this ? car->GetDriverAnim() : car->GetPassengerAnim(), 100.0f);')
        source=source[:start]+body+source[end:]
    if name == 'Population.h':
        source=replace_once(source,'AddPedInCar(CVehicle *car);','AddPedInCar(CVehicle *car, bool driver = true);')
    if name == 'Population.cpp':
        source=replace_once(source,'CPopulation::AddPedInCar(CVehicle* car)','CPopulation::AddPedInCar(CVehicle* car, bool driver)')
        start=source.index('CPopulation::AddPedInCar(CVehicle* car, bool driver)')
        end=source.index('void\nCPopulation::MoveCarsAndPedsOutOfAbandonedZones',start)
        body=source[start:end]
        body=replace_once(body,'car->GetDriverAnim()', '(driver ? car->GetDriverAnim() : car->GetPassengerAnim())')
        body=replace_once(body,'ASSOCGRP_STD, ANIM_STD_CAR_SIT, 100.0f','ASSOCGRP_STD, driver ? car->GetDriverAnim() : car->GetPassengerAnim(), 100.0f')
        source=source[:start]+body+source[end:]
    if name == 'Vehicle.cpp':
        source=replace_once(source,'pPassengers[n] = CPopulation::AddPedInCar(this);','pPassengers[n] = CPopulation::AddPedInCar(this, false);')
    if name == 'AnimManager.h':
        source = replace_once(source, 'static void LoadAnimFile(int fd, bool compress);',
            'static void LoadAnimFile(int fd, bool compress);\n'
            '\tstatic void LoadAnimFile(int fd, bool compress, const unsigned char* bytes, size_t count);')
    if name == 'AnimManager.cpp':
        source = '#include "VehiclePoseLayers.h"\n' + source
        source = replace_once(source, '\tLoadAnimFile(fd, true);',
            '\tconst auto merged = Gta2kVehiclePoseAnimations(fd);\n'
            '\tLoadAnimFile(fd, true, merged.empty() ? nullptr : merged.data(), merged.size());')
        start = source.index('void\nCAnimManager::LoadAnimFile(int fd, bool compress)')
        end = source.index('void\nCAnimManager::RemoveLastAnimFile', start)
        original = source[start:end]
        body = original.replace('CAnimManager::LoadAnimFile(int fd, bool compress)',
            'CAnimManager::LoadAnimFile(int fd, bool compress, const unsigned char* bytes, size_t count)')
        body = body.replace('{\n', '{\n\tgta2k_animation::Input input(bytes, count);\n'
            '\tauto read = [&](const char* buffer, size_t size) { return input.IsMemory() ? input.Read(buffer, size) : CFileMgr::Read(fd, buffer, size); };\n'
            '\tauto seek = [&](int offset, int whence) { return input.IsMemory() ? input.Seek(offset, whence) : CFileMgr::Seek(fd, offset, whence); };\n', 1)
        body = body.replace('CFileMgr::Read(fd, ', 'read(').replace('CFileMgr::Seek(fd, ', 'seek(')
        # The fallback lambdas must continue to call the real native file reader.
        body = body.replace(': read(buffer, size);', ': CFileMgr::Read(fd, buffer, size);')
        body = body.replace(': seek(offset, whence);', ': CFileMgr::Seek(fd, offset, whence);')
        wrapper = 'void\nCAnimManager::LoadAnimFile(int fd, bool compress)\n{\n\tLoadAnimFile(fd, compress, nullptr, 0);\n}\n\n'
        source = source[:start] + wrapper + body + source[end:]
    return source
