"""Native model-silhouette shadows and the gameplay graphics selector."""
def patch_dynamic_shadows(name,s):
    if name=='Shadows.h':
        marker='#define MAX_STOREDSHADOWS    48'
        if s.count(marker)!=1:raise ValueError('Pinned stored-shadow allocation differs')
        s=s.replace(marker,'#define MAX_STOREDSHADOWS    1024')
    elif name=='Shadows.cpp':
        s='#include "DynamicShadows.h"\n#include "Gta2kSettings.h"\n'+s
        marker='#include "Shadows.h"'
        if s.count(marker)!=1:raise ValueError('Pinned shadow include differs')
        s=s.replace(marker,marker+'\n#include "ShadowPoolProbe.h"')
        marker='\t\t\t\tBound = pEntity->GetBoundRect();'
        if s.count(marker)!=1:raise ValueError('Pinned shadow sector bounds differ')
        s=s.replace(marker,'''#ifdef GTA2K_SOURCE_TESTING
    shadowPoolProbe::Scope poolProbe(ppPolyBunch);
    if(poolProbe.skip)continue;
#else
    // Keep the native scan stamp, but do not clip geometry that cannot be stored.
    // Dynamic/immediate shadows have a null output pointer and still render.
    if(ppPolyBunch != NULL && pEmptyBunchList == NULL)continue;
#endif
'''+marker)
        marker='\tif ( ShadowsStoredToBeRendered < MAX_STOREDSHADOWS )'
        if s.count(marker)!=1:raise ValueError('Pinned stored-shadow queue differs')
        s=s.replace(marker,'\tif ( ShadowsStoredToBeRendered < Gta2kShadowQueueLimit(MAX_STOREDSHADOWS) )')
        marker='\t\t\tSetRenderModeForShadowType(asShadowsStored[i].m_ShadowType);'
        if s.count(marker)!=1:raise ValueError('Pinned stored-shadow texture group differs')
        s=s.replace(marker,'            Gta2kShadowTextureScope sampler(asShadowsStored[i].m_pTexture);\n'+marker)
        marker='\tASSERT(pPed != NULL);'
        if s.count(marker)!=1:raise ValueError('Pinned pedestrian shadow caster differs')
        s=s.replace(marker,marker+'\n    Gta2kShadowCasterScope caster(pPed);')
        marker='CShadows::StoreShadowForCar(CAutomobile *pCar)\n{'
        if s.count(marker)!=1:raise ValueError('Pinned vehicle shadows differ')
        s=s.replace(marker,marker+'\n    if(Gta2kStoreDynamicShadow(pCar,false) && Gta2kShadowMode==0)return;')
        marker='\t\t\tif ( CTimeCycle::GetShadowStrength() != 0 )'
        if s.count(marker)!=1:raise ValueError('Pinned pedestrian shadows differ')
        s=s.replace(marker,'\t\t\tif(Gta2kStoreDynamicShadow(pPed,true) && Gta2kShadowMode==0)return;\n'+marker)
        marker='CShadows::Init(void)\n{'
        if s.count(marker)!=1:raise ValueError('Pinned shadow initialization differs')
        s=s.replace(marker,marker+'\n    ShadowsStoredToBeRendered=0; // Queued textures belong to the preceding world.')
        marker='CShadows::Shutdown(void)\n{'
        if s.count(marker)!=1:raise ValueError('Pinned shadow shutdown differs')
        s=s.replace(marker,marker+'\n#ifdef GTA2K_SOURCE_TESTING\n    shadowPoolProbe::Dump();\n#endif\n    ShadowsStoredToBeRendered=0; // Discard borrowed pointers before their owners release textures.\n    Gta2kDynamicShadowsShutdown();')
    elif name=='MenuScreensCustom.cpp':
        marker='static const char* gta2kMusicChoices[]='
        at=s.index(marker)
        s=s[:at]+'static const char* gta2kShadowChoices[]={"FM_DYN","FM_STA","FM_BOTH"};\n'+s[at:]
        marker='\t\tMULTISAMPLING_SELECTOR'
        at=s.index(marker,s.index('// MENUPAGE_GRAPHICS_SETTINGS'))
        s=s[:at]+'''        MENUACTION_CFO_SELECT,"FM_SHAD",{new CCFOSelect(&Gta2kShadowMode,nil,nil,gta2kShadowChoices,3,false,Gta2kMenuChoiceChanged)},
        MENUACTION_CFO_SLIDER,"FM_SBGT",{new CCFOSlider(&Gta2kShadowBudget,nil,nil,64.f,1024.f,Gta2kShadowBudgetChanged)},
'''+s[at:]
        s='#include "DynamicShadows.h"\n'+s
        marker='void RestoreDefGraphics(int8 action) {'
        if s.count(marker)!=1:raise ValueError('Pinned graphics defaults differ')
        s=s.replace(marker,marker+'\n    if(action==FEOPTION_ACTION_SELECT){Gta2kShadowMode=2;Gta2kSaveSettings();}')
    return s
