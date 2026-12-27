"""Native scenery provider. Restrict changes to renderer queries, never gameplay distances."""
from .plugin_hooks import edit


def install(src):
    model = src / 'modelinfo/SimpleModelInfo.cpp'
    edit(model, ('CSimpleModelInfo::DeleteRwObject(void)\n{',
                 'CSimpleModelInfo::DeleteRwObject(void)\n{\n\textern void SceneryEvict(CSimpleModelInfo*);\n\tSceneryEvict(this);'))
    game = src / 'core/Game.cpp'
    edit(game, ('CWorld::ShutDown();', 'extern void SceneryReset();\n\tSceneryReset();\n\tCWorld::ShutDown();'))
    host = src.parent / 'plugins/SceneryHost.inc'
    host.rename(src / 'renderer/SceneryHost.inc')
    # Native alpha rendering performs a second lookup after visibility.
    # It must resolve the same mesh and fade interval as the opaque pass.
    edit(src/'rw/VisibilityPlugins.cpp',
         ('lodatm = mi->GetAtomicFromDistance(camdist - FADE_DISTANCE);',
          '''extern RpAtomic* SceneryFade(CSimpleModelInfo*,float,float&);
    float limit;
    lodatm = SceneryFade(mi,camdist-FADE_DISTANCE,limit);
    if(!lodatm)return atomic;'''),
         ('fadefactor = (mi->GetLargestLodDistance() - (camdist - FADE_DISTANCE))/FADE_DISTANCE;',
          'fadefactor = (limit - (camdist - FADE_DISTANCE))/FADE_DISTANCE;'))
    path = src / 'renderer/Renderer.cpp'
    text = path.read_text('latin1')
    # SimpleModelInfo already scales its cutoffs by the active camera.
    # Keep sector coverage, model requests and the big-building handoff in
    # sync with those cutoffs. Preserve the native minimum for wide views.
    text = text.replace('Gta2kBuildingLodDistance(LOD_DISTANCE)',
                        '(Gta2kBuildingLodDistance(LOD_DISTANCE)*Max(1.f,TheCamera.LODDistMultiplier))')
    text = text.replace('mi->GetAtomicFromDistance(', 'SceneryHost::select(mi,')
    text = text.replace('mi->GetLargestLodDistance()', 'SceneryHost::limit(mi)')
    text = text.replace('lodatm = SceneryHost::select(mi,camdist - FADE_DISTANCE);',
                        'lodatm = SceneryHost::select(mi,camdist - FADE_DISTANCE);\n\t\tif(!lodatm)lodatm=(RpAtomic*)ent->m_rwObject;')
    path.write_bytes(text.encode('latin1'))
    edit(path,
         ('SceneryHost::select(mi,Gta2kHorizonLodDistance(dist,SceneryHost::limit(mi)))',
          'SceneryHost::shell(mi,dist,ent)'),
         ('bool gbShowPedRoadGroups;', 'bool ScenerySetting(int);\n#include "SceneryHost.inc"\nbool gbShowPedRoadGroups;'),
         # Bind campaign visibility once, after preparation, for this scan only.
         ('CRenderer::ScanWorld(void)\n{', 'CRenderer::ScanWorld(void)\n{\n\tSceneryHost::prepare();\n#ifdef RNC_QA\n\tSceneryHost::drawn=0;\n#endif\n\tRe3WorldVisibilityScope visibility;'),
         ('STREAM_DISTANCE < dist && dist < SceneryHost::limit(mi)',
          'STREAM_DISTANCE < dist && !SceneryHost::range(mi) && dist < SceneryHost::limit(mi)'),
         ('ScanBigBuildingList(CWorld::GetBigBuildingList(LEVEL_GENERIC));',
          '''ScanBigBuildingList(CWorld::GetBigBuildingList(LEVEL_GENERIC));
            // The sector scan ends at the original model handoff. Visit only
            // uncovered static placements beyond it, without expanding the
            // cell walk for pedestrians, traffic, effects or physics.
            if(SceneryHost::enabled){
                auto* pool=CPools::GetBuildingPool();
                for(int slot:SceneryHost::buildings){
                    auto* ent=pool->GetSlot(slot);
                    if(!ent || !ent->bIsVisible || ent->m_scanCode==CWorld::GetCurrentScanCode())continue;
                    auto* base=CModelInfo::GetModelInfo(ent->GetModelIndex());
                    if(!base || !base->IsSimple())continue;
                    float radius=SceneryHost::range(static_cast<CSimpleModelInfo*>(base));
                    if(!radius || (ent->GetPosition()-ms_vecCameraPosition).MagnitudeSqr()>sq(radius+STREAM_DISTANCE+FADE_DISTANCE)
                       || !IsEntityCullZoneVisible(ent) || !ent->GetIsOnScreen())continue;
                    if(ms_nNoOfVisibleEntities>=NUMVISIBLEENTITIES-1)break;
                    const int vis=SetupEntityVisibility(ent);
                    if(vis==VIS_VISIBLE)InsertEntityIntoList(ent);
                    else if(vis==VIS_STREAMME && !CStreaming::ms_disableStreaming && CStreaming::ms_numModelsRequested<12)
                        CStreaming::RequestVisibleModel(*ent);
                }
            }'''))
    edit(src/'core/CollectionModMenu.cpp',
         ('#include "CollectionModMenu.h"','#include "CollectionModMenu.h"\nextern bool ScenerySetting(int);'),
         ('static bool startupVideosSkipped;', '''static bool sceneryEnabled;
static wchar* DrawScenery(bool*,bool){return TheText.Get(sceneryEnabled?"FEM_ON":"FEM_OFF");}
static void ToggleScenery(int8 action){
    if(action!=FEOPTION_ACTION_FOCUSLOSS)sceneryEnabled=ScenerySetting(!sceneryEnabled);
}
static bool startupVideosSkipped;'''),
         ('if (auto read = RncPlugin::resolve<bool(*)(const char*)>("SkipStartupVideos", "Enabled")) {',
          '''if(RncPlugin::available("scenery-lods")){
            sceneryEnabled=ScenerySetting(-1);
            AddAction("ML_LODS",DrawScenery,ToggleScenery);
        }
        if (auto read = RncPlugin::resolve<bool(*)(const char*)>("SkipStartupVideos", "Enabled")) {'''),
         ('if (std::strcmp(key, "ML_SKIP") == 0)', '''if (std::strcmp(key,"ML_LODS")==0) return Widen("SCENERY LODS", value);
    if (std::strcmp(key, "ML_SKIP") == 0)'''))
