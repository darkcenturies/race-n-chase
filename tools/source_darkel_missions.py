"""Native authored Darkel jobs, with bounded lifecycle and save ownership."""
def once(source,old,new):
    if source.count(old)!=1:raise ValueError('Darkel prototype site differs: '+old[:80])
    return source.replace(old,new)

def patch_darkel_missions(name,source):
    if name=='Radar.h':
        source=once(source,'\tRADAR_SPRITE_COUNT\n','\tRADAR_SPRITE_DARKEL,\n\tRADAR_SPRITE_COUNT\n')
        source=once(source,'\tstatic CSprite2d WeaponSprite;','\tstatic CSprite2d WeaponSprite;\n\tstatic CSprite2d DarkelSprite;')
    elif name=='Radar.cpp':
        source=once(source,'CSprite2d CRadar::WeaponSprite;','CSprite2d CRadar::WeaponSprite;\nCSprite2d CRadar::DarkelSprite;')
        source=once(source,'\t&WeaponSprite,\n#ifdef MENU_MAP\n\t&WaypointSprite\n#endif\n};',
            '\t&WeaponSprite,\n#ifdef MENU_MAP\n\t&WaypointSprite,\n#endif\n\t&DarkelSprite\n};')
        source=once(source,'\tWeaponSprite.SetTexture("radar_weapon");',
            '\tWeaponSprite.SetTexture("radar_weapon");\n\tDarkelSprite.SetTexture("radar_darkel");\n\tRadarSprites[RADAR_SPRITE_DARKEL]=DarkelSprite.m_pTexture?&DarkelSprite:&DonSprite;')
        source=once(source,'\tWeaponSprite.Delete();','\tWeaponSprite.Delete();\n\tDarkelSprite.Delete();\n\tRadarSprites[RADAR_SPRITE_DARKEL]=&DarkelSprite;')
    elif name=='Cam.cpp':
        site='\tif(TheCamera.m_bcutsceneFinished)\n\t\treturn;'
        source=once(source,site,site+'''
    // A restart can retain FLYBY for a frame after LoadPathSplines cleared
    // its data. Validate before either the caller or interpolation indexes it.
    for(int i=0;i<4;++i){
        const int stride=i<2?4:10;
        const float count=TheCamera.m_arrPathArray[i].m_arr_PathData[0];
        if(!(count>=2.f && count<=float((CCamPathSplines::MAXPATHLENGTH-1)/stride)) || count!=float(int(count))){
            TheCamera.RestoreWithJumpCut();return;
        }
    }
''')
        for stride in (4,10):
            site=f'\tuint32 timeDelta = MS(spline[marker] - spline[marker-{stride}]);'
            source=once(source,site,f'\tmarker = Clamp(marker, uint32({stride+1}), uint32({stride}*(numFrames-1)+1));\n'+site)
            site='\t\twhile(timeDelta <= 75 && canAdvance){'
            # One occurrence per interpolation function, processed in order.
            start=source.index('FindSplinePathPositionFloat' if stride==4 else 'FindSplinePathPositionVector')
            at=source.index(site,start)
            source=source[:at]+source[at:].replace(site,f'\t\twhile(timeDelta <= 75 && canAdvance && marker < {stride}*(numFrames-1)+1){{',1)
        for index,marker,stride in ((2,'ArrayMarkerSource',10),(3,'ArrayMarkerFront',10),(1,'ArrayMarkerUp',4),(0,'ArrayMarkerFOV',4)):
            site=f'\t\twhile(uiTime >= (TheCamera.m_arrPathArray[{index}].m_arr_PathData[{marker}]'
            source=once(source,site,f'\t\twhile({marker} < {stride}*(uint32(TheCamera.m_arrPathArray[{index}].m_arr_PathData[0])-1)+1 && uiTime >= (TheCamera.m_arrPathArray[{index}].m_arr_PathData[{marker}]')
    elif name=='OnscreenTimer.cpp':
        source='#include "DarkelMissions.h"\n'+source
        site='\t\t\t\tm_bProcessed = true;\n'
        source=once(source,site,site+'        Gta2kDarkelTimerDisplay(this);\n')
    elif name=='CutsceneMgr.cpp':
        source='#include "DarkelCutscene.h"\n'+source
        source=once(source,'\t\t\tFinishCutscene();', '\t\t\t{\n#ifdef GTA2K_SOURCE_TESTING\n    if(!Gta2kDarkelCutsceneActive())\n#endif\n    FinishCutscene();\n}')
        site='\tsprintf(gString, "%s.IFP", szCutsceneName);\n'
        source=once(source,site,site+'''    const auto darkelIfp=Gta2kDarkelCutsceneFile(gString);
    if(!darkelIfp.empty()){
        const int authored=CFileMgr::OpenFile(darkelIfp.c_str(),"rb");
        CAnimManager::LoadAnimFile(authored,false);CFileMgr::CloseFile(authored);
        ms_cutsceneAssociations.CreateAssociations(szCutsceneName);
        ms_animLoaded=true;
    }else
''')
        site='\tsprintf(gString, "%s.DAT", szCutsceneName);\n'
        source=once(source,site,site+'''    const auto darkelCamera=Gta2kDarkelCutsceneFile(gString);
    if(!darkelCamera.empty()){
        const int authored=CFileMgr::OpenFile(darkelCamera.c_str(),"rb");
        TheCamera.LoadPathSplines(authored);CFileMgr::CloseFile(authored);
    }else
''')
        source=once(source,'\t\t\tDMAudio.PlayPreloadedCutSceneMusic();',
            '\t\t\tif(!Gta2kDarkelCutsceneActive())DMAudio.PlayPreloadedCutSceneMusic();')
    elif name=='PedFight.cpp':
        source='#include "DarkelRewards.h"\n'+source
        site='CPed::InflictDamage(CEntity *damagedBy, eWeaponType method, float damage, ePedPieceTypes pedPiece, uint8 direction)\n{'
        source=once(source,site,site+'\n    damage=Gta2kDarkelDefenceDamage(this,method,damage);')
    elif name=='Ped.h':
        source='#include "DarkelWeapons.h"\n'+source
        source=once(source,'CWeapon *GetWeapon(void) { return &m_weapons[m_currentWeapon]; }','CWeapon *GetWeapon(void) { return Gta2kDarkelCurrentWeapon(this,&m_weapons[m_currentWeapon]); }')
    elif name=='PlayerPed.cpp':
        source='#include "DarkelWeapons.h"\n'+source
        site='CPlayerPed::ProcessWeaponSwitch(CPad *padUsed)\n{'
        source=once(source,site,site+'\n    if(Gta2kDarkelWeaponSwitch(this,padUsed))return;')
    elif name=='Ped.cpp':
        source='#include "DarkelRewardModels.h"\n#include "DarkelWeapons.h"\n'+source
        site='CPed::SetCurrentWeapon(uint32 weaponType)\n{'
        source=once(source,site,site+'\n    Gta2kDarkelBeforeWeaponSelect(this);')
        site='\nvoid\nCPed::PreRender(void)'
        begin=source.index('CPed::ClearWeapons(void)')
        end=source.index(site,begin)
        block=source[begin:end]
        at=block.rfind('}')
        source=source[:begin]+block[:at]+'    Gta2kDarkelWeaponsCleared(this);\n'+block[at:]+source[end:]
        source=once(source,'CPed::Render(void)\n{','CPed::Render(void)\n{\n    Gta2kDarkelWeaponModel(this);')
        site='#endif\n}\n\nvoid\nCPed::CheckAroundForPossibleCollisions(void)'
        source=once(source,site,'#endif\n    Gta2kDarkelJarHandRender(this);\n}\n\nvoid\nCPed::CheckAroundForPossibleCollisions(void)')
    elif name=='Renderer.cpp':
        source='#include "DarkelRewards.h"\n#include "DarkelWeapons.h"\n'+source
        site='RpAtomicSetGeometry(rwobj, RpAtomicGetGeometry(a), rpATOMICSAMEBOUNDINGSPHERE); // originally 5 (mistake?)'
        if source.count(site)!=4:raise ValueError('Pinned simple-object LOD paths differ')
        source=source.replace(site,site+'\n        Gta2kDarkelJarRenderModel(ent);\n        Gta2kDarkelPickupModel(ent);')
    elif name=='Weapon.cpp':
        source='#include "DarkelRewards.h"\n#include "DarkelWeapons.h"\n'+source
        site='CWeapon::FireProjectile(CEntity *shooter, CVector *fireSource, float power)\n{'
        source=once(source,site,site+'''\n    if(shooter==FindPlayerPed() && Gta2kDarkelSelectedWeapon()==DarkelWeapon::Jar)return Gta2kDarkelFireJar(shooter,power);
    const bool darkelRocket=shooter==FindPlayerPed() && m_eWeaponType==WEAPONTYPE_ROCKETLAUNCHER && Gta2kDarkelSelectedWeapon()==DarkelWeapon::Launcher;
    struct DarkelRocketScope {bool active;~DarkelRocketScope(){if(active)Gta2kDarkelRocketEndImpact();}} darkelRocketScope{darkelRocket};
    if(darkelRocket)Gta2kDarkelRocketDirectImpact(shooter);
''')
        site='\telse\n\t\tCProjectileInfo::AddProjectile(shooter, m_eWeaponType, *fireSource, power);'
        source=once(source,site,'\telse {\n        const bool added=CProjectileInfo::AddProjectile(shooter,m_eWeaponType,*fireSource,power);\n        if(darkelRocket)return added;\n    }')
    elif name=='Pickups.cpp':
        source='#include "DarkelWeapons.h"\n'+source
        site='if (!CPickups::GivePlayerGoodiesWithPickUpMI(m_pObject->GetModelIndex(), playerId)) {'
        if source.count(site)!=3:raise ValueError('Native pickup award paths differ')
        source=source.replace(site,'if (!Gta2kDarkelCollectReward(this,player) && !CPickups::GivePlayerGoodiesWithPickUpMI(m_pObject->GetModelIndex(), playerId)) {')
        # Keep DoPickUpEffects entirely native: the same pulsing ring, ground
        # shadow, point light and depth testing as ordinary weapon finds.
    elif name=='ProjectileInfo.cpp':
        source='#include "DarkelRewards.h"\n'+source
        # Native removal deletes the projectile inside this loop. Never read
        # its final position afterward, including a jar's particle-rich burst.
        site='\t\tgaProjectileInfo[i].m_vecPos = ms_apProjectile[i]->GetPosition();'
        source=once(source,site,'\t\tif(gaProjectileInfo[i].m_bInUse && ms_apProjectile[i])gaProjectileInfo[i].m_vecPos = ms_apProjectile[i]->GetPosition();')
        site='\tRemoveNotAdd(info->m_pSource, info->m_eWeaponType, projectile->GetPosition());'
        source=once(source,site,'    if(!Gta2kDarkelJarBurst(projectile))'+site.strip())
        site='CProjectileInfo::RemoveProjectile(CProjectileInfo *info, CProjectile *projectile)\n{'
        source=once(source,site,site+'\n    Gta2kDarkelRocketBeginImpact(projectile);')
        site='\tinfo->m_bInUse = false;'
        source=once(source,site,'    Gta2kDarkelRocketEndImpact();\n'+site)
        site='\tgaProjectileInfo[i].m_bInUse = true;'
        source=once(source,site,site+'\n    Gta2kDarkelProjectileCreated(i);')
        site='\tif (i == ARRAY_SIZE(gaProjectileInfo))\n\t\treturn false;'
        source=once(source,site,site+'\n    Gta2kDarkelClearJarSlot(i);')
        site='CProjectileInfo::RemoveAllProjectiles()\n{'
        source=once(source,site,site+'\n    Gta2kDarkelForgetJars();')
    elif name=='Coronas.h':
        site='\tstatic CRegisteredCorona aCoronas[NUMCORONAS];\npublic:'
        source=once(source,site,site+'\n#ifdef GTA2K_SOURCE_TESTING\n    static const auto& Gta2kTestCoronas(){return aCoronas;}\n#endif')
    elif name=='Explosion.h':
        source=once(source,'public:', '''public:
#ifdef GTA2K_SOURCE_TESTING
    float Gta2kTestRadius() const {return m_fRadius;}
    float Gta2kTestPower() const {return m_fPower;}
#endif''')
    elif name=='Explosion.cpp':
        source='#include "DarkelRewards.h"\n'+source
        site='\tif (bDontExplode) {'
        source=once(source,site,'    Gta2kDarkelRocket(culprit,type,explosion.m_fRadius,explosion.m_fPower);\n'+site)
    elif name=='Hud.cpp':
        source='#include "DarkelCutscene.h"\n#include "DarkelWeapons.h"\n'+source
        source=source.replace('FindPlayerPed()->m_weapons[FindPlayerPed()->m_currentWeapon].m_nAmmoInClip','FindPlayerPed()->GetWeapon()->m_nAmmoInClip').replace('FindPlayerPed()->m_weapons[FindPlayerPed()->m_currentWeapon].m_nAmmoTotal','FindPlayerPed()->GetWeapon()->m_nAmmoTotal')
        source=source.replace('Sprites[WeaponType].Draw(','if(!Gta2kDarkelWeaponIcon(CRect(SCREEN_SCALE_FROM_RIGHT(WEAPON_X),SCREEN_SCALE_Y(27.0f),SCREEN_SCALE_FROM_RIGHT(WEAPON_X)+SCREEN_SCALE_X(64.0f),SCREEN_SCALE_Y(27.0f)+SCREEN_SCALE_Y(64.0f)),CRGBA(255,255,255,255)))Sprites[WeaponType].Draw(')
        for entry in ('void CHud::Draw()\n{','void CHud::DrawAfterFade()\n{'):
            source=once(source,entry,entry+'\n    if(Gta2kDarkelCutsceneActive())return;')
    elif name=='Entity.cpp':
        source='#include "DarkelCutscene.h"\n#include "DarkelRewards.h"\n'+source
        site='CEntity::PreRender(void)\n{'
        source=once(source,site,site+'\n    if(Gta2kDarkelCutsceneActive() && IsObject() && ((CObject*)this)->bIsPickup)return;')
        site='''}else if(GetModelIndex() == MI_MOLOTOV){
				CMotionBlurStreaks::RegisterStreak((uintptr)this,
					0, 100, 0,'''
        source=once(source,site,'''}else if(GetModelIndex() == MI_MOLOTOV){
                const auto trail=Gta2kDarkelProjectileTrailColour(this);
				CMotionBlurStreaks::RegisterStreak((uintptr)this,
					trail.r, trail.g, trail.b,''')
    elif name=='CutsceneObject.cpp':
        source='#include "DarkelCane.h"\n#include "DarkelCutscene.h"\n'+source
        site='CCutsceneObject::Render(void)\n{'
        source=once(source,site,site+'\n    Gta2kDarkelCutscenePose(this);\n    Gta2kDarkelCanePose(this);')
        source=once(source,'\tCObject::Render();','\tCObject::Render();\n    Gta2kDarkelCaneRender(this);\n    Gta2kDarkelCutsceneRestorePose(this);')
    elif name=='Object.cpp':
        source='#include "DarkelCutscene.h"\n'+source
        site='CObject::Render(void)\n{'
        source=once(source,site,site+'\n    if(Gta2kDarkelCutsceneActive() && bIsPickup)return;')
    elif name=='Game.cpp':
        source='#include "DarkelMissions.h"\n'+source
        source=once(source,'\tCStreaming::Init();','\tGta2kDarkelRegisterModel();\n\tCStreaming::Init();')
        source=once(source,'\t\tCDarkel::Update();','\t\tCDarkel::Update();\n        Gta2kDarkelUpdate();')
        for signature in ('bool CGame::ShutDown(void)','void CGame::ShutDownForRestart(void)'):
            source=once(source,signature+'\n{',signature+'\n{\n    Gta2kDarkelReset();')
            if signature=='void CGame::ShutDownForRestart(void)':source=once(source,signature+'\n{\n    Gta2kDarkelReset();',signature+'\n{\n    Gta2kDarkelReset();\n    CGame::playingIntro=false;')
        source=once(source,'\tCWorld::ClearForRestart();','\tCWorld::ClearForRestart();\n    CWorld::bProcessCutsceneOnly=false;')
    elif name=='Script.cpp':
        source='#include "DarkelMissions.h"\n'+source
        source=once(source,'CTheScripts::Init()\n{','CTheScripts::Init()\n{\n    Gta2kDarkelReset();')
    elif name=='PCSave.cpp':
        source='#include "DarkelMissions.h"\n'+source
        site='\t\t\t\tnErrorCode = SAVESTATUS_ERR_SAVE_CLOSE;'
        source=once(source,site,site+'\n            if(nErrorCode==SAVESTATUS_SUCCESSFUL)Gta2kDarkelSaveProgress(ValidSaveName);')
    elif name=='GenericGameStorage.cpp':
        source='#include "DarkelMissions.h"\n#include "DarkelWeapons.h"\n'+source
        source=once(source,'GenericSave(int file)\n{','GenericSave(int file)\n{\n    struct RestoreDarkelSelection {~RestoreDarkelSelection(){Gta2kDarkelWeaponsAfterSave();}} restoreDarkelSelection;\n    Gta2kDarkelPrepareSave();')
        source=once(source,'\tDoGameSpecificStuffAfterSucessLoad();','\tDoGameSpecificStuffAfterSucessLoad();\n    Gta2kDarkelLoadProgress(LoadFileName);')
    elif name=='Darkel.cpp':
        source='#include "DarkelMissions.h"\n'+source
        site='CDarkel::RegisterKillByPlayer(CPed *victim, eWeaponType weapon, bool headshot)\n{'
        source=once(source,site,site+'\n    Gta2kDarkelPedKilled(victim,weapon);')
    elif name=='Automobile.cpp':
        source='#include "DarkelMissions.h"\n'+source
        source=once(source,'\tCDarkel::RegisterCarBlownUpByPlayer(this);','\tGta2kDarkelCarDestroyed(this,culprit);\n\tCDarkel::RegisterCarBlownUpByPlayer(this);')
    elif name=='main.cpp':
        source='#include "DarkelMissions.h"\n#include "DarkelCutscene.h"\n'+source
        source=once(source,'\tGta2kRenderRampagePreview();','\tGta2kRenderRampagePreview();\n\tGta2kDarkelDraw();')
        source=once(source,'Render2dStuffAfterFade(void)\n{','Render2dStuffAfterFade(void)\n{\n    Gta2kDarkelCutsceneAudio();')
        source=once(source,'\tCGarages::PrintMessages();','\tif(!Gta2kDarkelCutsceneActive())CGarages::PrintMessages();')
    return source
