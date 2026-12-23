"""Adapt the pinned native host to the 2019 GTA3D CUSTOM effects and audio."""
def once(s,old,new):
    if s.count(old)!=1:raise ValueError('GTA3D behavior anchor differs: '+old[:100])
    return s.replace(old,new)

def patch_gta3d_behavior(name,s):
    if name=='Object.cpp':
        s='#include "FlyingPartTrails.h"\n'+s
        s=once(s,'CObject::~CObject(void)\n{','CObject::~CObject(void)\n{\n\tGta2kDetachFlyingPartTrail(this);')
    if name=='Coronas.h':
        s=once(s,'\tstatic void Update(void);','''\tstatic void Update(void);
#ifdef GTA2K_SOURCE_TESTING
    static void Gta2kFireProbeProject();
#endif''')
    elif name=='Coronas.cpp':
        s='#include "ReferenceFire.h"\n'+s
        start=s.index('CCoronas::Render(void)')
        end=s.index('CCoronas::RenderReflections(void)',start)
        body=once(s[start:end],'\tPOP_RENDERGROUP();','\tGta2kRenderReferenceExplosionFlares();\n\tPOP_RENDERGROUP();')
        s=s[:start]+body+s[end:]
        s+='''
#ifdef GTA2K_SOURCE_TESTING
void CCoronas::Gta2kFireProbeProject(){
    // Mirror native projection during the isolated lifecycle simulation.
    for(auto& corona:aCoronas)if(corona.id){
        CVector screen;float w,h;
        corona.offScreen=!CSprite::CalcScreenCoors(corona.coors,&screen,&w,&h,true) ||
            screen.x<0 || screen.y<0 || screen.x>SCREEN_WIDTH || screen.y>SCREEN_HEIGHT;
    }
}
#endif
'''
    if name in ('ParticleObject.cpp','Boat.cpp','Automobile.cpp'):
        s='#include "Gta3dBehavior.h"\n'+s
        # The pinned host already compiles the PS2 branches. Preserve that
        # baseline in every world; adapt only the actual CUSTOM differences.
        if name=='ParticleObject.cpp':
            s=once(s,'#endif\n\t\t\n\t\ti++;\n\t}\n\t\n\treturn true;','''#endif
        if(Gta2kGta3dParticles()){
            switch(dst->m_Type){
            case POBJECT_PAVEMENT_STEAM:case POBJECT_WALL_STEAM:case POBJECT_DARK_SMOKE:
            case POBJECT_SMALL_FIRE:case POBJECT_BIG_FIRE:case POBJECT_FIRE_TRAIL:
                dst->m_nSkipFrames=1;break;
            case POBJECT_CAR_WATER_SPLASH:case POBJECT_PED_WATER_SPLASH:
                dst->m_nSkipFrames=3;break;
            case POBJECT_SPLASHES_AROUND:dst->m_nNumEffectCycles=30;break;
            default:break;
            }
        }
\t\ti++;
\t}
\treturn true;''')
        if name=='Boat.cpp':
            # The original PS2 hook suppresses the PC propeller splash; the
            # side splashes generated from underwater-volume changes remain.
            old='CParticle::AddParticle(PARTICLE_BOAT_SPLASH, propellerWorld, jetDir, nil, 0.0f, jetColor);'
            s=once(s,old,'if(!Gta2kGta3dParticles())'+old)
        if name=='Automobile.cpp':
            s='#include "FlyingPartTrails.h"\n'+s
            s=once(s,'\tif(bRenderScorched)\n\t\tobj->bRenderScorched = true;','\tif(bRenderScorched){\n\t\tobj->bRenderScorched = true;\n\t\tGta2kAttachFlyingPartTrail(obj);\n\t}')
            s=once(s,'\t\t\t\tPARTICLE_WHEEL_WATER,','\t\t\t\tGta2kGta3dParticles()?PARTICLE_WATERSPRAY:PARTICLE_WHEEL_WATER,')
            s=once(s,'if ( CWeather::WetRoads > 0.01f','if ( ExtendedTick(FrEffects) && CWeather::WetRoads > 0.01f')
            for old,new in [('if ( ( (CTimer::GetFrameCounter() + i) & 3 ) == 0 )','if ( ExtendedTick(FrEffects) && ((ExtendedTickCounter(FrEffects) + i) & 3) == 0 )'),('if((CTimer::GetFrameCounter() & 0xF) == 0)','if((ExtendedTickCounter(FrEffects) & 0xF) == 0)')]:
                s=once(s,old,new)
    if name=='AudioLogic.cpp':
        s='#include "Gta3dBehavior.h"\n'+s
        s=once(s,'Const static tVehicleSampleData aVehicleSettings[MAX_CARS]', 'static tVehicleSampleData aVehicleSettings[MAX_CARS]')
        s+='''
#ifdef GTA2K_SOURCE_TESTING
std::array<int,7> Gta2kGta3dActualVehicleSound(int model){
    const auto& e=aVehicleSettings[model-90];
    return {int(e.m_nAccelerationSampleIndex),e.m_nBank,int(e.m_nHornSample),e.m_nHornFrequency,
        e.m_nSirenOrAlarmSample,e.m_nSirenOrAlarmFrequency,e.m_bDoorType};
}
#endif
'''
        s=once(s,'cAudioManager::PreInitialiseGameSpecificSetup()\n{','''cAudioManager::PreInitialiseGameSpecificSetup()
{
    static tVehicleSampleData retail[MAX_CARS];
    static bool saved=false;
    if(!saved){memcpy(retail,aVehicleSettings,sizeof(retail));saved=true;}
    memcpy(aVehicleSettings,retail,sizeof(retail));
    for(int i=0;i<MAX_CARS;++i){
        std::array<int,7> values{};
        if(!Gta2kGta3dVehicleSound(i+90,values))continue;
        auto& entry=aVehicleSettings[i];
        entry.m_nAccelerationSampleIndex=eSfxSample(values[0]);entry.m_nBank=uint8(values[1]);
        entry.m_nHornSample=eSfxSample(values[2]);entry.m_nHornFrequency=values[3];
        entry.m_nSirenOrAlarmSample=uint8(values[4]);entry.m_nSirenOrAlarmFrequency=values[5];
        entry.m_bDoorType=uint8(values[6]);
    }''')
    elif name=='ParticleType.h':
        s=once(s,'\tMAX_PARTICLES,','\tPARTICLE_BLOOD_SPLASH,\n\tMAX_PARTICLES,')
        s=once(s,'PARTICLE_LAST = PARTICLE_RAINDROP_2D','PARTICLE_LAST = PARTICLE_BLOOD_SPLASH')
    elif name=='ParticleMgr.cpp':
        s=once(s,'\tLoadParticleData();','''    // Old stock configs have 68 rows. Clear the optional row on every reload.
    memset(&m_aParticles[PARTICLE_BLOOD_SPLASH],0,sizeof(tParticleSystemData));
\tLoadParticleData();
    if(!m_aParticles[PARTICLE_BLOOD_SPLASH].m_aName[0]){
        m_aParticles[PARTICLE_BLOOD_SPLASH]=m_aParticles[PARTICLE_STEAM];
        m_aParticles[PARTICLE_BLOOD_SPLASH].m_Type=PARTICLE_BLOOD_SPLASH;
        strcpy(m_aParticles[PARTICLE_BLOOD_SPLASH].m_aName,"BLOOD_SPLASH");
    }''')
    elif name=='Particle.cpp':
        s='#include <algorithm>\n#include <array>\n#include <cmath>\n#include "ParticleDrawOrder.h"\n#include "FlyingPartTrails.h"\n#include "ReferenceFire.h"\n'+s
        s=once(s,'void CParticle::Update()\n{\n\tif ( CTimer::GetIsPaused() )\n\t\treturn;', 'void CParticle::Update()\n{\n\tif ( CTimer::GetIsPaused() )\n\t\treturn;\n\tGta2kUpdateFlyingPartTrails();')
        s=once(s,'static int Gta2kParticleRasterCount(RwRaster** frames){',
            'static int Gta2kParticleRasterCount(RwRaster** frames){\n    if(const int count=Gta2kReferenceFireRasterCount(frames))return count;')
        s=once(s,'\tdebug("CParticle ready");','\tGta2kInitReferenceFireRasters(mod_ParticleSystemManager.m_aParticles);\n\tdebug("CParticle ready");')
        s=once(s,'\tdebug("Shutting down CParticle...");','\tGta2kShutdownReferenceFireRasters();\n\tdebug("Shutting down CParticle...");')
        s=once(s,'\tm_pUnusedListHead = pParticle->m_pNext;',
            '\tGta2kPrepareReferenceFireParticle(type,pParticle);\n\tm_pUnusedListHead = pParticle->m_pNext;')
        start=s.index('void CParticle::Update()')
        end=s.index('void CParticle::',start+1)
        body=s[start:end];at=body.rfind('}')
        s=s[:start]+body[:at]+'    Gta2kReferenceFlameJetLights();\n'+body[at:]+s[end:]
        start=s.index('void CParticle::Render()')
        end=s.index('void CParticle::',start+1)
        body=s[start:end]
        if body.count('particle->m_nColorIntensity')!=9:raise ValueError('Pinned fire rendering sites differ')
        body=body.replace('particle->m_nColorIntensity','Gta2kFireRenderIntensity(psystem->m_Type,particle->m_nColorIntensity,particle->m_nAlpha)')
        body=once(body,'uint32 flags = DRAW_OPAQUE;','uint32 flags = DRAW_OPAQUE;\n    bool previousReferenceSolid=false;')
        body=once(body,'if ( particle )\n\t\t{','if ( particle )\n\t\t{\n            const bool referenceSolid=Gta2kReferenceFireSolid(psystem->m_Type);')
        body=once(body,'|| (flags & DRAW_DARK) != (psystem->Flags & DRAW_DARK) )','|| (flags & DRAW_DARK) != (psystem->Flags & DRAW_DARK) || referenceSolid!=previousReferenceSolid )')
        body=once(body,'if ( psystem->Flags & DRAW_OPAQUE )','if ( (psystem->Flags & DRAW_OPAQUE) || referenceSolid )')
        body=once(body,'RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);\n\t\t\t\t\tRwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);','RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)(referenceSolid?rwBLENDONE:rwBLENDSRCALPHA));\n\t\t\t\t\tRwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);')
        body=once(body,'flags = psystem->Flags;','flags = psystem->Flags;\n                previousReferenceSolid=referenceSolid;')
        # Alpha-absorbing fireballs cannot be drawn in particle-type order:
        # MFAST debris trails otherwise overlay a nearer MEDIUM/LARGE blast.
        # Use the same view-space Z as CalcScreenCoors; keep the native world
        # depth test and draw screen overlays last, in their original order.
        body=once(body,'\tfor ( int32 i = 0; i < MAX_PARTICLES; i++ )\n\t{', '''    struct DrawEntry { CParticle* particle; int32 type, sequence; float depth; bool overlay; };
    std::array<DrawEntry,MAX_PARTICLES_ON_SCREEN> drawOrder;
    size_t count=0;
    for(int32 type=0;type<MAX_PARTICLES;++type){
        const auto& system=mod_ParticleSystemManager.m_aParticles[type];
        for(auto* p=system.m_pParticles;p;p=p->m_pNext){
            const bool overlay=(system.Flags&DRAWTOP2D)!=0;
            const float depth=overlay?0.f:(TheCamera.m_viewMatrix*p->m_vecPosition).z;
            if(!std::isfinite(depth))continue;
            assert(count<drawOrder.size()); // All lists share this fixed native pool.
            drawOrder[count]={p,type,int32(count),depth,overlay};++count;
        }
    }
    std::sort(drawOrder.begin(),drawOrder.begin()+count,[](const DrawEntry& a,const DrawEntry& b){
        return Gta2kParticleDrawBefore(a,b);
    });
    bool previousOverlay=false;
    for(size_t entry=0;entry<count;++entry)
    {
        const auto& item=drawOrder[entry];
        // CSprite's buffer has one depth-test mode for the entire batch.
        if(item.overlay!=previousOverlay){CSprite::FlushSpriteBuffer();previousOverlay=item.overlay;}
        const int32 i=item.type;''')
        body=once(body,'CParticle *particle = psystem->m_pParticles;','CParticle *particle = item.particle;')
        body=once(body,'\t\twhile ( particle != nil )','\t\t// Render this depth-sorted item through the native sprite branches.\n\t\tif ( particle != nil )')
        body=once(body,'\t\t\tparticle = particle->m_pNext;','')
        body=once(body,'\t\tCSprite::FlushSpriteBuffer();\n\n\t}\n\t','\t}\n    CSprite::FlushSpriteBuffer();\n\t')
        # Select the actual animation frame once. Resetting to frame zero
        # between adjacent sorted particles would add two needless GPU flushes.
        body=once(body,'RwRaster *curFrame = *frames;', 'RwRaster *curFrame = psystem->m_nFinalAnimationFrame?frames[Min(int(particle->m_nCurrentFrame),Gta2kParticleRasterCount(frames)-1)]:*frames;')
        at=body.index('\t\t\tif ( canDraw && psystem->m_nFinalAnimationFrame')
        animation_end=body.index('\t\t\tif ( canDraw && psystem->Flags & DRAWTOP2D )',at)
        body=body[:at]+body[animation_end:]
        s=s[:start]+body+s[end:]
        s=once(s,'\t\t\tcase PARTICLE_TEST:\n','\t\t\tcase PARTICLE_BLOOD_SPLASH:\n\t\t\tcase PARTICLE_TEST:\n')
    elif name=='Explosion.cpp':
        s='#include "ReferenceFire.h"\n'+s
        for method in ('Initialise','Shutdown'):
            s=once(s,'CExplosion::'+method+'()\n{','CExplosion::'+method+'()\n{\n    Gta2kResetReferenceExplosionFlares();\n    Gta2kResetFlyingPartTrails();')
        s='#include "FlyingPartTrails.h"\n'+s
        red='CPointLights::AddLight(CPointLights::LIGHT_POINT, explosion.m_vecPosition, CVector(0.0f, 0.0f, 0.0f), 15.0f, 1.0f, 0.0f, 0.0f, CPointLights::FOG_NONE, true);'
        s=once(s,red,'if(!Gta2kReferenceExplosionLightEnabled())'+red)
        # Preserve the physical blast and its lights. Reduce only the car's
        # lens sprites, whose large star/ring obscured the textured lobes.
        for old,new in (
            ('6.0f, 80.0f, gpCoronaTexture[0]', '(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?2.5f:6.0f), 80.0f, gpCoronaTexture[Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?1:0]'),
            ('8.0f, 80.0f, gpCoronaTexture[0]', '(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?3.0f:8.0f), 80.0f, gpCoronaTexture[Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?1:0]'),
            ('explosion.m_fRadius, 80.0f, gpCoronaTexture[7]', 'explosion.m_fRadius*(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM)?.25f:1.f), 80.0f, gpCoronaTexture[7]')):
            s=once(s,old,new)
        start=s.index('if (ExtendedTickCounter(FrEffects) & 1)',s.index('case EXPLOSION_CAR:',s.index('CExplosion::Update()')))
        end=s.index('\n\t\t\t\t} else if (ExtendedTick(FrEffects)',start)
        s=s[:start]+'if(!Gta2kReferenceExplosionLightEnabled()){\n'+s[start:end]+'\n                    }'+s[end:]
        # All successful explosion types share the independent elapsed-time
        # flare cache, including short-lived grenades, barrels and rockets.
        s=once(s,'\tTheCamera.CamShake(0.6f, pos.x, pos.y, pos.z);',
            '''    if(Gta2kReferenceFireProfile(PARTICLE_EXPLOSION_MEDIUM) && Distance(pos,TheCamera.GetPosition())<40.f){
        // Native mines have lens sprites but no fireball emitter. Give small
        // weapon blasts the same separated rising lobes as the car treatment.
        if(type==EXPLOSION_GRENADE || type==EXPLOSION_ROCKET || type==EXPLOSION_MINE){
            for(int lobe=0;lobe<2;++lobe)CParticle::AddParticle(PARTICLE_EXPLOSION_MEDIUM,pos,CVector(0,0,.05f),nil,2.f,colMedExpl);
            if(type==EXPLOSION_MINE)CParticle::AddParticle(PARTICLE_EXPLOSION_LFAST,pos,CVector(0,0,0),nil,5.5f,color);
        }
    }
\tGta2kStartReferenceExplosion((uintptr)&explosion+2,pos,lifetime);
\tTheCamera.CamShake(0.6f, pos.x, pos.y, pos.z);''')
        s=once(s,'CExplosion::Update()\n{','CExplosion::Update()\n{\n    Gta2kUpdateReferenceExplosionFlares();')
        start=s.index('#ifdef FIX_BUGS',s.index('CExplosion::AddExplosion('))
        end=s.index('#endif',start)+len('#endif')
        s=s[:start]+'if(!Gta2kReferenceExplosionLightEnabled()){\n'+s[start:end]+'\n    }'+s[end:]
        start=s.index('if (ExtendedTickCounter(FrEffects) & 1)',s.index('case EXPLOSION_BARREL:',s.index('CExplosion::Update()')))
        end=s.index('\n\t\t\t\tbreak;',start)
        s=s[:start]+'if(!Gta2kReferenceExplosionLightEnabled()){\n'+s[start:end]+'\n                }'+s[end:]
    elif name=='Fire.cpp':
        s='#include "ReferenceFire.h"\n'+s
        start=s.index('\t\tif (!m_pEntity) {',s.index('nRandNumber = m_nLightIntensity;'))
        end=s.index('\n\t} else {',start)
        s=s[:start]+'if(!Gta2kReferenceFireLight(m_vecPos,m_fStrength,nRandNumber/127.f)){\n'+s[start:end]+'\n        }'+s[end:]
    elif name=='Automobile.cpp':
        s='#include "AlphaSmoke.h"\n#include "ReferenceFire.h"\n'+s
        for call in (
            'CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, CVector(0.0f, 0.0f, 0.0f), nil, 0.5f)',
            'CParticle::AddParticle(PARTICLE_ENGINE_SMOKE2, damagePos, 0.2f*direction, nil, 0.0f)'):
            s=once(s,call+';','Gta2kPrepareAlphaEngineSmoke('+call+');')
        s=once(s,'\t\t// Blow up car after 5 seconds','\t\tGta2kReferenceFireLight(damagePos,.9f,.5f+.5f*Sin(CTimer::GetTimeInMilliseconds()*.025f));\n\t\t// Blow up car after 5 seconds')
    elif name=='Train.cpp':
        s+='''
#ifdef GTA2K_SOURCE_TESTING
void Gta2kGta3dTrainPosition(int station,bool departure){
    for(auto& announced:bTrainArrivalAnnounced)announced=false;
    EngineTrackPosition[0]=StationDist[station]-50;
    EngineTrackPosition[1]=0;
    ProcessTrainAnnouncements();
    if(departure){EngineTrackPosition[0]=StationDist[station]+5;ProcessTrainAnnouncements();}
}
#endif
'''
    return s
