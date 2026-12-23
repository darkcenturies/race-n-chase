"""Bind native descriptor/association primitives to required occupant policy."""
from pathlib import PurePosixPath
from tools.source_vehicle_poses import patch_vehicle_poses
from tools.source_graphics_tweaks import one
from tools.source_models import patch_blend_storage


def patch(files):
    # AnimationId has platform/configuration-dependent members. Native bridge
    # headers may include it before common.h; it must establish its own config
    # or translation units silently disagree about every ID after those members.
    path='src/animation/AnimationId.h'
    files[path]=one(files[path].decode('latin1'),'#pragma once',
                   '#pragma once\n#include "config.h"').encode('latin1')
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name not in {'RpAnimBlend.h','RpAnimBlend.cpp','Vehicle.h','Script2.cpp','Ped.cpp','Population.h','Population.cpp','Vehicle.cpp','AnimManager.h','AnimManager.cpp'}:continue
        source=patch_blend_storage(name,patch_vehicle_poses(name,data.decode('latin1')))
        if name=='Vehicle.h':
            source='#include "AnimationHost.h"\n'+source
            source=one(source,'AnimationId GetPassengerAnim(void) { return IsCar() ? (bLowVehicle ? ANIM_STD_CAR_SIT_P_LO : ANIM_STD_CAR_SIT_P) : GetDriverAnim(); }',
                       'AnimationId GetPassengerAnim(void) { return AnimationId(Re3PassengerAnimation(this)); }')
        elif name=='Ped.cpp':
            source='#include "AnimationHost.h"\n#include "AnimationService.h"\n'+source
            old='''                        if (TheCamera.Cams[TheCamera.ActiveCam].Mode != CCam::MODE_1STPERSON ||
                            TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking != LOOKING_LEFT) {
                            if (!lbAssoc)
                                CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_CAR_LOOKBEHIND, 4.0f);
                            else if (lbAssoc->blendDelta < 0.0f)
                                lbAssoc->blendDelta = 4.0f * (1.0f - lbAssoc->blendAmount);
                        }'''
            new='''                        float resumeDelta=0;
                        const auto lookBack=Re3VehicleLookBack(TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_1STPERSON,
                            TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking==LOOKING_LEFT,lbAssoc!=nil,
                            lbAssoc?lbAssoc->blendAmount:0,lbAssoc?lbAssoc->blendDelta:0,&resumeDelta);
                        if(lookBack==RE3_LOOK_BACK_BEGIN)CAnimManager::BlendAnimation(GetClump(),ASSOCGRP_STD,ANIM_STD_CAR_LOOKBEHIND,resumeDelta);
                        else if(lookBack==RE3_LOOK_BACK_RESUME && lbAssoc)lbAssoc->blendDelta=resumeDelta;'''
            source=one(source,old,new)
        files[path]=source.encode('latin1')
