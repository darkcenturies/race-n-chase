"""Native player/preview lifecycle and module-provided appearance catalogue.

Run after source_val_characters/source_val_rigs. Asset selection, labels,
availability and preview policy live in AppearanceService, not this adapter.
"""
from pathlib import PurePosixPath
from tools.patch_character_rigs import replace_once
from tools import source_player_setup, source_cutscene_skins


RENAMES = {
    'StockSkin.h': 'AppearanceHost.h',
    'PlayerPreview.h': 'PreviewHost.h',
    'Gta2kBuiltinSkin': 'Re3AppearanceBuiltin',
    'Gta2kLoadBuiltinSkin': 'Re3AppearanceLoadTexture',
    'Gta2kCreatePlayerAppearance': 'Re3AppearanceCreate',
    'Gta2kDestroyPlayerAppearance': 'Re3AppearanceDestroy',
    'Gta2kRefreshPlayerAppearance': 'Re3AppearanceRefreshPreview',
    'Gta2kStartPlayerPreview': 'Re3PreviewStart',
    'Gta2kUpdatePlayerPreview': 'Re3PreviewUpdate',
    'Gta2kSetPlayerAppearance': 'Re3AppearanceSetPlayer',
    'Gta2kCreateCutscenePlayerAppearance': 'Re3AppearanceCutscenePlayer',
    'Gta2kCreateOpeningAccomplice': 'Re3AppearanceOpeningAccomplice',
    'Gta2kAttachOpeningShotgun': 'Re3AppearanceOpeningWeapon',
    'ExtendedCutsceneCloneScope': 'Re3CharacterCloneScope',
}


def catalogue(source):
    source = replace_once(source, '#include "common.h"', '#include "common.h"\n#include "AppearanceHost.h"\n#include <vector>\n#include <algorithm>')
    start = source.index('CMenuManager::DrawPlayerSetupScreen()')
    end = source.index('\nint\nCMenuManager::FadeIn(', start)
    body = source[start:end].replace('new tSkinInfo;', 'new tSkinInfo{};')
    marker = '\t\tm_pSelectedSkin->nextSkin = nil;\n\n\t\tWIN32_FIND_DATA FindFileData;'
    body = replace_once(body, marker, '''        m_pSelectedSkin->nextSkin=nil;
        Re3AppearanceChoice choice{};
        for(unsigned index=0;Re3AppearanceReadChoice(index,choice);++index){
            if(!choice.visible || !strcmp(choice.key,DEFAULT_SKIN_NAME) || !Re3AppearanceBuiltin(choice.key))continue;
            if(choice.selectable && !Re3AppearanceAvailable(choice.key))continue;
            m_pSelectedSkin->nextSkin=new tSkinInfo{};
            m_pSelectedSkin=m_pSelectedSkin->nextSkin;
            m_pSelectedSkin->skinId=nextSkinId++;
            strncpy(m_pSelectedSkin->skinNameOriginal,choice.key,sizeof(m_pSelectedSkin->skinNameOriginal)-1);
            strncpy(m_pSelectedSkin->skinNameDisplayed,choice.label,sizeof(m_pSelectedSkin->skinNameDisplayed)-1);
        }

\t\tWIN32_FIND_DATA FindFileData;''')
    marker = '\t\tfor (int i = 1; handle != INVALID_HANDLE_VALUE && i; i = FindNextFile(handle, &FindFileData)) {'
    body = replace_once(body, marker, marker + '''
            char logical[MAX_PATH]{};strncpy(logical,FindFileData.cFileName,sizeof(logical)-1);
            const auto length=strlen(logical);if(length>=4)logical[length-4]=0;
            Re3AppearanceChoice fileChoice{};
            if(Re3AppearanceDescribe(logical,fileChoice)&&!fileChoice.visible)continue;''')
    marker = '\t\t\t// Drop extension'
    body = replace_once(body, marker, '''            if(Re3AppearanceBuiltin(m_pSelectedSkin->skinNameOriginal))continue;
''' + marker)
    body = replace_once(body, '\t\tOutputDebugString("Finished enumerating skin files.");', '''        std::vector<tSkinInfo*> ordered;
        for(auto* skin=m_pSkinListHead.nextSkin;skin;skin=skin->nextSkin){
            Re3AppearanceChoice description{};
            if(Re3AppearanceDescribe(skin->skinNameOriginal,description))
                strncpy(skin->skinNameDisplayed,description.label,sizeof(skin->skinNameDisplayed)-1);
            ordered.push_back(skin);
        }
        std::stable_sort(ordered.begin(),ordered.end(),[](const tSkinInfo* a,const tSkinInfo* b){
            Re3AppearanceChoice first{},second{};
            Re3AppearanceDescribe(a->skinNameOriginal,first);Re3AppearanceDescribe(b->skinNameOriginal,second);
            return first.order==second.order?strcasecmp(a->skinNameDisplayed,b->skinNameDisplayed)<0:first.order<second.order;
        });
        m_pSkinListHead.nextSkin=ordered.empty()?nil:ordered.front();m_nSkinsTotal=int(ordered.size());
        for(size_t i=0;i<ordered.size();++i){ordered[i]->skinId=int(i);ordered[i]->nextSkin=i+1<ordered.size()?ordered[i+1]:nil;}
        m_nSelectedListRow=(std::max)(0,(std::min)(m_nSelectedListRow,m_nSkinsTotal-1));
        m_nFirstVisibleRowOnList=(std::max)(0,(std::min)(m_nFirstVisibleRowOnList,m_nSkinsTotal-MAX_VISIBLE_LIST_ROW));
\t\tOutputDebugString("Finished enumerating skin files.");''')
    # The copied module descriptor controls selectability for every native path.
    # Only a row owns a skin. The later hover check covers the entire list,
    # after iteration has advanced m_pSelectedSkin past the last entry.
    row_mouse_test = '\n\t\t\tif (m_nMousePosX > MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT)'
    body = replace_once(body, row_mouse_test, row_mouse_test.replace(
        'if (', 'if (Re3AppearanceSelectable(m_pSelectedSkin->skinNameOriginal) && '))
    body = body.replace('if (orderInVisibles == m_nSelectedListRow - m_nFirstVisibleRowOnList)',
                        'if (Re3AppearanceSelectable(m_pSelectedSkin->skinNameOriginal) && orderInVisibles == m_nSelectedListRow - m_nFirstVisibleRowOnList)')
    body = body.replace('static int lastSelectedSkin = -1;', '')
    body = body.replace('if (m_nSelectedListRow != lastSelectedSkin)', 'if (strcmp(m_aSkinName,m_pSelectedSkin->skinNameOriginal))')
    body = body.replace('lastSelectedSkin = m_nSelectedListRow;', '')
    source = source[:start] + body + source[end:]
    marker = '\tbool SkinFound = false;'
    source = replace_once(source, marker, '''    if(!Re3AppearanceSelectable(m_PrefsSkinFile))strcpy(m_PrefsSkinFile,DEFAULT_SKIN_NAME);
    if(!Re3AppearanceSelectable(m_aSkinName))strcpy(m_aSkinName,DEFAULT_SKIN_NAME);
\tbool SkinFound=Re3AppearanceBuiltin(m_PrefsSkinFile)&&Re3AppearanceAvailable(m_PrefsSkinFile);''')
    source = source.replace('strcpy(m_PrefsSkinFile, m_aSkinName);',
                            'if(!Re3AppearanceSelectable(m_aSkinName))return;\n\t\t\t\tstrcpy(m_PrefsSkinFile, m_aSkinName);')
    return source


def patch(files):
    names = {'PlayerSkin.cpp','VisibilityPlugins.cpp','Ped.cpp','PlayerInfo.cpp',
             'CutsceneObject.h','CutsceneObject.cpp','CutsceneHead.cpp','CutsceneMgr.cpp',
             'ClumpModelInfo.cpp','Frontend.cpp','Script4.cpp'}
    for path, data in tuple(files.items()):
        name = PurePosixPath(path).name
        if name not in names:
            continue
        source = data.decode('latin1')
        if name == 'Script4.cpp':
            source = '#include "AppearanceHost.h"\nstatic int re3OpeningDress = -1;\n' + source
            source = replace_once(source, '\t\tint mi = pPed->GetModelIndex();\n\t\tpPed->DeleteRwObject();', '''        if(pPed->IsPlayer())re3OpeningDress=!strncmp(name,"playerp",KEY_LENGTH_IN_SCRIPT)?1:!strncmp(name,"player",KEY_LENGTH_IN_SCRIPT)?0:-1;
\t\tint mi = pPed->GetModelIndex();
\t\tpPed->DeleteRwObject();''')
            source = replace_once(source, '\t\tpPed->SetModelIndex(mi);\n\t\tCWorld::Add(pPed);', '''\t\tpPed->SetModelIndex(mi);
        if(pPed->IsPlayer() && re3OpeningDress>=0){
            const char* skin=re3OpeningDress?"$$rdclaude":CWorld::Players[CWorld::PlayerInFocus].m_aSkinName;
            Re3AppearanceSetPlayer(pPed,skin);re3OpeningDress=-1;
        }
\t\tCWorld::Add(pPed);''')
        elif name == 'PlayerSkin.cpp':
            source = source_player_setup.patch_skin_texture(source)
            source = source.replace('gta2kSkinEditing=true;', '''gta2kSkinEditing=true;
    if(!Re3AppearanceActive()){
        LoadPlayerDff();
        if(gpPlayerClump)RpClumpForAllAtomics(gpPlayerClump,CClumpModelInfo::SetAtomicRendererCB,(void*)CVisibilityPlugins::RenderPlayerCB);
    }''')
            source = source.replace('if(!gta2kSkinEditing)return true;', 'if(!gta2kSkinEditing||!Re3AppearanceActive())return true;')
            start = source.index('#ifdef PS2_LIKE_MENU\n    const auto viewWindow=')
            end = source.index('#endif',start)+len('#endif')
            source = source[:start] + '''const auto viewWindow=RwCameraGetViewWindow(Scene.camera);
    const RwV3d pos=Re3PreviewPosition(gpPlayerClump,viewWindow->x,viewWindow->y);''' + source[end:]
            source = source.replace('#include "Gta2kSettings.h"\n','')
            source = replace_once(source, 'RpClumpRender(gpPlayerClump);', 'Re3PreviewRender(gpPlayerClump);')
        elif name in {'VisibilityPlugins.cpp','Ped.cpp','PlayerInfo.cpp'}:
            source = source_player_setup.patch_player_model(name,source)
        elif name == 'ClumpModelInfo.cpp':
            source = '#include "AppearanceHost.h"\n' + source
            source = replace_once(source, '\tRpClump *clone = Re3CharacterCloneCutscene(m_clump, GetModelName());',
                                  '\tRpClump *clone=Re3AppearanceDefaultActor(GetModelName());\n\tif(!clone)clone=Re3CharacterCloneCutscene(m_clump, GetModelName());')
        elif name == 'Frontend.cpp':
            source = catalogue(source)
        else:
            source = source_cutscene_skins.patch(name,source.replace('Re3CharacterCloneScope','ExtendedCutsceneCloneScope'))
        if name == 'CutsceneObject.cpp':
            source = replace_once(source, 'CCutsceneObject::PreRender(void)\n{',
                                  'CCutsceneObject::PreRender(void)\n{\n    Re3AppearanceAlignBankPistol(*this);')
        for old,new in RENAMES.items():
            source = source.replace(old,new)
        files[path] = source.encode('latin1')
