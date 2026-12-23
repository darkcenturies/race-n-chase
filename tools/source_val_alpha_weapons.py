"""Bind the alpha arsenal to the pinned native weapon consumers."""
from pathlib import Path
from tools.source_val_campaign import one
from tools.mine_grip import native_header

ROOT = Path(__file__).resolve().parents[1]
MELEE = ('WEAPONTYPE_GOLFCLUB', 'WEAPONTYPE_CROWBAR', 'WEAPONTYPE_NIGHTSTICK')
LEGACY_PISTOLS = ('WEAPONTYPE_MAGNUM',)
PISTOLS = (*LEGACY_PISTOLS, 'WEAPONTYPE_SILENCEDPISTOL')
UZI = 'WEAPONTYPE_SILENCEDUZI'
MINIGUN = 'WEAPONTYPE_MINIGUN'
# Slots 25 and 26 and model IDs 5582/5583 are reserved for older saves.
CUSTOM = (*MELEE[:2], None, None, PISTOLS[0], PISTOLS[1], UZI, MINIGUN, 'WEAPONTYPE_TIMEBOMB', MELEE[2])

# Keep the native IDs stable. The fallback names come from the active III ped
# dictionary so an older or partial data installation can still start.
VC_ANIMATIONS = {
    'PYTHON_FIRE': ('vc_python_fire', 'weapon_hgun_body', True),
    'PYTHON_CFIRE': ('vc_python_cfire', 'rblock_cshoot', True),
    'PYTHON_RELOAD': ('vc_python_reload', 'weapon_hgun_rload', True),
    'MINIGUN_FIRE': ('vc_minigun_fire', 'weapon_pump', False),
    'MINE_HOLD': ('vc_mine_hold', 'idle_stance', False),
    'MINE_WINDUP': ('vc_mine_windup', 'weapon_start_throw', False),
    'MINE_THROW': ('vc_mine_throw', 'weapon_throw', False),
    'MINE_UNDER': ('vc_mine_under', 'weapon_throwu', False),
}


def labels(names, indent):
    return ''.join(indent+'case '+name+':\n' for name in names)


def patch(files):
    files['src/extras/MineGrip.h'] = native_header().encode('utf8')
    def edit(path, fn):
        key = 'src/'+path
        files[key] = fn(files[key].decode('utf8')).encode('utf8')

    def replace(path, old, new):
        edit(path, lambda s: one(s, old, new))

    def include(path):
        edit(path, lambda s: '#include "AlphaWeaponHost.h"\n'+s)

    ids = ''.join(f'\tANIM_STD_{key},\n' for key in VC_ANIMATIONS)
    names = ''.join(f'\t"{name}",\n' for name, _, _ in VC_ANIMATIONS.values())
    flags = {'MINE_HOLD': 'ASSOC_REPEAT | ASSOC_PARTIAL'}
    descriptions = ''.join(
        f'\t{{ ANIM_STD_{key}, ' +
        flags.get(key, 'ASSOC_FADEOUTWHENDONE | ASSOC_PARTIAL' + (' | ASSOC_NOWALK' if stop else '')) +
        ' },\n' for key, (_, _, stop) in VC_ANIMATIONS.items()
    )
    replace('animation/AnimationId.h', '\tANIM_STD_NUM\n', ids+'\n\tANIM_STD_NUM\n')
    replace('animation/AnimManager.cpp', '\t"PHONE_talk",\n};', '\t"PHONE_talk",\n'+names+'};')
    phone = '\t{ ANIM_STD_PHONE_TALK, ASSOC_REPEAT | ASSOC_DELETEFADEDOUT | ASSOC_PARTIAL },\n'
    replace('animation/AnimManager.cpp', phone, phone+descriptions)
    replace('animation/AnimManager.cpp', '\tconst auto merged = Gta2kVehiclePoseAnimations(fd);',
            '\tconst auto merged = Gta2kWeaponPoseAnimations(fd, Gta2kVehiclePoseAnimations(fd));')
    replace('core/config.h', 'NUMANIMATIONS = 250,', 'NUMANIMATIONS = 250 + '+str(len(VC_ANIMATIONS))+',')
    fallback = ''.join(f'    {{ "{name}", "{original}" }},\n' for name, original, _ in VC_ANIMATIONS.values())
    replace('extras/AnimationHost.cpp', '    // WEAPON_ANIMATION_ALIASES\n', fallback)

    edit('weapons/WeaponInfo.cpp', lambda s: '#include "VehiclePoseLayers.h"\n'+s)
    rows = {
        'MAGNUM': ('PYTHON_FIRE', 'PYTHON_CFIRE', 10, 31, 14, 16),
        'MINIGUN': ('MINIGUN_FIRE', 'NUM', 11, 13, 11, 0),
        'TIMEBOMB': ('MINE_WINDUP', 'MINE_THROW', 0, 99, 99, 10),
    }
    imported = '        if (Gta2kHasWeaponPoseAnimations()) {\n            switch (weaponType) {\n'
    for key, (primary, secondary, start, end, fire, alternate) in rows.items():
        imported += f'            case WEAPONTYPE_{key}:\n'
        if key == 'MAGNUM':
            # Aim with the torso to keep the support hand on the grip.
            imported += '                info.m_Flags &= ~WEAPONFLAG_CANAIM_WITHARM;\n'
        imported += (f'                info.m_AnimToPlay = ANIM_STD_{primary};\n'
                     f'                info.m_Anim2ToPlay = ANIM_STD_{secondary};\n'
                     f'                info.m_fAnimLoopStart = {start} / 30.f;\n'
                     f'                info.m_fAnimLoopEnd = {end} / 30.f;\n'
                     f'                info.m_fAnimFrameFire = {fire} / 30.f;\n'
                     f'                info.m_fAnim2FrameFire = {alternate} / 30.f;\n'
                     '                break;\n')
    imported += '            default: break;\n            }\n        }\n'
    flag_assignment = '\t\taWeaponInfo[weaponType].m_Flags = flags;\n'
    replace('weapons/WeaponInfo.cpp', flag_assignment,
            flag_assignment + '        auto& info = aWeaponInfo[weaponType];\n' + imported)

    # Keep exclusive use of the alternate pistol/Uzi clips for crouched fire.
    replace('peds/PedFight.cpp',
            '\t\t\t\tanimAssoc = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_RBLOCK_SHOOT, 4.0f);',
            '\t\t\t\tconst auto crouch = Re3ViceCityGunCrouch(curWeapon->m_Anim2ToPlay);\n'
            '\t\t\t\tanimAssoc = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, crouch, 4.0f);')
    replace('peds/PedFight.cpp',
            '\t\t\t\t\t\tweaponAnimAssoc = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, ourWeapon->m_AnimToPlay, 8.0f);',
            '\t\t\t\t\t\tconst auto fire = vcCrouch ? ourWeapon->m_Anim2ToPlay : ourWeapon->m_AnimToPlay;\n'
            '\t\t\t\t\t\tweaponAnimAssoc = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, fire, 8.0f);')
    current_anim = '\tweaponAnim = ourWeapon->m_AnimToPlay;\n'
    replace('peds/PedFight.cpp', current_anim,
            current_anim +
            '\tconst bool vcCrouch = bCrouchWhenShooting &&\n'
            '\t    Re3ViceCityGunCrouch(ourWeapon->m_Anim2ToPlay) == ourWeapon->m_Anim2ToPlay;\n')
    replace('peds/PedFight.cpp', '\tif (weaponAnim == ANIM_STD_WEAPON_HGUN_BODY)\n',
            '\treloadAnim = Re3ViceCityGunReload(ourWeapon->m_AnimToPlay);\n'
            '\tif (weaponAnim == ANIM_STD_WEAPON_HGUN_BODY)\n')
    replace('peds/PedFight.cpp',
            '\t\t// Long throw granade, molotov\n\t\tif (!weaponAnimAssoc && ourWeapon->IsFlagSet(WEAPONFLAG_THROW)) {\n'
            '\t\t\tweaponAnimAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_STD_THROW_UNDER);',
            '\t\tif (!weaponAnimAssoc && ourWeapon->IsFlagSet(WEAPONFLAG_THROW)) {\n'
            '\t\t\tconst auto under = ourWeapon->m_AnimToPlay == ANIM_STD_MINE_WINDUP ? ANIM_STD_MINE_UNDER : ANIM_STD_THROW_UNDER;\n'
            '\t\t\tweaponAnimAssoc = RpAnimBlendClumpGetAssociation(GetClump(), under);')
    replace('peds/PedFight.cpp',
            '\t\t\tweaponAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_STD_THROW_UNDER);',
            '\t\t\tweaponAssoc = RpAnimBlendClumpGetAssociation(GetClump(), weapon->m_AnimToPlay == ANIM_STD_MINE_WINDUP ?\n'
            '\t\t\t    ANIM_STD_MINE_UNDER : ANIM_STD_THROW_UNDER);')
    replace('peds/PedFight.cpp', '\t\t\tcase ANIM_STD_START_THROW:',
            '\t\t\tcase ANIM_STD_MINE_WINDUP:\n\t\t\tcase ANIM_STD_START_THROW:')
    replace('peds/PedFight.cpp', '\t\t\tcase ANIM_STD_MINE_WINDUP:\n\t\t\tcase ANIM_STD_START_THROW:',
            '\t\t\tcase ANIM_STD_MINE_WINDUP:\n'
            '\t\t\t\tif (ped->GetWeapon()->m_eWeaponType != WEAPONTYPE_TIMEBOMB ||\n'
            '\t\t\t\t    ped->m_nPedState != PED_ATTACK || attackAssoc->currentTime < attackAssoc->hierarchy->totalLength)\n'
            '\t\t\t\t\tbreak;\n'
            '\t\t\t\t[[fallthrough]];\n'
            '\t\t\tcase ANIM_STD_START_THROW:')
    for source, mine in (('ANIM_STD_THROW_UNDER', 'ANIM_STD_MINE_UNDER'), ('ANIM_STD_WEAPON_THROW', 'ANIM_STD_MINE_THROW')):
        replace('peds/PedFight.cpp', 'newAnim = CAnimManager::AddAnimation(ped->GetClump(), ASSOCGRP_STD, '+source+');',
                'newAnim = CAnimManager::AddAnimation(ped->GetClump(), ASSOCGRP_STD,\n'
                '\t\t\t\t\t    attackAssoc->animId == ANIM_STD_MINE_WINDUP ? '+mine+' : '+source+');')
    replace('peds/PedFight.cpp', '\t\t\tcase ANIM_STD_WEAPON_THROW:\n\t\t\tcase ANIM_STD_THROW_UNDER:',
            '\t\t\tcase ANIM_STD_MINE_THROW:\n\t\t\tcase ANIM_STD_MINE_UNDER:\n'
            '\t\t\tcase ANIM_STD_WEAPON_THROW:\n\t\t\tcase ANIM_STD_THROW_UNDER:')
    replace('peds/PedFight.cpp', '\tanimStart = ourWeapon->m_fAnimLoopStart;',
            '\tconst bool crouchClip = vcCrouch && weaponAnimAssoc->animId == ourWeapon->m_Anim2ToPlay;\n'
            '\tfloat crouchEnd = ourWeapon->m_fAnimLoopEnd;\n'
            '\tanimStart = ourWeapon->m_fAnimLoopStart;\n'
            '\tif (crouchClip) Re3ViceCityCrouchLoop(animStart, crouchEnd);')
    replace('peds/PedFight.cpp', '\tanimLoopEnd = ourWeapon->m_fAnimLoopEnd;', '\tanimLoopEnd = crouchEnd;')
    replace('peds/PedFight.cpp',
            'weaponAnim != ourWeapon->m_Anim2ToPlay || weaponAnim == ANIM_STD_RBLOCK_SHOOT',
            'weaponAnim != ourWeapon->m_Anim2ToPlay || weaponAnim == ANIM_STD_RBLOCK_SHOOT || crouchClip')
    replace('peds/PedFight.cpp', 'weaponAnimAssoc->Start(ourWeapon->m_fAnimLoopStart);', 'weaponAnimAssoc->Start(animStart);')
    replace('peds/PedFight.cpp', 'weaponAnimAssoc->SetCurrentTime(ourWeapon->m_fAnimLoopEnd);',
            'weaponAnimAssoc->SetCurrentTime(animLoopEnd);')

    camera = '\t\t   RpAnimBlendClumpGetAssociation(CamTargetEntity->GetClump(), ANIM_STD_WEAPON_THROW) ||\n'
    camera_ids = ('ANIM_STD_MINIGUN_FIRE', 'ANIM_STD_MINE_WINDUP', 'ANIM_STD_MINE_THROW', 'ANIM_STD_MINE_UNDER')
    replace('core/Cam.cpp', camera, camera + ''.join(
        f'\t\t   RpAnimBlendClumpGetAssociation(CamTargetEntity->GetClump(), {name}) ||\n'
        for name in camera_ids))
    # Campaign IDE objects and the new pickups share the simple model store.
    replace('core/config.h', 'SIMPLEMODELSIZE = 5000,', 'SIMPLEMODELSIZE = MODELINFOSIZE,')
    for name in ('AlphaWeaponHost.cpp','AlphaWeaponHost.h','MinigunGripScope.h'):
        files['src/extras/'+name] = (ROOT/'src/mod_api'/name).read_bytes()
    replace('weapons/WeaponType.h', 'WEAPONTYPE_TOTALWEAPONS = WEAPONTYPE_LAST_WEAPONTYPE,\n\tWEAPONTYPE_TOTAL_INVENTORY_WEAPONS = 13,',
            'WEAPONTYPE_GOLFCLUB = 23,\n\tWEAPONTYPE_CROWBAR,\n\tWEAPONTYPE_MAGNUM = 27,\n\tWEAPONTYPE_SILENCEDPISTOL,\n\tWEAPONTYPE_SILENCEDUZI,\n\tWEAPONTYPE_MINIGUN,\n\tWEAPONTYPE_TIMEBOMB,\n\tWEAPONTYPE_NIGHTSTICK,\n'
            '\tWEAPONTYPE_TOTALWEAPONS,\n\tWEAPONTYPE_TOTAL_INVENTORY_WEAPONS = WEAPONTYPE_TOTALWEAPONS,')
    replace('weapons/WeaponInfo.cpp', '"HeliCannon"\n', '"HeliCannon",\n'
            '\t"", "", "", "", "", "", "", "", "",\n'
            '\t"GolfClub", "Crowbar", "", "", "Magnum", "SilencedPistol", "SilencedUzi", "Minigun", "TimeBomb", "Nightstick"\n')
    edit('weapons/WeaponInfo.cpp', lambda s: '#include "Upstate.h"\n'+s.replace(
        'ModLoader_WeaponDat("DATA\\\\WEAPON.DAT",','ModLoader_WeaponDat(Gta2kUpstateFile("data/weapon.dat").c_str(),').replace(
        'ModLoader_WeaponDat("WEAPON.DAT",','ModLoader_WeaponDat(Gta2kUpstateFile("data/weapon.dat").c_str(),').replace(
        'CFileMgr::LoadFile("DATA\\\\WEAPON.DAT",','CFileMgr::LoadFile(Gta2kUpstateFile("data/weapon.dat").c_str(),').replace(
        'CFileMgr::LoadFile("WEAPON.DAT",','CFileMgr::LoadFile(Gta2kUpstateFile("data/weapon.dat").c_str(),'))
    replace('weapons/WeaponInfo.cpp','size_t bp, buflen;','size_t bp;\n    int buflen;')
    replace('weapons/WeaponInfo.cpp','for (bp = 0; bp < buflen; ) {','if (buflen <= 0) return;\n    for (bp = 0; bp < size_t(buflen); ) {')
    replace('weapons/WeaponInfo.cpp', 'aWeaponInfo[i].m_eWeaponFire = WEAPON_FIRE_INSTANT_HIT;',
            'aWeaponInfo[i].m_eWeaponFire = WEAPON_FIRE_INSTANT_HIT;\n        if (i >= WEAPONTYPE_GOLFCLUB || i == WEAPONTYPE_M16) aWeaponInfo[i].m_nModelId = -1;')
    include('weapons/Weapon.cpp')
    replace('weapons/Weapon.cpp','\tbool fired;','\tbool fired = false;')
    replace('weapons/Weapon.cpp','\t\tcase WEAPONTYPE_COLT45:\n\t\t{',
            labels(LEGACY_PISTOLS,'\t\t')+'\t\tcase WEAPONTYPE_COLT45:\n\t\t{')
    replace('weapons/Weapon.cpp','if ( m_eWeaponState != WEAPONSTATE_READY && m_eWeaponState != WEAPONSTATE_FIRING )\n\t\treturn false;\n\n\tbool fired = false;',
            'if (m_eWeaponType == WEAPONTYPE_MAGNUM && m_eWeaponState == WEAPONSTATE_FIRING) return false;\n'
            '    if (m_eWeaponType >= WEAPONTYPE_SILENCEDPISTOL && m_eWeaponState == WEAPONSTATE_FIRING &&\n'
            '        int32(CTimer::GetTimeInMilliseconds() - m_nTimer) < 0) return false;\n'
            '\tif ( m_eWeaponState != WEAPONSTATE_READY && m_eWeaponState != WEAPONSTATE_FIRING )\n\t\treturn false;\n\n\tbool fired = false;')
    replace('weapons/Weapon.cpp','m_nTimer = CTimer::GetTimeInMilliseconds() + 1000;\n\t\t\tif (shooter == FindPlayerPed())',
            'm_nTimer = CTimer::GetTimeInMilliseconds() +\n'
            '                (m_eWeaponType >= WEAPONTYPE_GOLFCLUB ? GetInfo()->m_nFiringRate : 1000);\n'
            '\t\t\tif (shooter == FindPlayerPed())')

    replace('weapons/Weapon.cpp','\t\t\tcase WEAPONTYPE_COLT45:',labels((*PISTOLS, UZI, MINIGUN),'\t\t\t')+'\t\t\tcase WEAPONTYPE_COLT45:')
    replace('weapons/Weapon.cpp', '\t\tcase WEAPONTYPE_M16:\n\t\t{\n\t\t\tstatic uint8 counter',
            '\t\tcase WEAPONTYPE_MINIGUN:\n\t\tcase WEAPONTYPE_M16:\n\t\t{\n\t\t\tstatic uint8 counter')
    replace('weapons/Weapon.cpp', 'if ( !(CTimer::GetFrameCounter() & 3) )\n\t\t\tMakePedsJumpAtShot',
            'if (!Re3AlphaWeaponSuppressed(m_eWeaponType) && !(CTimer::GetFrameCounter() & 3))\n'
            '\t\t\tMakePedsJumpAtShot')
    replace('weapons/Weapon.cpp',
            '\tCEventList::RegisterEvent(EVENT_GUNSHOT, EVENT_ENTITY_PED, shooter, (CPed *)shooter, 1000);',
            '\tif (!Re3AlphaWeaponSuppressed(m_eWeaponType))\n'
            '\t\tCEventList::RegisterEvent(EVENT_GUNSHOT, EVENT_ENTITY_PED, shooter, (CPed *)shooter, 1000);')
    replace('weapons/Weapon.cpp',
            'if  ( AEHANDLE_IS_OK(audioEntity) && m_eWeaponType < WEAPONTYPE_LAST_WEAPONTYPE )\n'
            '\t\t\t{\n\t\t\t\tuint32 timePassed = m_nTimer - gReloadSampleTime[m_eWeaponType];',
            'const int reloadWeapon = Re3AlphaWeaponSuppressed(m_eWeaponType) ?\n'
            '\t\t\t    Re3AlphaWeaponIconBase(m_eWeaponType) : m_eWeaponType;\n'
            '\t\t\tif (AEHANDLE_IS_OK(audioEntity) && reloadWeapon < WEAPONTYPE_LAST_WEAPONTYPE &&\n'
            '\t\t\t    m_eWeaponType != WEAPONTYPE_MINIGUN)\n'
            '\t\t\t{\n\t\t\t\tuint32 timePassed = m_nTimer - gReloadSampleTime[reloadWeapon];')
    replace('weapons/Weapon.cpp', '\t\t\tcase WEAPONTYPE_DETONATOR:',
            '\t\t\tcase WEAPONTYPE_TIMEBOMB:\n                fired = shooter == FindPlayerPed() && Re3ThrowTimeBomb(\n                    shooter, *source, ((CPlayerPed*)shooter)->m_fAttackButtonCounter * .0375f);\n'
            '                break;\n\n\t\t\tcase WEAPONTYPE_DETONATOR:')
    replace('weapons/Weapon.cpp','if ( m_eWeaponType == WEAPONTYPE_UNARMED || m_eWeaponType == WEAPONTYPE_BASEBALLBAT )','if ( IsTypeMelee() )')
    replace('weapons/Weapon.cpp','return m_eWeaponType == WEAPONTYPE_UNARMED || m_eWeaponType == WEAPONTYPE_BASEBALLBAT;',
            'return m_eWeaponType == WEAPONTYPE_UNARMED || m_eWeaponType == WEAPONTYPE_BASEBALLBAT ||\n'
            '           m_eWeaponType == WEAPONTYPE_GOLFCLUB || m_eWeaponType == WEAPONTYPE_CROWBAR ||\n'
            '           m_eWeaponType == WEAPONTYPE_NIGHTSTICK;')
    replace('weapons/Weapon.cpp','bool isBat = m_eWeaponType == WEAPONTYPE_BASEBALLBAT;', 'bool isBat = m_eWeaponType != WEAPONTYPE_UNARMED && IsTypeMelee();')
    replace('weapons/Weapon.cpp','\t\tcase WEAPONTYPE_BASEBALLBAT:\n\t\t\treturn true;',labels(MELEE,'\t\t')+'\t\tcase WEAPONTYPE_BASEBALLBAT:\n\t\t\treturn true;')
    include('peds/PedFight.cpp')
    replace('peds/PedFight.cpp',
            '\t\tfirePos = ourWeapon->m_vecFireOffset;\n'
            '\t\tif (GetWeapon()->m_eWeaponType == WEAPONTYPE_BASEBALLBAT',
            '\t\tfirePos = ourWeapon->m_vecFireOffset;\n'
            '\t\tif (GetWeapon()->m_eWeaponType == WEAPONTYPE_TIMEBOMB) {\n'
            '\t\t\tCMatrix grip;\n'
            '\t\t\tif (Re3AlphaWeaponHandOffset(m_wepModelID, grip)) firePos = grip * firePos;\n'
            '\t\t}\n'
            '\t\tif (GetWeapon()->m_eWeaponType == WEAPONTYPE_BASEBALLBAT')
    replace('peds/PedFight.cpp',
            '\t\tGetWeapon()->Fire(this, &firePos);',
            '\t\tconst bool fired = GetWeapon()->Fire(this, &firePos);')
    replace('peds/PedFight.cpp',
            '== WEAPONTYPE_MOLOTOV || GetWeapon()->m_eWeaponType == WEAPONTYPE_GRENADE) {',
            '== WEAPONTYPE_MOLOTOV || GetWeapon()->m_eWeaponType == WEAPONTYPE_GRENADE ||'
            ' (fired && GetWeapon()->m_eWeaponType == WEAPONTYPE_TIMEBOMB)) {')
    files['src/extras/ExtendedGripMath.h'] = (ROOT/'src/ExtendedGripMath.h').read_bytes()
    files['src/extras/MinigunRotor.h'] = (ROOT/'src/source/MinigunRotor.h').read_bytes()
    replace('peds/Ped.cpp', '\tRe3FirstPersonHeadScope firstPersonHead(this);\n\tCEntity::Render();',
            '\tRe3FirstPersonHeadScope firstPersonHead(this);\n\tRe3MinigunGripScope minigunGrip(*this);\n\tCEntity::Render();')
    replace('weapons/Weapon.cpp',
            'return m_eWeaponType >= WEAPONTYPE_SHOTGUN && m_eWeaponType <= WEAPONTYPE_FLAMETHROWER && m_eWeaponType != WEAPONTYPE_ROCKETLAUNCHER;',
            'return m_eWeaponType == WEAPONTYPE_MINIGUN || (m_eWeaponType >= WEAPONTYPE_SHOTGUN &&'
            ' m_eWeaponType <= WEAPONTYPE_FLAMETHROWER && m_eWeaponType != WEAPONTYPE_ROCKETLAUNCHER);')
    replace('peds/Ped.cpp', '#include "common.h"', '#include "common.h"\n#include "MinigunGripScope.h"')
    include('peds/Ped.cpp')
    replace('peds/Ped.cpp', '\t\tRpAtomicRender(m_pWeaponModel);', '\t\tRe3RenderAlphaWeapon(*this);')
    replace('peds/Ped.cpp', 'CPed::RemoveWeaponModel(int modelId)\n{',
            'CPed::RemoveWeaponModel(int modelId)\n{\n\tRe3AlphaWeaponRemoved(*this);')
    replace('peds/Ped.cpp', 'CPed::ProcessControl(void)\n{',
            'CPed::ProcessControl(void)\n{\n\tRe3UpdateHeldWeaponPose(*this);\n\tRe3ClearAlphaWeaponPoses(*this);')
    replace('peds/Ped.cpp', '\t\tm_currentWeapon = weaponType;',
            '\t\tif (m_currentWeapon != weaponType) Re3ClearAlphaWeaponPoses(*this, true);\n\t\tm_currentWeapon = weaponType;')
    replace('peds/Ped.cpp', 'CPed::ClearWeapons(void)\n{',
            'CPed::ClearWeapons(void)\n{\n\tRe3ClearAlphaWeaponPoses(*this, true);')
    replace('peds/Ped.cpp',
            '\t\tif (IsClumpSkinned(GetClump())) {\n\t\t\tif (m_pWeaponModel)',
            '\t\tCMatrix heldOffset;\n'
            '\t\tif (IsClumpSkinned(GetClump()) || Re3AlphaWeaponHandOffset(id, heldOffset)) {\n'
            '\t\t\tif (m_pWeaponModel)')
    replace('peds/Ped.cpp',
            '\tif(IsClumpSkinned(GetClump())){\n\t\tif(m_pWeaponModel){',
            '\tif(IsClumpSkinned(GetClump()) || m_pWeaponModel){\n\t\tif(m_pWeaponModel){')
    replace('peds/Ped.cpp',
            '\tif(m_pWeaponModel && IsClumpSkinned(GetClump())){\n'
            '\t\tRpHAnimHierarchy *hier = GetAnimHierarchyFromSkinClump(GetClump());\n'
            '\t\tint idx = RpHAnimIDGetIndex(hier, m_pFrames[PED_HANDR]->nodeID);\n'
            '\t\tRwMatrix *mat = &RpHAnimHierarchyGetMatrixArray(hier)[idx];',
            '\tif(m_pWeaponModel){\n'
            '\t\tRwMatrix *mat;\n'
            '\t\tif(IsClumpSkinned(GetClump())){\n'
            '\t\t\tRpHAnimHierarchy *hier = GetAnimHierarchyFromSkinClump(GetClump());\n'
            '\t\t\tint idx = RpHAnimIDGetIndex(hier, m_pFrames[PED_HANDR]->nodeID);\n'
            '\t\t\tmat = &RpHAnimHierarchyGetMatrixArray(hier)[idx];\n'
            '\t\t}else{\n'
            '\t\t\tmat = RwFrameGetLTM(m_pFrames[PED_HANDR]->frame);\n'
            '\t\t}')
    include('objects/Object.cpp')
    replace('objects/Object.cpp',
            '\tCEntity::Render();\n}',
            '\tCEntity::Render();\n\tRe3RenderTimeBombFuse(*this);\n}')
    edit('peds/PedFight.cpp', lambda s: s.replace('GetWeapon()->m_eWeaponType == WEAPONTYPE_BASEBALLBAT','(GetWeapon()->IsTypeMelee() && GetWeapon()->m_eWeaponType != WEAPONTYPE_UNARMED)').replace(
        'GetWeapon()->m_eWeaponType != WEAPONTYPE_BASEBALLBAT','(!GetWeapon()->IsTypeMelee() || GetWeapon()->m_eWeaponType == WEAPONTYPE_UNARMED)').replace(
        '\t\t\tcase WEAPONTYPE_BASEBALLBAT:',labels(MELEE,'\t\t\t')+'\t\t\tcase WEAPONTYPE_BASEBALLBAT:').replace(
        '\t\t\tcase WEAPONTYPE_COLT45:',labels((*PISTOLS, UZI, MINIGUN),'\t\t\t')+'\t\t\tcase WEAPONTYPE_COLT45:'))
    replace('peds/PlayerPed.cpp', '\t\t\tAnimationId reloadAnim = ANIM_STD_WALK;',
            '\t\t\tAnimationId reloadAnim = Re3ViceCityGunReload(weaponInfo->m_AnimToPlay);')
    replace('peds/PlayerPed.cpp', 'if (reloadAnim != ANIM_STD_WALK)', 'if (reloadAnim != ANIM_STD_NUM)')
    replace('peds/PlayerPed.cpp', '\tCPed::ProcessControl();',
            '\tCPed::ProcessControl();\n\tRe3UpdateMineCarry(*this);')
    edit('peds/PlayerPed.cpp', lambda s: s.replace(
        'GetWeapon()->m_eWeaponType == WEAPONTYPE_COLT45','Re3AlphaWeaponIconBase(GetWeapon()->m_eWeaponType) == WEAPONTYPE_COLT45').replace(
        'GetWeapon()->m_eWeaponType != WEAPONTYPE_COLT45','Re3AlphaWeaponIconBase(GetWeapon()->m_eWeaponType) != WEAPONTYPE_COLT45').replace('m_nSelectedWepSlot = WEAPONTYPE_DETONATOR;', 'm_nSelectedWepSlot = WEAPONTYPE_TOTAL_INVENTORY_WEAPONS - 1;').replace(
        'm_currentWeapon <= WEAPONTYPE_BASEBALLBAT','GetWeapon()->IsTypeMelee()').replace(
        'GetWeapon()->m_eWeaponType == WEAPONTYPE_BASEBALLBAT','(GetWeapon()->IsTypeMelee() && GetWeapon()->m_eWeaponType != WEAPONTYPE_UNARMED)').replace(
        'm_nSelectedWepSlot == WEAPONTYPE_BASEBALLBAT && HasWeapon(WEAPONTYPE_BASEBALLBAT)',
        'HasWeapon(m_nSelectedWepSlot) && GetWeapon(m_nSelectedWepSlot).IsTypeMelee()'))
    edit('peds/PlayerPed.cpp', lambda s: s.replace(
        'eWeaponType weapon = GetWeapon()->m_eWeaponType;',
        'eWeaponType weapon = eWeaponType(Re3AlphaWeaponIconBase(GetWeapon()->m_eWeaponType));', 1))
    # Keep the handguns' stance and reload animation on the existing path.
    replace('peds/PedFight.cpp',
            '|| GetWeapon()->m_eWeaponType == WEAPONTYPE_UZI ||',
            '|| GetWeapon()->m_eWeaponType == WEAPONTYPE_UZI || GetWeapon()->m_eWeaponType == WEAPONTYPE_SILENCEDUZI ||')
    include('peds/PlayerPed.cpp')
    # Keep the original ped save record size and base weapon offsets.
    replace('peds/Ped.cpp','\tZeroSaveBuf(buf, 162);','''    static_assert(4 + (WEAPONTYPE_SILENCEDPISTOL - WEAPONTYPE_GOLFCLUB) * 24 +
                  4 + (WEAPONTYPE_TOTAL_INVENTORY_WEAPONS - WEAPONTYPE_SILENCEDPISTOL) * 4 + 14 == 162,
                  "Alpha inventory must preserve the compatible ped save size");
    uint32 tag = 0x31505741;
    CopyToBuf(buf, tag);
    for (int i = WEAPONTYPE_GOLFCLUB; i < WEAPONTYPE_SILENCEDPISTOL; ++i)
        m_weapons[i].Save(buf);
    tag = 0x34505741;
    CopyToBuf(buf, tag);
    for (int i = WEAPONTYPE_SILENCEDPISTOL; i < WEAPONTYPE_TOTAL_INVENTORY_WEAPONS; ++i) {
        const int32 ammo = m_weapons[i].m_eWeaponType == i ? int32(m_weapons[i].m_nAmmoTotal) : -1;
        CopyToBuf(buf, ammo);
    }
    ZeroSaveBuf(buf, 14);''')
    replace('peds/Ped.cpp','\tSkipSaveBuf(buf, 162);','''    uint32 tag;
    CopyFromBuf(buf, tag);
    const int32 legacyRifleAmmo = m_weapons[WEAPONTYPE_M16].m_eWeaponType == WEAPONTYPE_M16 ?
        m_weapons[WEAPONTYPE_M16].m_nAmmoTotal : -1;
    m_weapons[WEAPONTYPE_M16].Initialise(WEAPONTYPE_UNARMED, 0);
    if (tag == 0x31505741) {
        for (int i = WEAPONTYPE_GOLFCLUB; i < WEAPONTYPE_SILENCEDPISTOL; ++i) {
            m_weapons[i].Load(buf);
            if (m_weapons[i].m_eWeaponType != i || m_weapons[i].m_nAmmoTotal < 0 ||
                m_weapons[i].m_nAmmoTotal > 99999 || CWeaponInfo::GetWeaponInfo(eWeaponType(i))->m_nModelId < 0)
                m_weapons[i].Initialise(WEAPONTYPE_UNARMED, 0);
            else
                m_weapons[i].Initialise(eWeaponType(i), m_weapons[i].m_nAmmoTotal);
        }
        CopyFromBuf(buf, tag);
        for (int i = WEAPONTYPE_SILENCEDPISTOL; i < WEAPONTYPE_TOTAL_INVENTORY_WEAPONS; ++i) {
            int32 ammo;
            CopyFromBuf(buf, ammo);
            const bool savedInVersion = tag == 0x34505741 ||
                (tag == 0x33505741 && i < WEAPONTYPE_NIGHTSTICK) ||
                (tag == 0x32505741 && i < WEAPONTYPE_TIMEBOMB);
            if (!savedInVersion || ammo < 0 || ammo > 99999 ||
                CWeaponInfo::GetWeaponInfo(eWeaponType(i))->m_nModelId < 0)
                m_weapons[i].Initialise(WEAPONTYPE_UNARMED, 0);
            else
                m_weapons[i].Initialise(eWeaponType(i), ammo);
        }
        SkipSaveBuf(buf, 14);
    } else {
        SkipSaveBuf(buf, 158);
    }
    if (legacyRifleAmmo >= 0 && CWeaponInfo::GetWeaponInfo(WEAPONTYPE_MINIGUN)->m_nModelId >= 0)
        GiveWeapon(WEAPONTYPE_MINIGUN, legacyRifleAmmo > 99999 ? 99999 : legacyRifleAmmo);''')
    replace('peds/Ped.cpp','#include "common.h"','#include "common.h"\n#include "Streaming.h"')
    # Native visual models must be resident when a streamed pickup or save selects them.
    replace('peds/Ped.cpp','\tRpAtomic *atm;\n\n\tif (id != -1) {','''\tRpAtomic *atm;
    if (id >= 5580 && id <= 5589) {
        if (!CModelInfo::GetModelInfo(id)) return;
        CStreaming::RequestModel(id, 0);
        CStreaming::LoadAllRequestedModels(false);
        if (!CStreaming::HasModelLoaded(id)) return;
    }

\tif (id != -1) {''')
    replace('peds/Ped.cpp', 'CPed::GiveWeapon(eWeaponType weaponType, uint32 ammo)\n{',
            'CPed::GiveWeapon(eWeaponType weaponType, uint32 ammo)\n{\n'
            '\tif (weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;\n'
            '\tif (weaponType >= WEAPONTYPE_GOLFCLUB && (weaponType >= WEAPONTYPE_TOTALWEAPONS ||\n'
            '\t    CWeaponInfo::GetWeaponInfo(weaponType)->m_nModelId < 0)) return WEAPONTYPE_UNARMED;')
    replace('peds/Ped.cpp', 'CPed::SetCurrentWeapon(uint32 weaponType)\n{',
            'CPed::SetCurrentWeapon(uint32 weaponType)\n{\n'
            '\tif (weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;\n'
            '\tif (m_nPedType == PEDTYPE_COP && weaponType != WEAPONTYPE_NIGHTSTICK &&\n'
            '\t    weaponType != WEAPONTYPE_UNARMED && FindPlayerPed() &&\n'
            '\t    FindPlayerPed()->m_pWanted->GetWantedLevel() == 1) return;')
    replace('control/Pickups.cpp', 'case WEAPONTYPE_M16: return MI_M16;',
            'case WEAPONTYPE_M16: return 5587;')
    replace('control/Pickups.cpp', 'case MI_M16: return WEAPONTYPE_M16;',
            'case MI_M16: return WEAPONTYPE_MINIGUN;')
    replace('control/Pickups.cpp', 'return WeaponForModel(model) - 1;',
            'return Re3AlphaWeaponIconBase(WeaponForModel(model)) - 1;')
    for path, anchor in (
        ('control/Script2.cpp', 'case COMMAND_SET_CURRENT_PLAYER_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
        ('control/Script2.cpp', 'case COMMAND_SET_CURRENT_CHAR_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
        ('control/Script3.cpp', 'case COMMAND_IS_CURRENT_PLAYER_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
        ('control/Script3.cpp', 'case COMMAND_IS_CURRENT_CHAR_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
        ('control/Script6.cpp', 'case COMMAND_GET_AMMO_IN_PLAYER_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
        ('control/Script6.cpp', 'case COMMAND_GET_AMMO_IN_CHAR_WEAPON:\n\t{\n\t\tCollectParameters(&m_nIp, 2);'),
    ):
        replace(path, anchor, anchor +
                '\n\t\tif (ScriptParams[1] == WEAPONTYPE_M16) ScriptParams[1] = WEAPONTYPE_MINIGUN;')
    replace('control/Pickups.cpp', 'CPickup::GiveUsAPickUpObject(int32 handle)\n{',
            'CPickup::GiveUsAPickUpObject(int32 handle)\n{\n'
            '\tif (m_eModelIndex == MI_M16) m_eModelIndex = 5587;\n'
            '\tif (m_eModelIndex == 5582 || m_eModelIndex == 5583) return nil;\n'
            '\tif (m_eModelIndex == 5587 && !CStreaming::HasModelLoaded(5587)) {\n'
            '\t\tif (!CModelInfo::GetModelInfo(5587)) return nil;\n'
            '\t\tCStreaming::RequestModel(5587, 0);\n'
            '\t\tCStreaming::LoadAllRequestedModels(false);\n'
            '\t\tif (!CStreaming::HasModelLoaded(5587)) return nil;\n\t}')
    replace('control/Pickups.cpp', '#include "common.h"', '#include "common.h"\n#include "Streaming.h"')
    include('control/Pickups.cpp')
    for data in ('AmmoForWeapon','AmmoForWeapon_OnStreet','CostOfWeapon'):
        for path in ('control/Pickups.cpp', 'control/Pickups.h'):
            replace(path,f'{data}[20]',f'{data}[WEAPONTYPE_TOTALWEAPONS]')
    for name, values in (
        ('AmmoForWeapon', '1, 1, 0, 0, 18, 24, 75, 200, 3, 1'),
        ('AmmoForWeapon_OnStreet', '1, 1, 0, 0, 6, 12, 25, 100, 2, 1'),
        ('CostOfWeapon', '100, 100, 0, 0, 600, 500, 850, 6000, 1200, 100'),
    ):
        def extend(s, name=name, values=values):
            start = s.index(name+'[WEAPONTYPE_TOTALWEAPONS] = {')
            end = s.index(' };', start)
            return s[:end]+', 0, 0, 0, '+values+s[end:]
        edit('control/Pickups.cpp', extend)
    replace('control/Pickups.cpp','\tcase WEAPONTYPE_BASEBALLBAT: return MI_BASEBALL_BAT;',
            ''.join(f'    case {weapon}: return {5580+i};\n' for i,weapon in enumerate(CUSTOM) if weapon)+
            '\tcase WEAPONTYPE_BASEBALLBAT: return MI_BASEBALL_BAT;')
    replace('control/Pickups.cpp','\tcase MI_BASEBALL_BAT: return WEAPONTYPE_BASEBALLBAT;',
            ''.join(f'    case {5580+i}: return {weapon};\n' for i,weapon in enumerate(CUSTOM) if weapon)+
            '\tcase MI_BASEBALL_BAT: return WEAPONTYPE_BASEBALLBAT;')
    edit('control/Pickups.cpp', lambda s: s.replace('m_pObject->GetModelIndex() - MI_GRENADE',
         '(m_pObject->GetModelIndex() >= 5580 && m_pObject->GetModelIndex() <= 5589 ? MI_COLT : m_pObject->GetModelIndex()) - MI_GRENADE'))
    edit('audio/AudioLogic.cpp', lambda s: s.replace('\t\t\tcase WEAPONTYPE_COLT45:',
        labels(LEGACY_PISTOLS,'\t\t\t')+'\t\t\tcase WEAPONTYPE_COLT45:'))
    replace('audio/AudioLogic.cpp',
            'case SOUND_WEAPON_RELOAD:\n\t\t\tweapon = &ped->m_weapons[ped->m_currentWeapon];\n'
            '\t\t\tswitch (weapon->m_eWeaponType) {',
            'case SOUND_WEAPON_RELOAD:\n\t\t\tweapon = &ped->m_weapons[ped->m_currentWeapon];\n'
            '\t\t\tswitch (weapon->m_eWeaponType == WEAPONTYPE_SILENCEDPISTOL ? WEAPONTYPE_COLT45 :\n'
            '\t\t\t        weapon->m_eWeaponType == WEAPONTYPE_SILENCEDUZI ? WEAPONTYPE_UZI : weapon->m_eWeaponType) {')
    replace('audio/AudioLogic.cpp',
            'case SOUND_WEAPON_SHOT_FIRED:\n\t\t\tweapon = ped->GetWeapon();\n'
            '\t\t\tswitch (weapon->m_eWeaponType) {',
            '''case SOUND_WEAPON_SHOT_FIRED:
            weapon = ped->GetWeapon();
            switch (weapon->m_eWeaponType) {
            case WEAPONTYPE_SILENCEDPISTOL:
            case WEAPONTYPE_SILENCEDUZI:
            case WEAPONTYPE_MINIGUN: {
                const bool minigun = weapon->m_eWeaponType == WEAPONTYPE_MINIGUN;
                const bool uzi = weapon->m_eWeaponType == WEAPONTYPE_SILENCEDUZI;
                const int sample = minigun ? SFX_ALPHA_MINIGUN :
                    (uzi ? SFX_UZI_LEFT : SFX_ALPHA_SILENCED_PISTOL);
                if (!SampleManager.GetSampleLength(sample))
                    continue;
                m_sQueueSample.m_nSampleIndex = sample;
                m_sQueueSample.m_nBankIndex = SFX_BANK_0;
                m_sQueueSample.m_nCounter = minigun ? 68 : iSound++;
                m_sQueueSample.m_nFrequency = SampleManager.GetSampleBaseFrequency(sample);
                if (uzi)
                    m_sQueueSample.m_nFrequency = m_sQueueSample.m_nFrequency * 115 / 100;
                m_sQueueSample.m_nPriority = 3;
                m_sQueueSample.m_fSpeedMultiplier = 0.0f;
                m_sQueueSample.m_MaxDistance = minigun ? 100.f : 24.f;
                maxDist = SQR(m_sQueueSample.m_MaxDistance);
                m_sQueueSample.m_nLoopCount = minigun ? 0 : 1;
                RESET_LOOP_OFFSETS
                if (minigun) {
                    m_sQueueSample.m_nLoopStart = SampleManager.GetSampleLoopStartOffset(sample);
                    m_sQueueSample.m_nLoopEnd = SampleManager.GetSampleLoopEndOffset(sample);
                    m_sQueueSample.m_nFramesToPlay = 6;
                }
                narrowSoundRange = !minigun;
                Vol = minigun ? 100 : (weapon->m_eWeaponType == WEAPONTYPE_SILENCEDUZI ? 55 : 46);
                SET_EMITTING_VOLUME(Vol);
                m_sQueueSample.m_bIs2D = FALSE;
                m_sQueueSample.m_bStatic = !minigun;
                break;
            }''')
    replace('audio/AudioSamples.h', '\t// NOTE: If you change the number of samples,',
            '\tSFX_ALPHA_MINIGUN,\n\tSFX_ALPHA_SILENCED_PISTOL,\n\n'
            '\t// NOTE: If you change the number of samples,')
    replace('audio/AudioSamples.h', 'TOTAL_NEW_AUDIO_SAMPLES = SFX_TYRE_BURST_L - SAMPLEBANK_PED_END,',
            'TOTAL_NEW_AUDIO_SAMPLES = TOTAL_AUDIO_SAMPLES - NEW_SAMPLEBANK_START,')
    replace('vehicles/Vehicle.cpp','case WEAPONTYPE_TOTAL_INVENTORY_WEAPONS:',
            'case WEAPONTYPE_HELICANNON:\n'+labels((*PISTOLS,UZI,MINIGUN),'\t').rstrip())
    replace('control/Darkel.cpp', '\tif (weaponType == WEAPONTYPE_UZI_DRIVEBY)',
            '\tif (weaponType == WEAPONTYPE_M16) weaponType = WEAPONTYPE_MINIGUN;\n'
            '\tif (weaponType == WEAPONTYPE_UZI_DRIVEBY)')
    edit('control/Darkel.cpp', lambda s: s.replace('fixedWeapon < WEAPONTYPE_TOTALWEAPONS',
                                                     'fixedWeapon < WEAPONTYPE_LAST_WEAPONTYPE'))
    include('renderer/Hud.cpp')
    edit('renderer/Hud.cpp', lambda s: s.replace('Sprites[WeaponType].Draw(', 'Sprites[Re3AlphaWeaponIconBase(WeaponType)].Draw(').replace(
        'WeaponType != WEAPONTYPE_UNARMED && WeaponType != WEAPONTYPE_BASEBALLBAT','!FindPlayerPed()->GetWeapon()->IsTypeMelee()'))
    replace('peds/CopPed.h', '\tvoid CopAI(void);',
            '\tvoid CopAI(void);\n\tvoid EquipPursuitWeapon(int wantedLevel);')
    replace('peds/CopPed.cpp', 'void\nCCopPed::CopAI(void)', '''void
CCopPed::EquipPursuitWeapon(int wantedLevel)
{
    const auto current = GetWeapon()->m_eWeaponType;
    eWeaponType weapon = current;
    if (wantedLevel == 1) {
        const int model = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_NIGHTSTICK)->m_nModelId;
        weapon = model >= 0 && CModelInfo::GetModelInfo(model) ? WEAPONTYPE_NIGHTSTICK : WEAPONTYPE_UNARMED;
        if (!HasWeapon(weapon))
            GiveWeapon(weapon, 1);
        bStopAndShoot = false;
        m_bStopAndShootDisabledZone = false;
    } else if (current == WEAPONTYPE_NIGHTSTICK) {
        if (wantedLevel == 0) {
            weapon = WEAPONTYPE_UNARMED;
        } else {
            switch (m_nCopType) {
            case COP_FBI: weapon = WEAPONTYPE_AK47; break;
            case COP_SWAT: weapon = WEAPONTYPE_UZI; break;
            case COP_ARMY: weapon = WEAPONTYPE_MINIGUN; break;
            default: weapon = WEAPONTYPE_COLT45; break;
            }
        }
    }
    if (weapon == current)
        return;

    ClearAttackByRemovingAnim();
    ClearPointGunAt();
    bIsAttacking = false;
    SetShootTimer(0);
    SetWeaponLockOnTarget(nil);
    SetCurrentWeapon(weapon);
}

void
CCopPed::CopAI(void)''')
    replace('peds/CopPed.cpp', '\tCPed::ProcessControl();',
            '\t// Holster a firearm before the base ped advances an attack animation.\n'
            '\tif (auto* player = FindPlayerPed(); player && !DyingOrDead() && !bInVehicle &&\n'
            '\t    m_nPedState != PED_ARREST_PLAYER)\n'
            '\t\tEquipPursuitWeapon(player->m_pWanted->GetWantedLevel());\n\n'
            '\tCPed::ProcessControl();')
    replace('peds/CopPed.cpp', '\tm_pSeekTarget->RegisterReference((CEntity**) &m_pSeekTarget);\n'
            '\tSetCurrentWeapon(WEAPONTYPE_COLT45);',
            '\tm_pSeekTarget->RegisterReference((CEntity**) &m_pSeekTarget);\n'
            '\tconst int wantedLevel = FindPlayerPed()->m_pWanted->GetWantedLevel();\n'
            '\tif (wantedLevel == 1)\n\t\tEquipPursuitWeapon(wantedLevel);\n'
            '\telse\n\t\tSetCurrentWeapon(WEAPONTYPE_COLT45);')
    replace('peds/CopPed.cpp', '\tif (GetWeapon()->m_eWeaponType == WEAPONTYPE_UNARMED)\n'
            '\t\tSetCurrentWeapon(WEAPONTYPE_COLT45);',
            '\tif (wantedLevel != 1 && GetWeapon()->m_eWeaponType == WEAPONTYPE_UNARMED)\n'
            '\t\tSetCurrentWeapon(WEAPONTYPE_COLT45);')
    replace('peds/CopPed.cpp',
            '''\t\t\telse if (wantedLevel == 1 && GetWeapon()->m_eWeaponType != WEAPONTYPE_UNARMED && !FindPlayerPed()->m_pCurrentPhysSurface) {
\t\t\t\t// i.e. if player is on top of car, cop will still use colt45.
\t\t\t\tSetCurrentWeapon(WEAPONTYPE_UNARMED);
\t\t\t}''',
            '\t\t\telse if (wantedLevel == 1)\n\t\t\t\tEquipPursuitWeapon(wantedLevel);')
    replace('peds/CopPed.cpp',
            '\t\tfloat weaponRange = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_fRange;',
            '\t\tif (wantedLevel == 1) {\n'
            '\t\t\t// Keep no-police-zone restrictions without entering ranged combat.\n'
            '\t\t\tEquipPursuitWeapon(wantedLevel);\n'
            '\t\t\treturn;\n\t\t}\n'
            '\t\tfloat weaponRange = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_fRange;')
    replace('peds/CopPed.cpp', '\tif (!m_bStopAndShootDisabledZone)\n\t\treturn;',
            '\tif (!m_bStopAndShootDisabledZone || player->m_pWanted->GetWantedLevel() == 1)\n\t\treturn;')
    replace('weapons/Weapon.cpp', '#include "Weapon.h"',
            '#include "Weapon.h"\n#include "PlayerPed.h"\n#include "Wanted.h"')
    replace('weapons/Weapon.cpp', 'CWeapon::Fire(CEntity *shooter, CVector *fireSource)\n{\n\tASSERT(shooter!=nil);',
            'CWeapon::Fire(CEntity *shooter, CVector *fireSource)\n{\n\tASSERT(shooter!=nil);\n'
            '\tconst auto* player = FindPlayerPed();\n'
            '\tif (player && shooter->IsPed() && static_cast<CPed*>(shooter)->m_nPedType == PEDTYPE_COP &&\n'
            '\t    player->m_pWanted->GetWantedLevel() == 1 && !IsTypeMelee()) return false;')
    replace('weapons/Explosion.h', 'const CVector &pos, uint32 lifetime);',
            'const CVector &pos, uint32 lifetime, float radiusOverride = 0.0f);')
    replace('weapons/Explosion.cpp', 'const CVector &pos, uint32 lifetime)\n{',
            'const CVector &pos, uint32 lifetime, float radiusOverride)\n{')
    replace('weapons/Explosion.cpp', '\tif (explosion.m_fPower != 0.0f && explosion.m_nParticlesExpireTime == 0)',
            '\tif (radiusOverride > 0.0f) explosion.m_fRadius = radiusOverride;\n'
            '\tif (explosion.m_fPower != 0.0f && explosion.m_nParticlesExpireTime == 0)')
    include('core/Game.cpp')
    replace('core/Game.cpp','\t\tCWorld::Process();','\t\tCWorld::Process();\n        Re3UpdateAlphaWeapons();')
    edit('core/Game.cpp',lambda s:s.replace('    Re3DarkelReset();','    Re3ResetAlphaWeapons();\n    Re3DarkelReset();'))
    include('save/GenericGameStorage.cpp')
    replace('save/GenericGameStorage.cpp','    Re3DarkelPrepareSave();','    Re3ResetAlphaWeapons();\n    Re3DarkelPrepareSave();')
