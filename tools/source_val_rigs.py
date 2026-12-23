"""Copied character pose callbacks, native scoped hierarchy and draw ownership."""
from pathlib import PurePosixPath
from tools.patch_character_rigs import replace_once, replace_variants


def patch(files):
    for path, data in tuple(files.items()):
        name = PurePosixPath(path).name
        if name not in {'Ped.cpp','Automobile.cpp','PedFight.cpp','Weapon.cpp','CutsceneObject.cpp','RpAnimBlend.cpp'}:
            continue
        source='#include "GripHost.h"\n#include "SteeringHost.h"\n'+data.decode('latin1')
        if name=='Ped.cpp':
            source=replace_once(source,'\tRe3FirstPersonArmScope firstPersonArm(this);',
                '\tRe3SteeringPose steeringPose(this);\n\tRe3FirstPersonArmScope firstPersonArm(this);')
            source=replace_once(source,'\tnewMat.GetPosition() += Multiply3x3(newMat, seatPos);',
                '\tRe3SteeringSeat(this,seatPos);\n\tnewMat.GetPosition() += Multiply3x3(newMat, seatPos);')
            source=replace_variants(source,'\tif(IsClumpSkinned(GetClump())){\n\t\tUpdateRpHAnim();',
                '\tif(IsClumpSkinned(GetClump())){\n\t\tRe3CharacterPrepareGrips(GetClump(),m_wepModelID,bInVehicle,Re3CharacterDriveByGrip(this));\n\t\tUpdateRpHAnim();\n\t\tRe3CharacterFitWeapon(GetClump(),m_wepModelID,bInVehicle);',(1,8))
            source=replace_once(source,'\t\tRwFrame *frame = RpAtomicGetFrame(m_pWeaponModel);\n\t\t*RwFrameGetMatrix(frame) = *mat;',
                '\t\tRwFrame *frame = RpAtomicGetFrame(m_pWeaponModel);\n\t\tRe3CharacterWeaponAttachment(GetClump(),bInVehicle&&!Re3CharacterDriveByGrip(this)?-1:m_wepModelID,mat,RwFrameGetMatrix(frame));')
        elif name=='Automobile.cpp':
            source=replace_once(source,'\tif(!CVehicle::bWheelsOnlyCheat)\n\t\tCEntity::Render();',
                '\tif(!CVehicle::bWheelsOnlyCheat){\n\t\tCEntity::Render();\n\t\tRe3SteeringWheel(this);\n\t}')
        elif name=='PedFight.cpp':
            source=replace_variants(source,'\t\t\tTransformToNode(firePos, weaponAnimAssoc->animId == ANIM_STD_KICKGROUND ? PED_FOOTR : PED_HANDR);',
                '\t\t\tif(weaponAnimAssoc->animId!=ANIM_STD_KICKGROUND)Re3CharacterWeaponPoint(GetClump(),bInVehicle?-1:m_wepModelID,firePos);\n\t\t\tTransformToNode(firePos, weaponAnimAssoc->animId == ANIM_STD_KICKGROUND ? PED_FOOTR : PED_HANDR);',(1,4))
            source=replace_variants(source,'\t\t\tTransformToNode(firePos, PED_HANDR);',
                '\t\t\tRe3CharacterWeaponPoint(GetClump(),bInVehicle?-1:m_wepModelID,firePos);\n\t\t\tTransformToNode(firePos, PED_HANDR);',(1,4))
        elif name=='Weapon.cpp':
            for variable,indent in (('target','\t\t\t'),('trgt','\t\t\t\t')):
                site=indent+'shooterPed->TransformToNode('+variable+', PED_HANDR);'
                source=replace_variants(source,site,indent+'Re3CharacterWeaponPoint(shooterPed->GetClump(),shooterPed->bInVehicle?-1:shooterPed->m_wepModelID,'+variable+');\n'+site,(1,16))
        elif name=='CutsceneObject.cpp':
            source=replace_once(source,'CCutsceneObject::PreRender(void)\n{',
                'CCutsceneObject::PreRender(void)\n{\n\tRe3CharacterFitCutsceneWeapon(GetClump());')
        elif name=='RpAnimBlend.cpp':
            site='\tclumpData->ForAllFrames(FrameUpdateCallBackSkinned, &updateData);'
            source=replace_once(source,site,'\t{\n'+site+'\n\t\tRe3CharacterUpdateGrips(clump);\n\t}')
        files[path]=source.encode('latin1')
