"""Integrate retained pickups and PS2-researched gang spawning into the world."""

def replace_once(source, old, new):
    if source.count(old)!=1:
        raise ValueError('Pinned world restoration site differs: '+old[:80])
    return source.replace(old,new)

def patch_world_restorations(name,source):
    if name=='Pickups.cpp':
        source='#include "WorldRestorations.h"\n'+source
        for signature in ('CPickups::Init(void)', 'CPickups::Load(uint8 *buf, uint32 size)', 'CPickups::Save(uint8 *buf, uint32 *size)'):
            hook='Gta2kWorldPickupsReset' if signature.endswith('Init(void)') else 'Gta2kWorldPickupsClear'
            source=replace_once(source,signature+'\n{',signature+'\n{\n\t'+hook+'();')
        source=replace_once(source,'CPickups::Update()\n{','CPickups::Update()\n{\n\tGta2kWorldPickupsUpdate();')
        marker='\t\t\t\t\t\tCPickups::bPickUpcamActivated = true;'
        source=replace_once(source,marker,marker+'\n\t\t\t\t\t\tGta2kWorldCameraCollected(m_pObject);')
        control='\t\t\tTheCamera.TakeControl(FindPlayerVehicle(), CCam::MODE_FIXED, JUMP_CUT, CAMCONTROL_SCRIPT);'
        source=replace_once(source,control,'\t\t\tGta2kWorldCameraOwnControl(true);\n'+control+'\n\t\t\tGta2kWorldCameraOwnControl(false);')
    elif name=='Camera.cpp':
        source='#include "WorldRestorations.h"\n'+source
        for signature in ('CCamera::TakeControl(CEntity *target, int16 mode, int16 typeOfSwitch, int32 controller)', 'CCamera::TakeControlNoEntity(const CVector &position, int16 typeOfSwitch, int32 controller)'):
            start=source.index(signature)
            end=source.index('\n}\n',start)
            body=source[start:end]
            body=replace_once(body,'\tif(doSwitch){','\tif(doSwitch){\n\t\tGta2kWorldCameraYield();')
            source=source[:start]+body+source[end:]
        for signature in ('CCamera::TakeControlWithSpline(int16 typeOfSwitch)', 'CCamera::Restore(void)', 'CCamera::RestoreWithJumpCut(void)'):
            source=replace_once(source,signature+'\n{',signature+'\n{\n\tGta2kWorldCameraYield();')
    elif name=='Game.cpp':
        source='#include "WorldRestorations.h"\n'+source
        source=replace_once(source,'bool CGame::ShutDown(void)\n{','bool CGame::ShutDown(void)\n{\n\tGta2kWorldPickupsReset();')
        source=replace_once(source,'void CGame::ShutDownForRestart(void)\n{','void CGame::ShutDownForRestart(void)\n{\n\tGta2kWorldPickupsReset();')
    elif name=='GenericGameStorage.cpp':
        source='#include "WorldRestorations.h"\n'+source
        source=replace_once(source,'\tWriteSaveDataBlock(CPools::SaveObjectPool);','\tGta2kWorldPickupsClear();\n\tWriteSaveDataBlock(CPools::SaveObjectPool);')
    elif name=='Population.cpp':
        source='#include "Gta2kSettings.h"\n'+source
        start=source.index('\t\t\t// What? How can this not be met?')
        end=source.index('\t\t\tif (!CPedPlacement::IsPositionClearForPed',start)
        # Preserve the PC circle when disabled; the PS2 path uses original path
        # endpoints. Move clearance after choosing the actual spawn position.
        circle=source[start:end]
        source=source[:start]+'''\t\t\tif (Gta2kGangFormations) {
                // PS2 algorithm, with the clearance-order repair researched by
                // SilentPatch. Last member retains the initial creation point.
                generatedCoors = gta2kGangStart;
                if(i + 1 < pedAmount) {
                    const float ratio=(CGeneral::GetRandomNumber() % 256)/256.f;
                    const CVector& first=ThePaths.m_pathNodes[node1].GetPosition();
                    const CVector& second=ThePaths.m_pathNodes[node2].GetPosition();
                    generatedCoors=second+(first-second)*ratio;
                    bool found=false;
                    const float ground=CWorld::FindGroundZFor3DCoord(generatedCoors.x,generatedCoors.y,generatedCoors.z+2.f,&found);
                    if(!found)break;
                    generatedCoors.z=Max(generatedCoors.z,ground+.7f);
                } else generatedCoors.z+=.7f;
            } else {
'''+circle+'\t\t\t}\n'+source[end:]
        source=replace_once(source,'\t\tfor (int i = 0; i < pedAmount; ++i) {','\t\tconst CVector gta2kGangStart=generatedCoors;\n\t\tfor (int i = 0; i < pedAmount; ++i) {')
        source=replace_once(source,'\t\t\tgeneratedCoors.z += 0.7f;','\t\t\tif(!Gta2kGangFormations)generatedCoors.z += 0.7f;')
        source=replace_once(source,'\t\t\tif (i + 1 < pedAmount) {','\t\t\tif (!Gta2kGangFormations && i + 1 < pedAmount) {')
        # FIX_BUGS already disables the unrelated frozen PED_UNKNOWN branch.
        # Keep existing group sizes, 50% spawn rejection, leaders and density caps.
    return source
