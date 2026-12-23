"""Connect the pinned Extended camera to optional .val camera effects."""
def one(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Pinned first-person module hook differs: ' + old[:70])
    return text.replace(old, new)


def patch(files):
    name = 'src/core/Cam.cpp'
    text = files[name].decode('latin1')
    start = text.index('CCam::Process_Real_1st_Person(')
    end = text.index('void CCam::LimitAngleBetaRelativelyTwoAngles', start)
    body = text[start:end]
    body = one(body, '\tif(ResetStatics){', '\tif(ResetStatics){\n\t\tre3mod::FirstPersonReset();')
    body = one(body, '\tAlpha += AlphaOffset;', '\tAlpha += AlphaOffset + re3mod::FirstPersonStep(CTimer::GetTimeStep()/50.f);')
    body = one(body, '\tSource = HeadPos;\n\tSource += 0.12f * TheCamera.GetUp();',
               '\tSource = HeadPos;\n\tSource += 0.12f * TheCamera.GetUp();\n\tRe3FirstPersonOffset(ped,vehicle,Source);')
    body = one(body, '\t\tGetVectorsReadyForRW();\n\n\t\tfloat waterLevel;', '''\t\tGetVectorsReadyForRW();
        const bool cinematicAction=!ped->DyingOrDead() && !CCutsceneMgr::IsCutsceneProcessing() &&
#ifdef EX_PHOTO_MODE
            !CPhotoMode::IsPhotoModeEnabled() &&
#endif
            (!ped->IsPedInControl() || CPad::GetPad(0)->ArePlayerControlsDisabled());
        Re3FirstPersonCinematic(ped,cinematicAction,Front,Up,CTimer::GetTimeStep()/50.f);

\t\tfloat waterLevel;''')
    files[name] = ('#include "common.h"\n#include "FirstPersonClient.h"\n#include "FirstPersonHost.h"\n#include "CutsceneMgr.h"\n#ifdef EX_PHOTO_MODE\n#include "PhotoMode.h"\n#endif\n' + text[:start] + body + text[end:]).encode('latin1')
    name = 'src/weapons/Weapon.cpp'
    text = files[name].decode('latin1')
    shot = '''
#ifdef EX_FIRST_PERSON
    if (TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON) {
        float kick=0.f;
        switch(m_eWeaponType){
        case WEAPONTYPE_COLT45:kick=.012f;break;
        case WEAPONTYPE_UZI:kick=.006f;break;
        case WEAPONTYPE_SHOTGUN:kick=.035f;break;
        case WEAPONTYPE_AK47:case WEAPONTYPE_M16:kick=.009f;break;
        default:break;
        }
        re3mod::FirstPersonShot(kick);
    }
#endif
'''
    text = one(text, '\t\tif (fired)\n\t\t{\n\t\t\tbool isPlayer = false;',
               '\t\tif (fired)\n\t\t{\n            if(shooter==FindPlayerPed()){' + shot + '\n            }\n\t\t\tbool isPlayer = false;')
    text = one(text, '\tif ( FireInstantHitFromCar(shooter, left) )\n\t{\n\t\tDMAudio.PlayOneShot',
               '\tif ( FireInstantHitFromCar(shooter, left) )\n\t{\n        if(shooter==FindPlayerVehicle()){' + shot + '\n        }\n\t\tDMAudio.PlayOneShot')
    files[name] = ('#include "FirstPersonClient.h"\n' + text).encode('latin1')
    patch_integration(files)


def patch_integration(files):
    """Native object access and UI adapters; optional policy stays in .val."""
    name='src/core/Cam.cpp';text=files[name].decode('latin1')
    text=one(text,'\tCPlayerPed* ped;\n\tCVehicle* vehicle = nullptr;\n\tif (CamTargetEntity->IsPed()) {',
        '\tCPlayerPed* ped;\n\tCVehicle* vehicle = nullptr;\n\tif(!CamTargetEntity || (!CamTargetEntity->IsPed() && !CamTargetEntity->IsVehicle()))return;\n\tif (CamTargetEntity->IsPed()) {')
    text=one(text,'\tif (!ped && !vehicle)\n\t\treturn;','\tif (!ped || !ped->GetClump())\n\t\treturn;')
    for method,next_method in (('CCam::LookLeft(void)','CCam::LookRight(void)'),('CCam::LookRight(void)','CCam::Process_1stPerson')):
        start=text.index(method);end=text.index(next_method,start);body=text[start:end]
        first=body.index('#ifdef EX_FIRST_PERSON // Driveby');before,drive=body[:first],body[first:]
        drive=one(drive,'\t\tGetVectorsReadyForRW();','\t\tGetVectorsReadyForRW();\n\t\tRe3FirstPersonDriveByCamera(static_cast<CVehicle*>(CamTargetEntity),LookingRight,Source,Front);\n\t\tRe3FirstPersonSideRecoil(Front,Up);')
        text=text[:start]+before+drive+text[end:]
    files[name]=('#include "FirstPersonRender.h"\n'+text).encode('latin1')
    name='src/core/Camera.cpp';text=files[name].decode('latin1')
    text=one(text,'#ifdef EX_FIRST_PERSON // CamControl end',
        'const bool cameraChanged=ReqMode!=Cams[ActiveCam].Mode || pTargetEntity!=Cams[ActiveCam].CamTargetEntity;\n#ifdef EX_FIRST_PERSON // CamControl end')
    text=one(text,'\t\t\t\tCams[ActiveCam].Mode = ReqMode;\n\t\t\t\tm_bJust_Switched = true;',
        '\t\t\t\tCams[ActiveCam].Mode = ReqMode;\n\t\t\t\tif(ReqMode!=CCam::MODE_REAL_1ST_PERSON || cameraChanged)m_bJust_Switched=true;')
    files[name]=text.encode('latin1')
    name='src/peds/Ped.cpp';text=files[name].decode('latin1')
    start=text.index("#ifdef EX_FIRST_PERSON // Removing the player's head during the first-person view")
    end=text.index('#ifdef EX_CHEATS // BIGHEADS',start)
    old=text[start:end]
    # Retain Extended's own behavior when the improvement module is absent.
    old=one(old,'\tif (IsPlayer()) {','\tif (!re3mod::FirstPerson() && IsPlayer()) {')
    text=text[:start]+old+text[end:]
    start=text.index('CPed::Render(void)');end=text.index('CPed::CheckAroundForPossibleCollisions',start)
    body=text[start:end]
    body=one(body,'\tCEntity::Render();','\tRe3FirstPersonArmScope firstPersonArm(this);\n\tRe3FirstPersonHeadScope firstPersonHead(this);\n\tCEntity::Render();')
    body=one(body,'\t\tif (!bRenderPedInCar)\n\t\t\treturn;',
        '\t\tif (!bRenderPedInCar && !(re3mod::FirstPerson() && IsPlayer() && m_pMyVehicle && m_pMyVehicle->pDriver==this && TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON))\n\t\t\treturn;')
    files[name]=('#include "FirstPersonClient.h"\n#include "FirstPersonRender.h"\n'+text[:start]+body+text[end:]).encode('latin1')
    name='src/vehicles/Automobile.cpp';text=files[name].decode('latin1')
    text=one(text,'\tif (lookingLeft || lookingRight)\n\t\tpDriver->AddWeaponModel(weapon->GetInfo()->m_nModelId);\n\telse\n\t\tpDriver->RemoveWeaponModel(weapon->GetInfo()->m_nModelId);',
        '\tif(lookingLeft || lookingRight){\n\t\tif(pDriver->m_wepModelID!=weapon->GetInfo()->m_nModelId)pDriver->AddWeaponModel(weapon->GetInfo()->m_nModelId);\n\t}else if(pDriver->m_wepModelID!=-1)pDriver->RemoveWeaponModel(weapon->GetInfo()->m_nModelId);')
    text=one(text,'pDriver->m_pMyVehicle->pPassengers[0] == nil || TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_1STPERSON)',
        'pDriver->m_pMyVehicle->pPassengers[0] == nil || TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_1STPERSON\n#ifdef EX_FIRST_PERSON\n || (re3mod::FirstPerson() && TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON)\n#endif\n)')
    files[name]=('#include "FirstPersonClient.h"\n'+text).encode('latin1')
    name='src/weapons/Weapon.cpp';text=files[name].decode('latin1')
    marker='\t\ttarget -= 0.3f * shooter->GetForward();\n\t}\n'
    text=one(text,marker,marker+'''
    CVector posedMuzzle;
    if(Re3FirstPersonDriveByMuzzle(shooter->pDriver,info->m_vecFireOffset,posedMuzzle)){
        posedMuzzle+=CTimer::GetTimeStep()*shooter->m_vecMoveSpeed;
        target+=posedMuzzle-source;source=posedMuzzle;
    }
''')
    files[name]=('#include "FirstPersonRender.h"\n'+text).encode('latin1')
    name='src/renderer/Renderer.cpp';text=files[name].decode('latin1')
    start=text.index('CRenderer::RenderOneNonRoad(');end=text.index('CRenderer::RenderFirstPersonVehicle(',start)
    body=text[start:end]
    old='\tif(e->IsVehicle())\n\t\tCVisibilityPlugins::InitAlphaAtomicList();'
    body=one(body,old,old+'\n    Re3FirstPersonMaterialScope firstPersonMaterials(e);')
    files[name]=('#include "FirstPersonRender.h"\n'+text[:start]+body+text[end:]).encode('latin1')
    name='src/core/Frontend.cpp';text=files[name].decode('latin1')
    text=one(text,'CMenuManager::Draw()\n{','CMenuManager::Draw()\n{\n    Re3FirstPersonMenuSync();')
    files[name]=('#include "FirstPersonHost.h"\n'+text).encode('latin1')
    name='src/core/MenuScreensCustom.cpp';text=files[name].decode('latin1')
    old='\t\tMENUACTION_AUTOCENTER_IN_VEHICLE_FP, "FEC_ACV", { nil, SAVESLOT_NONE, MENUPAGE_CONTROLLER_SETTINGS },'
    text=one(text,old,old+'''
        MENUACTION_CFO_SELECT,"FM_FPR",{new CCFOSelect(&Re3FirstPersonRecoilEnabled,nil,nil,off_on,2,false,Re3FirstPersonMenuChanged)},
        MENUACTION_CFO_SELECT,"FM_FPC",{new CCFOSelect(&Re3FirstPersonCinematicEnabled,nil,nil,off_on,2,false,Re3FirstPersonMenuChanged)},
        MENUACTION_CFO_SLIDER,"FM_FPX",{new CCFOSlider(&Re3FirstPersonOffsetX,nil,nil,-.3f,.3f,Re3FirstPersonOffsetChanged)},
        MENUACTION_CFO_SLIDER,"FM_FPY",{new CCFOSlider(&Re3FirstPersonOffsetY,nil,nil,-.3f,.3f,Re3FirstPersonOffsetChanged)},
        MENUACTION_CFO_SLIDER,"FM_FPZ",{new CCFOSlider(&Re3FirstPersonOffsetZ,nil,nil,-.3f,.3f,Re3FirstPersonOffsetChanged)},''')
    files[name]=('#include "FirstPersonHost.h"\n'+text).encode('latin1')
    name='src/text/Text.cpp';text=files[name].decode('latin1')
    text=one(text,'\tsprintf(errstr, "%s missing", key);',
        '\tif(const auto* api=re3mod::FirstPerson())if(const auto* label=api->text(api->user,key))return const_cast<wchar*>(label);\n\tsprintf(errstr, "%s missing", key);')
    files[name]=('#include "FirstPersonClient.h"\n'+text).encode('latin1')
