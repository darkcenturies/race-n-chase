"""Native cutscene/object/audio consumers for the module-owned Darkel scenes."""
from pathlib import Path
from tools.source_val_campaign import one
from tools.source_darkel_missions import patch_darkel_missions
ROOT=Path(__file__).resolve().parents[1]


def patch(files):
    path='src/animation/CutsceneMgr.h';s=files[path].decode('utf8')
    s=one(s,'static void SetCutsceneAnim(const char *animName, CObject *pObject);','static void SetCutsceneAnim(const char *animName, CObject *pObject);\n\tstatic bool HasAnimation(const char* name);')
    files[path]=s.encode('utf8')
    path='src/animation/CutsceneMgr.cpp';s='#include "DarkelSceneHost.h"\n'+files[path].decode('utf8')
    s=one(s,'void\nCCutsceneMgr::SetCutsceneAnim(const char *animName, CObject *pObject)','bool\nCCutsceneMgr::HasAnimation(const char* name)\n{\n    return name && ms_animLoaded && ms_cutsceneAssociations.GetAnimation(name)!=nullptr;\n}\n\nvoid\nCCutsceneMgr::SetCutsceneAnim(const char *animName, CObject *pObject)')
    site='\tsprintf(gString, "%s.IFP", szCutsceneName);\n'
    s=one(s,site,site+'''    const auto authoredIfp=Re3DarkelCutsceneFile(gString);
    if(!authoredIfp.empty()){
        const int authored=CFileMgr::OpenFile(authoredIfp.c_str(),"rb");
        ms_animLoaded=false;
        if(authored){CAnimManager::LoadAnimFile(authored,false);CFileMgr::CloseFile(authored);ms_cutsceneAssociations.CreateAssociations(szCutsceneName);ms_animLoaded=true;}
    }else
''')
    site='\tsprintf(gString, "%s.DAT", szCutsceneName);\n'
    s=one(s,site,site+'''    const auto authoredCamera=Re3DarkelCutsceneFile(gString);
    if(!authoredCamera.empty()){
        const int authored=CFileMgr::OpenFile(authoredCamera.c_str(),"rb");
        if(authored){TheCamera.LoadPathSplines(authored);CFileMgr::CloseFile(authored);}
    }else
''')
    s=one(s,'\t\t\tDMAudio.PlayPreloadedCutSceneMusic();','\t\t\tif(!Re3DarkelCutsceneActive())DMAudio.PlayPreloadedCutSceneMusic();')
    files[path]=s.encode('utf8')
    # This native-only branch contains the complete retained spline safety
    # change: track validation, both interpolation clamps/short-span bounds,
    # and all four terminal marker bounds. Do not copy only its first guard.
    path='src/core/Cam.cpp'
    files[path]=patch_darkel_missions('Cam.cpp',files[path].decode('utf8')).encode('utf8')
    path='src/objects/CutsceneObject.cpp';s='#include "DarkelSceneHost.h"\n'+files[path].decode('utf8')
    site='CCutsceneObject::Render(void)\n{';s=one(s,site,site+'\n    Re3DarkelCutscenePose(this);\n    Re3DarkelCanePose(this);')
    s=one(s,'\tCObject::Render();','\tCObject::Render();\n    Re3DarkelCaneRender(this);\n    Re3DarkelCutsceneRestorePose(this);')
    files[path]=s.encode('utf8')
    path='src/renderer/Hud.cpp';s='#include "DarkelSceneHost.h"\n'+files[path].decode('utf8')
    for site in ('void CHud::Draw()\n{','void CHud::DrawAfterFade()\n{'):s=one(s,site,site+'\n    if(Re3DarkelCutsceneActive())return;')
    files[path]=s.encode('utf8')
    for path,site,condition in [('src/entities/Entity.cpp','CEntity::PreRender(void)\n{','IsObject() && ((CObject*)this)->bIsPickup'),('src/objects/Object.cpp','CObject::Render(void)\n{','bIsPickup')]:
        s='#include "DarkelSceneHost.h"\n'+files[path].decode('utf8');s=one(s,site,site+'\n    if(Re3DarkelCutsceneActive() && '+condition+')return;');files[path]=s.encode('utf8')
    path='src/core/main.cpp';s='#include "DarkelSceneHost.h"\n'+files[path].decode('utf8')
    site='Render2dStuffAfterFade(void)\n{';s=one(s,site,site+'\n    Re3DarkelCutsceneAudio();')
    s=one(s,'\tCGarages::PrintMessages();','\tRe3DarkelCutsceneDraw();\n\tif(!Re3DarkelCutsceneActive())CGarages::PrintMessages();');files[path]=s.encode('utf8')
    path='src/core/Game.cpp';s='#include "DarkelSceneHost.h"\n#include "DarkelRewardModelHost.h"\n'+files[path].decode('utf8')
    site='void CGame::ShutdownRenderWare(void)\n{';s=one(s,site,site+'\n    Re3DarkelSceneStop();\n    Re3DarkelRewardModelsReset();');files[path]=s.encode('utf8')
    for name in ('DarkelSceneService.h','DarkelSceneHost.h','DarkelSceneHost.cpp'):files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
