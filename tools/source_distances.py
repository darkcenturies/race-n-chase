"""Independent native population and projected-shadow distance controls."""
def one(s,old,new):
    if s.count(old)!=1:raise ValueError('Pinned distance source differs: '+old)
    return s.replace(old,new,1)

def patch_distances(name,s):
    if name=='CarCtrl.cpp':
        s='#include "PopulationRange.h"\n#include "DistanceControls.h"\n'+s
        s=one(s,'if (NumRandomCars < 30){','if (Gta2kVehicleSpawnScale>1 || NumRandomCars < 30){')
        s=one(s,'\t\t\tif (ExtendedTick(FrPedestrians))\n\t\t\t\tGenerateOneRandomCar();',
            '\t\t\tif (ExtendedTick(FrPedestrians)){\n\t\t\t\tGenerateOneRandomCar();\n\t\t\t\tif(Gta2kVehicleSpawnScale>1)GenerateOneRandomCar(true);\n\t\t\t}')
        s=one(s,'\t\t\tfor (int i = 0; i < 50; i++)\n\t\t\t\tGenerateOneRandomCar();',
            '\t\t\tfor (int i = 0; i < 50; i++){\n\t\t\t\tGenerateOneRandomCar();\n\t\t\t\tif(Gta2kVehicleSpawnScale>1)GenerateOneRandomCar(true);\n\t\t\t}')
        start=s.index('CCarCtrl::GenerateOneRandomCar()');end=s.index('CCarCtrl::',start+30)
        body=s[start:end]
        body=one(body,'CCarCtrl::GenerateOneRandomCar()','CCarCtrl::GenerateOneRandomCar(bool farPopulation)')
        # Distant sidewalk peds must not veto a traffic spawn ten metres away.
        # Retain the native vehicle clearance, then check peds against the
        # loaded vehicle's bounding sphere at its final road position below.
        body=one(body,'&colliding, 2, nil, false, true, true, false, false);',
            '&colliding, 2, nil, false, true, Gta2kPedSpawnScale<=1, false, false);')
        marker='\tfloat radiusToTest = pVehicleModel->GetColModel()->boundingSphere.radius;'
        body=one(body,marker,marker+'''
    if(Gta2kPedSpawnScale>1){
        CWorld::FindObjectsKindaColliding(pVehicle->GetPosition(),radiusToTest,true,&colliding,2,nil,false,false,true,false,false);
        if(colliding){delete pVehicle;return;}
    }
''')
        gate_start=body.index('\tif (NumRandomCars >=')
        gate_end=body.index('\tCWanted* pWanted',gate_start)
        original=body[gate_start:gate_end]
        body=body[:gate_start]+'''    if(Gta2kVehicleSpawnScale>1){
        if(!Gta2kVehiclePopulationAllowed(pPlayer->m_nTrafficMultiplier*CarDensityMultiplier*CIniFile::CarNumberMultiplier,farPopulation))return;
    }else{
'''+original+'''        if(Gta2kPedSpawnScale>1 && !Gta2kVehiclePopulationAllowed(pPlayer->m_nTrafficMultiplier*CarDensityMultiplier*CIniFile::CarNumberMultiplier,false))return;
    }
'''+body[gate_end:]
        marker='\tif (!ThePaths.NewGenerateCarCreationCoors('
        body=one(body,marker,'''    if(farPopulation && carClass==COPS)return;
    const float gta2kSpawnScale=farPopulation?CGeneral::GetRandomNumberInRange(1.f,Gta2kVehicleDistance(1)):1;
    if(farPopulation){
        preferredDistance=Max(preferredDistance,120.f*TheCamera.GenerationDistMultiplier);
        angleLimit=.707f;invertAngleLimitTest=true;
    }
    preferredDistance*=gta2kSpawnScale;
'''+marker)
        body=one(body,'ThePaths.TestCoorsCloseness(vecTargetPos, false, spawnPosition)',
            'ThePaths.TestCoorsCloseness(vecTargetPos, false, spawnPosition,gta2kSpawnScale)')
        gate_start=body.index('CVisibilityPlugins::SetClumpAlpha(pVehicle->GetClump(), 0);')
        gate_end=body.index('CVehicleModelInfo* pVehicleModel',gate_start)
        gates=body[gate_start:gate_end]
        for value in ('50','130','110','90'):
            # Only generation acceptance gates, never driving/collision radii.
            import re
            gates=re.sub(r'\b'+value+r'\.0f\b', '('+value+'.0f*gta2kSpawnScale)',gates)
        gates=one(gates,'(50.0f*gta2kSpawnScale)',
            '(farPopulation?130.f*gta2kSpawnScale*TheCamera.GenerationDistMultiplier:50.f)')
        body=body[:gate_start]+gates+body[gate_end:]
        body=body.replace('return;','{GTA2K_POP_TRACE(farPopulation,__LINE__);return;}')
        at=body.rfind('\n}')
        body=body[:at]+'\n    GTA2K_POP_TRACE(farPopulation,0);'+body[at:]
        s=s[:start]+body+s[end:]
        start=s.index('CCarCtrl::PossiblyRemoveVehicle(');end=s.index('CCarCtrl::',start+35)
        body=s[start:end]
        body=one(body,'float threshold = 50.0f;','float threshold = Gta2kVehicleDistance(50.0f);')
        body=one(body,'threshold = 130.0f * TheCamera.GenerationDistMultiplier;',
            'threshold = Gta2kVehicleDistance(130.0f) * TheCamera.GenerationDistMultiplier;')
        # The secondary five-second off-screen cleanup otherwise immediately
        # removes distant ambient traffic even inside the new retention band.
        body=one(body,'Magnitude2D() > 25.0f &&',
            'Magnitude2D() > (Gta2kVehicleSpawnScale>1?Gta2kVehicleDistance(130.f)*TheCamera.GenerationDistMultiplier:25.f) &&')
        s=s[:start]+body+s[end:]
        s=one(s,'''if (NumFiretrucksOnDuty + NumAmbulancesOnDuty + NumParkedCars + NumMissionCars +
\t\tNumLawEnforcerCars + NumRandomCars > MaxNumberOfCarsInUse)''',
            'if (Gta2kVehicleDispatchCount() > MaxNumberOfCarsInUse)')
    elif name=='Population.cpp':
        s='#include "PopulationRange.h"\n#include "DistanceControls.h"\n'+s
        s=one(s,'float pcdm = PedCreationDistMultiplier();','float pcdm = Gta2kPedNativeMultiplier();')
        marker='\t\t\t\t\tpcdm * (MIN_CREATION_DIST + CREATION_RANGE) * OFFSCREEN_CREATION_MULT);'
        s=one(s,marker,marker+'\n                Gta2kGenerateDistantPeds(pcdm);')
        s=one(s,'''\t\tAddToPopulation(10.0f, PedCreationDistMultiplier() * (MIN_CREATION_DIST + CREATION_RANGE),
\t\t\t10.0f, PedCreationDistMultiplier() * (MIN_CREATION_DIST + CREATION_RANGE));''','''        AddToPopulation(10.f,Gta2kPedNativeMultiplier()*(MIN_CREATION_DIST+CREATION_RANGE),
            10.f,Gta2kPedNativeMultiplier()*(MIN_CREATION_DIST+CREATION_RANGE));
        Gta2kGenerateDistantPeds(Gta2kPedNativeMultiplier());''')
        s=one(s,'CPopulation::AddToPopulation(float minDist, float maxDist, float minDistOffScreen, float maxDistOffScreen)',
            'CPopulation::AddToPopulation(float minDist, float maxDist, float minDistOffScreen, float maxDistOffScreen,bool farPopulation)')
        s=one(s,'\t\t\taddCop = true;','\t\t\tif(farPopulation)return;\n\t\t\taddCop = true;')
        s=one(s,'minDist = PedCreationDistMultiplier() * MIN_CREATION_DIST;','minDist = Gta2kPedNativeMultiplier() * MIN_CREATION_DIST;')
        s=one(s,'maxDist = PedCreationDistMultiplier() * (MIN_CREATION_DIST + CREATION_RANGE);','maxDist = Gta2kPedNativeMultiplier() * (MIN_CREATION_DIST + CREATION_RANGE);')
        s=one(s,'\tif (ms_nTotalPeds < maxPossiblePedsForArea || addCop) {','''    const bool gta2kAllowed=(Gta2kPedSpawnScale>1 || Gta2kVehicleSpawnScale>1)?
        Gta2kPedPopulationAllowed(maxPossiblePedsForArea,farPopulation):ms_nTotalPeds<maxPossiblePedsForArea;
    if (gta2kAllowed || addCop) {''')
        s=one(s,'\t\tif (!addCop && m_AllRandomPedsThisType > PEDTYPE_PLAYER1)',
            '\t\tif(farPopulation && pedTypeToAdd==PEDTYPE_COP)return;\n\t\tif (!addCop && m_AllRandomPedsThisType > PEDTYPE_PLAYER1)')
        s=one(s,'CCarCtrl::NumRandomCars >= playerInfo->m_nTrafficMultiplier * CCarCtrl::CarDensityMultiplier',
            'Gta2kVehicleAmbientCount() >= playerInfo->m_nTrafficMultiplier * CCarCtrl::CarDensityMultiplier')
        s=one(s,'''CCarCtrl::NumFiretrucksOnDuty + CCarCtrl::NumAmbulancesOnDuty + CCarCtrl::NumParkedCars
\t\t\t\t+ CCarCtrl::NumMissionCars + CCarCtrl::NumLawEnforcerCars + CCarCtrl::NumRandomCars >= CCarCtrl::MaxNumberOfCarsInUse''',
            'Gta2kVehicleDispatchCount() >= CCarCtrl::MaxNumberOfCarsInUse')
        s=one(s,'if (PedCreationDistMultiplier() * MIN_CREATION_DIST > (generatedCoors - playerCentreOfWorld).Magnitude2D())',
            'if (Gta2kPedNativeMultiplier() * MIN_CREATION_DIST > (generatedCoors - playerCentreOfWorld).Magnitude2D())')
        start=s.index('CPopulation::PedCreationDistMultiplier()');end=s.index('CPopulation::',start+45)
        body=s[start:end]
        body=one(body,'return 1.0f;','return Gta2kPedDistance(1.0f);')
        body=one(body,'return Clamp(vehSpeed - 0.1f + 1.0f, 1.0f, 1.5f);',
            'return Gta2kPedDistance(Clamp(vehSpeed - 0.1f + 1.0f, 1.0f, 1.5f));')
        s=s[:start]+body+s[end:]
    elif name=='config.h':
        # Walkers and vehicle occupants share this pool. Both extended ranges
        # at high density otherwise exhaust the driver reserve. Keep the
        # replay packet's uint8 ped indices valid (slots 0 through 255).
        s=one(s,'NUMPEDS = 140,','NUMPEDS = 256,')
    elif name=='CarCtrl.h':
        s=one(s,'static void GenerateOneRandomCar(void);','static void GenerateOneRandomCar(bool farPopulation=false);')
    elif name=='Population.h':
        s=one(s,'static void AddToPopulation(float, float, float, float);','static void AddToPopulation(float, float, float, float,bool farPopulation=false);')
    elif name=='PathFind.h':
        s=one(s,'bool TestCoorsCloseness(CVector target, uint8 type, CVector start);',
            'bool TestCoorsCloseness(CVector target, uint8 type, CVector start,float creationScale=1);')
    elif name=='PathFind.cpp':
        start=s.index('CPathFind::TestCoorsCloseness(');end=s.index('\nvoid\nCPathFind::',start)
        body=s[start:end]
        body=one(body,'CVector start)','CVector start,float creationScale)')
        if body.count('dist < 160.0f')!=2:raise ValueError('Pinned traffic route limits differ')
        body=body.replace('dist < 160.0f','dist < 160.0f*creationScale')
        s=s[:start]+body+s[end:]
    elif name=='VisibilityPlugins.cpp':
        s='#include "DistanceControls.h"\n'+s
        s=one(s,'#include "common.h"','#include "common.h"\n#ifdef GTA2K_SOURCE_TESTING\nvoid SourcePopulationAtomicRendered(RpAtomic*);\n#endif')
        s=one(s,'DefaultRenderCB_pushid(RpAtomic *atomic)\n{','DefaultRenderCB_pushid(RpAtomic *atomic)\n{\n#ifdef GTA2K_SOURCE_TESTING\n    SourcePopulationAtomicRendered(atomic);\n#endif')
        s=one(s,'#define VEHICLE_LODDIST_MULTIPLIER (TheCamera.GenerationDistMultiplier)',
            '#define VEHICLE_LODDIST_MULTIPLIER (Gta2kVehicleLodDistance(TheCamera.GenerationDistMultiplier))')
        s=one(s,'sq(TheCamera.LODDistMultiplier * 20.0f);','sq(Gta2kVehicleLodDistance(TheCamera.LODDistMultiplier * 20.0f));')
        for value in ('25','60','70'):
            function='Gta2kPedLodDistance' if value=='25' else 'Gta2kPedVisibleDistance'
            s=one(s,'sq('+value+'.0f * TheCamera.LODDistMultiplier);',
                'sq('+function+'('+value+'.0f) * TheCamera.LODDistMultiplier);')
        # Far ambient traffic can use its low-detail mesh after the selected
        # handoff. Do not discard it at the original whole-clump cutoff.
        s=one(s,'if (ms_vehicleLod1Dist < GetDistanceSquaredFromCamera(frame))',
            'if (sq(Gta2kVehicleVisibleDistance(90.f)*TheCamera.GenerationDistMultiplier) < GetDistanceSquaredFromCamera(frame))')
        # Wheels are simple models: cancel their building multiplier so only
        # the vehicle slider controls their detail handoff.
        s=one(s,'mi->GetAtomicFromDistance(len * TheCamera.LODDistMultiplier / VEHICLE_LODDIST_MULTIPLIER)',
            'mi->GetAtomicFromDistance(Gta2kBuildingLodDistance(len) * TheCamera.LODDistMultiplier / VEHICLE_LODDIST_MULTIPLIER)')
    elif name=='SimpleModelInfo.cpp':
        s='#include "DistanceControls.h"\n'+s
        s=s.replace('m_lodDistances[i] * TheCamera.LODDistMultiplier','Gta2kBuildingLodDistance(m_lodDistances[i]) * TheCamera.LODDistMultiplier')
        s=one(s,'return m_lodDistances[2] * TheCamera.LODDistMultiplier;',
            'return Gta2kBuildingLodDistance(m_lodDistances[2]) * TheCamera.LODDistMultiplier;')
        s=one(s,'return d * TheCamera.LODDistMultiplier;',
            'return Gta2kBuildingLodDistance(d) * TheCamera.LODDistMultiplier;')
        # Related-model thresholds are stored unscaled. Never bake the current
        # setting into a model at load time and then multiply it a second time.
        s=one(s,'related->GetLargestLodDistance()/TheCamera.LODDistMultiplier',
            'related->GetLargestLodDistance()/Gta2kBuildingLodDistance(TheCamera.LODDistMultiplier)')
    elif name=='Renderer.cpp':
        s='#include "DistanceControls.h"\n'+s
        s=s.replace('LOD_DISTANCE + STREAM_DISTANCE','Gta2kBuildingLodDistance(LOD_DISTANCE) + STREAM_DISTANCE')
        s=s.replace(' * LOD_DISTANCE/f',' * Gta2kBuildingLodDistance(LOD_DISTANCE)/f')
        s=s.replace('if(f > LOD_DISTANCE)','if(f > Gta2kBuildingLodDistance(LOD_DISTANCE))')
    elif name=='Ped.cpp':
        s='#include "DistanceControls.h"\n'+s
        s=one(s,'SQR(25.0f * TheCamera.LODDistMultiplier)',
            'SQR(Gta2kPedLodDistance(25.0f) * TheCamera.LODDistMultiplier)')
    elif name=='Shadows.cpp':
        s='#include "DistanceControls.h"\n'+s
        for value in ('18','27','26'):
            s=one(s,'float fDrawDistance = '+value+'.0f;','float fDrawDistance = Gta2kShadowDistance('+value+'.0f);')
        start=s.index('CShadows::StoreStaticShadow(')
        marker='\tASSERT(pPosn != NULL);'
        at=s.index(marker,start)
        s=s[:at]+'\tfDrawDistance=Gta2kShadowDistance(fDrawDistance);\n'+s[at:]
    elif name=='MenuScreensCustom.cpp':
        s='#include "DistanceControls.h"\n#include "GraphicsTweaks.h"\n'+s
        marker='\t\tDENSITY_SLIDERS\n'
        if s.count(marker)!=2:raise ValueError('Pinned density menu differs')
        s=s.replace(marker,marker+'''        MENUACTION_CFO_SLIDER,"FM_VSPD",{new CCFOSlider(&Gta2kVehicleSpawnScale,nil,nil,1.f,3.f,Gta2kDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_PSPD",{new CCFOSlider(&Gta2kPedSpawnScale,nil,nil,1.f,3.f,Gta2kDistancesChanged)},
''')
        marker='        MENUACTION_CFO_SELECT,"FM_SHAD"'
        at=s.index(marker)
        s=s[:at]+'''        MENUACTION_CFO_SLIDER,"FM_SDST",{new CCFOSlider(&Gta2kShadowScale,nil,nil,1.f,8.f,Gta2kDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_VDST",{new CCFOSlider(&Gta2kGraphics.farClipMultiplier,nil,nil,.1f,10.f,Gta2kGraphicsDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_FGST",{new CCFOSlider(&Gta2kGraphics.fogStartMultiplier,nil,nil,0.f,10.f,Gta2kGraphicsDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_FGEN",{new CCFOSlider(&Gta2kGraphics.fogEndMultiplier,nil,nil,.1f,10.f,Gta2kGraphicsDistancesChanged)},
'''+s[at:]
        import re
        s,count=re.subn(r'^\s*MENUACTION_DRAWDIST,[^\n]*\n', '''        MENUACTION_CFO_SLIDER,"FM_BLOD",{new CCFOSlider(&Gta2kBuildingLodScale,nil,nil,1.f,3.f,Gta2kDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_CLOD",{new CCFOSlider(&Gta2kVehicleLodScale,nil,nil,1.f,3.f,Gta2kDistancesChanged)},
        MENUACTION_CFO_SLIDER,"FM_PLOD",{new CCFOSlider(&Gta2kPedLodScale,nil,nil,1.f,3.f,Gta2kDistancesChanged)},
''',s,flags=re.M)
        if count!=2:raise ValueError('Pinned native detail menu differs')
        for name,graphics in (('Graphics','true'),('Display','false')):
            marker='void RestoreDef'+name+'(int8 action) {'
            s=one(s,marker,marker+'\n    if(action==FEOPTION_ACTION_SELECT)Gta2kDistanceDefaults('+graphics+');')
    elif name=='Frontend.h':
        s=one(s,'NUM_MENUROWS = 18,','NUM_MENUROWS = 32,')
    return s
