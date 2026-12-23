"""Extend the native skyline without multiplying detailed model distances."""
def one(s,old,new):
    if s.count(old)!=1:raise ValueError('Pinned horizon source differs: '+old)
    return s.replace(old,new,1)

def patch_horizon(name,s):
    if name=='Timecycle.cpp':
        s='#include "Horizon.h"\n'+s
        marker='\tm_nCurrentFogColourRed ='
        at=s.index(marker,s.index('m_fCurrentFarClip = INTERP(m_fFarClip)'))
        s=s[:at]+'\tm_fCurrentFarClip = Gta2kHorizonClip(m_fCurrentFarClip);\n'+s[at:]
    elif name=='Renderer.cpp':
        s='#include "Horizon.h"\n'+s
        at=s.index('CRenderer::SetupBigBuildingVisibility(CEntity *ent)')
        end=s.index('CRenderer::ConstructRenderList',at)
        body=one(s[at:end],'\tRpAtomic *a = mi->GetAtomicFromDistance(dist);',
            '\tRpAtomic *a = mi->GetAtomicFromDistance(Gta2kHorizonLodDistance(dist,mi->GetLargestLodDistance()));')
        body=one(body,'\tif(a){','\tif(a){\n\t\tent->bDistanceFade = false;')
        body=one(body,'\t\treturn VIS_VISIBLE;\n\t}',
            '\n#ifdef GTA2K_SOURCE_TESTING\n\t\tGta2kHorizonProbeVisible(dist,mi->GetLargestLodDistance());\n#endif\n\t\treturn VIS_VISIBLE;\n\t}')
        s=s[:at]+body+s[end:]
        at=s.index('CRenderer::ScanWorld(void)');end=s.index('CRenderer::',at+20)
        body=one(s[at:end],'float f = RwCameraGetFarClipPlane(TheCamera.m_pRwCamera);',
            'float f = Gta2kDetailScanClip(RwCameraGetFarClipPlane(TheCamera.m_pRwCamera),LOD_DISTANCE + STREAM_DISTANCE);')
        body=one(body,'CRenderer::ScanWorld(void)\n{',
            'CRenderer::ScanWorld(void)\n{\n#ifdef GTA2K_SOURCE_TESTING\n\tGta2kHorizonProbeReset();\n#endif')
        body=one(body,'\tm_loadingPriority = false;', '''\tm_loadingPriority = false;
    // The legacy triangle starts at the camera's XY position. If the view
    // contains the downward vertical axis, visible ground also lies behind
    // that point. Scan all four projected corners, then let the native
    // per-entity frustum/distance checks reject conservative candidates.
    if(cammatrix->at.z < 0 &&
       cammatrix->at.x*cammatrix->at.x+cammatrix->at.y*cammatrix->at.y <
       cammatrix->at.z*cammatrix->at.z*vw.y*vw.y){
        CRect ground;ground.ContainPoint(vectors[CORNER_CAM]);
        for(int corner=CORNER_FAR_TOPLEFT;corner<=CORNER_FAR_BOTLEFT;++corner){
            CVector point=vectors[corner];
            if(point.z < -100.f && vectors[CORNER_CAM].z > -100.f)
                LimitFrustumVector(point,vectors[CORNER_CAM],-100.f);
            ground.ContainPoint(point);
        }
        const int x1=Max(0,CWorld::GetSectorIndexX(ground.left));
        const int x2=Min(NUMSECTORS_X-1,CWorld::GetSectorIndexX(ground.right));
        const int y1=Max(0,CWorld::GetSectorIndexY(ground.top));
        const int y2=Min(NUMSECTORS_Y-1,CWorld::GetSectorIndexY(ground.bottom));
        for(int x=x1;x<=x2;++x)for(int y=y1;y<=y2;++y)
            ScanSectorList(CWorld::GetSector(x,y)->m_lists);
    }
''')
        s=s[:at]+body+s[end:]
        s=s.replace('CMenuManager::m_PrefsIslandLoading ==',
            'Gta2kHorizonIslandLoading(CMenuManager::m_PrefsIslandLoading) ==')
    elif name=='WaterLevel.cpp':
        s='#include "Horizon.h"\n'+s
        s=one(s,'float fHugeSectorMaxRenderDist    = _GetWaterDrawDist();',
            'float fHugeSectorMaxRenderDist    = Gta2kHorizonWaterDistance(_GetWaterDrawDist());')
    elif name=='Plane.cpp':
        # A missing optional LOD must never delete the only aircraft mesh.
        # This also retries a real LOD that was temporarily unavailable.
        s=one(s,'if(m_isFarAway){\n\t\t// Switch to LOD model',
            'if(m_isFarAway && mi->m_planeLodId != -1){\n\t\t// Switch to LOD model')
        s=one(s,'if(m_rwObject && RwObjectGetType(m_rwObject) == rpCLUMP){\n\t\t\tDeleteRwObject();\n\t\t\tif(mi->m_planeLodId != -1){',
            'if(!m_rwObject || RwObjectGetType(m_rwObject) == rpCLUMP){\n\t\t\tCStreaming::RequestModel(mi->m_planeLodId, STREAMFLAGS_DEPENDENCY);\n\t\t\tif(CStreaming::HasModelLoaded(mi->m_planeLodId)){\n\t\t\t\tDeleteRwObject();')
    elif name=='Streaming.cpp':
        s='#include "Horizon.h"\n'+s
        # Scope the override to this file. Other island-loading consumers keep
        # the user's collision/loading preference unchanged.
        marker='#include "Frontend.h"'
        s=one(s,marker,marker+'''
#ifdef NO_ISLAND_LOADING
#undef ISLAND_LOADING_IS
#undef ISLAND_LOADING_ISNT
#define ISLAND_LOADING_IS(p) if(Gta2kHorizonIslandLoading(CMenuManager::m_PrefsIslandLoading)==CMenuManager::ISLAND_LOADING_##p)
#define ISLAND_LOADING_ISNT(p) if(Gta2kHorizonIslandLoading(CMenuManager::m_PrefsIslandLoading)!=CMenuManager::ISLAND_LOADING_##p)
#endif
''')
        s=s.replace('CMenuManager::m_PrefsIslandLoading !=',
            'Gta2kHorizonIslandLoading(CMenuManager::m_PrefsIslandLoading) !=')
        s=s.replace('CMenuManager::m_PrefsIslandLoading ==',
            'Gta2kHorizonIslandLoading(CMenuManager::m_PrefsIslandLoading) ==')
    elif name=='MenuScreensCustom.cpp':
        s='#include "Horizon.h"\n'+s
        marker='static const char* gta2kShadowChoices[]='
        at=s.index(marker)
        s=s[:at]+'static const char* gta2kHorizonChoices[]={"FM_HNOR","FM_HEXT","FM_HMAP"};\n'+s[at:]
        marker='        MENUACTION_CFO_SELECT,"FM_SHAD"'
        at=s.index(marker)
        s=s[:at]+'        MENUACTION_CFO_SELECT,"FM_HOR",{new CCFOSelect(&Gta2kHorizonMode,nil,nil,gta2kHorizonChoices,3,false,Gta2kHorizonChanged)},\n'+s[at:]
        marker='void RestoreDefGraphics(int8 action) {'
        s=one(s,marker,marker+'\n    if(action==FEOPTION_ACTION_SELECT){auto before=Gta2kHorizonMode;Gta2kHorizonMode=0;Gta2kHorizonChanged(before,0);}')
    return s
