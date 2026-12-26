"""Native identity/ownership adapters for the required campaign's Darkel policies."""
from pathlib import Path, PurePosixPath
from tools.source_val_campaign import one
from tools.source_darkel_missions import patch_darkel_missions

ROOT=Path(__file__).resolve().parents[1]
FILES=('DarkelService.h','DarkelHost.h','DarkelHost.cpp',
       'DarkelMissionService.h','DarkelMissionHost.h','DarkelMissionHost.cpp',
       'DarkelWeaponService.h','DarkelWeaponHost.h','DarkelWeaponHost.cpp',
       'DarkelRewardService.h','DarkelRewardHost.h','DarkelRewardHost.cpp',
       'DarkelRewardModelHost.h','DarkelRewardModelHost.cpp')


def patch(files):
    # Retained patches are only pinned native consumer locations. None of the
    # old authored C++ policy translation units are linked into the executable.
    native_sites={'Radar.h','Radar.cpp','OnscreenTimer.cpp','PedFight.cpp','Ped.h',
                  'PlayerPed.cpp','Ped.cpp','Renderer.cpp','Weapon.cpp','Pickups.cpp',
                  'ProjectileInfo.cpp','Explosion.cpp','Game.cpp','Script.cpp',
                  'PCSave.cpp','GenericGameStorage.cpp','Darkel.cpp','Automobile.cpp'}
    headers={'DarkelMissions.h':'DarkelMissionHost.h','DarkelWeapons.h':'DarkelWeaponHost.h',
             'DarkelRewards.h':'DarkelRewardHost.h','DarkelRewardModels.h':'DarkelRewardModelHost.h'}
    for path,data in list(files.items()):
        if not path.startswith('src/') or not path.endswith(('.cpp','.h')):continue
        name=PurePosixPath(path).name
        if name not in native_sites:continue
        source=patch_darkel_missions(name,data.decode('utf8'))
        if name=='Renderer.cpp':
            site='CRenderer::ConstructRenderList(void)\n{'
            source=one(source,site,site+'\n    Re3DarkelPrepareRenderModels();')
            calls='Gta2kDarkelJarRenderModel(ent);\n        Gta2kDarkelPickupModel(ent);'
            if source.count(calls)!=4:raise ValueError('Darkel visibility paths changed')
            source=source.replace(calls,'if(ent->IsObject()){\n            '+calls.replace('\n','\n    ')+'\n        }')
        source=source.replace('Gta2kDarkel','Re3Darkel').replace('DarkelWeapon::Jar','RE3_DW_JAR').replace('DarkelWeapon::Launcher','RE3_DW_LAUNCHER')
        for old,new in headers.items():source=source.replace('#include "'+old+'"','#include "'+new+'"')
        files[path]=source.encode('utf8')

    path='src/weapons/ProjectileInfo.h';s=files[path].decode('utf8')
    s=one(s,'static void RemoveProjectile(CProjectileInfo *info, CProjectile *projectile);','static void RemoveProjectile(CProjectileInfo *info, CProjectile *projectile);\n\tstatic void RemoveProjectileWithoutExplosion(int slot);')
    files[path]=s.encode('utf8')
    path='src/weapons/ProjectileInfo.cpp';s=files[path].decode('utf8')
    site='void\nCProjectileInfo::RemoveNotAdd(CEntity *entity, eWeaponType weaponType, CVector pos)'
    s=one(s,site,'''void
CProjectileInfo::RemoveProjectileWithoutExplosion(int slot)
{
    if(slot<0 || slot>=NUM_PROJECTILES || !gaProjectileInfo[slot].m_bInUse)return;
    auto* projectile=ms_apProjectile[slot];
    gaProjectileInfo[slot].m_bInUse=false;ms_apProjectile[slot]=nullptr;
#ifdef SQUEEZE_PERFORMANCE
    projectileInUse--;
#endif
    Re3DarkelClearJarSlot(slot);
    if(projectile){CWorld::Remove(projectile);delete projectile;}
}

'''+site)
    files[path]=s.encode('utf8')

    path='src/renderer/Hud.cpp';s='#include "DarkelWeaponHost.h"\n'+files[path].decode('utf8')
    s=s.replace('FindPlayerPed()->m_weapons[FindPlayerPed()->m_currentWeapon].m_nAmmoInClip','FindPlayerPed()->GetWeapon()->m_nAmmoInClip').replace('FindPlayerPed()->m_weapons[FindPlayerPed()->m_currentWeapon].m_nAmmoTotal','FindPlayerPed()->GetWeapon()->m_nAmmoTotal')
    needle='Sprites[WeaponType].Draw('
    if s.count(needle)!=2:raise ValueError('Native ordinary HUD weapon consumers differ')
    s=s.replace(needle,'if(!Re3DarkelWeaponIcon(CRect(SCREEN_SCALE_FROM_RIGHT(WEAPON_X),SCREEN_SCALE_Y(27.0f),SCREEN_SCALE_FROM_RIGHT(WEAPON_X)+SCREEN_SCALE_X(64.0f),SCREEN_SCALE_Y(27.0f)+SCREEN_SCALE_Y(64.0f)),CRGBA(255,255,255,255)))'+needle)
    s=one(s,'CHud::Shutdown()\n{','CHud::Shutdown()\n{\n    Re3DarkelWeaponIconsShutdown();')
    files[path]=s.encode('utf8')

    path='src/entities/Entity.cpp';s='#include "DarkelRewardHost.h"\n'+files[path].decode('utf8')
    old='''}else if(GetModelIndex() == MI_MOLOTOV){
\t\t\t\tCMotionBlurStreaks::RegisterStreak((uintptr)this,
\t\t\t\t\t0, 100, 0,'''
    new='''}else if(GetModelIndex() == MI_MOLOTOV){
                const auto trail=Re3DarkelProjectileTrailColour(this);
\t\t\t\tCMotionBlurStreaks::RegisterStreak((uintptr)this,
\t\t\t\t\ttrail.r, trail.g, trail.b,'''
    s=one(s,old,new);files[path]=s.encode('utf8')

    path='src/core/main.cpp';s='#include "DarkelRewardHost.h"\n'+files[path].decode('utf8')
    s=one(s,'\tCGarages::PrintMessages();','\tRe3DarkelRewardsDraw();\n\tCGarages::PrintMessages();')
    files[path]=s.encode('utf8')

    for name in FILES:files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
