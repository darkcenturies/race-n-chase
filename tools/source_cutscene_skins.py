"""Use the applied player appearance for scripted Claude in the native host."""
from tools.patch_character_rigs import replace_once


def patch(name,source):
    if name=='CutsceneObject.h':
        source=replace_once(source,'public:\n','public:\n\tbool gta2kSelectedPlayerSkin;\n\tbool gta2kOpeningMaskedHead;\n')
    elif name=='CutsceneObject.cpp':
        source=replace_once(source,'#include "common.h"','#include "common.h"\n#include "StockSkin.h"\n#include "CutsceneMgr.h"')
        source=replace_once(source,'CCutsceneObject::CCutsceneObject(void)\n{',
            'CCutsceneObject::CCutsceneObject(void)\n{\n\tgta2kSelectedPlayerSkin=false;\n\tgta2kOpeningMaskedHead=false;')
        source=replace_once(source,'\tExtendedCutsceneCloneScope cutsceneScope;\n\tCEntity::SetModelIndex(id);',
            '''    auto* selected=Gta2kCreateCutscenePlayerAppearance(id);
    gta2kSelectedPlayerSkin=selected!=nil;
    bool openingAccomplice=false;
    if(!selected){selected=Gta2kCreateOpeningAccomplice(id);openingAccomplice=selected!=nil;}
    if(openingAccomplice && !strcasecmp(CCutsceneMgr::GetCutsceneName(),"JB"))gta2kSelectedPlayerSkin=true;
    if(selected){
        CEntity::SetModelIndexNoCreate(id);
        AttachToRwObject((RwObject*)selected);
    }else{
        ExtendedCutsceneCloneScope cutsceneScope;
        CEntity::SetModelIndex(id);
    }''')
        source=replace_once(source,'if(IsClumpSkinned(GetClump())){\n\t\tif(bRenderLeftHand)',
            'if(IsClumpSkinned(GetClump()) && !gta2kSelectedPlayerSkin){\n\t\tif(bRenderLeftHand)')
        source=replace_once(source,'\tRpAnimBlendClumpInit((RpClump*)m_rwObject);','\tRpAnimBlendClumpInit((RpClump*)m_rwObject);\n    if(gta2kSelectedPlayerSkin || openingAccomplice)Gta2kAttachOpeningShotgun(GetClump(),id);\n    gta2kOpeningMaskedHead=Re3AppearanceOpeningHead(GetClump(),id);')
    elif name=='CutsceneHead.cpp':
        source=replace_once(source,'#include "common.h"','#include "common.h"\n#include "AppearanceHost.h"')
        source=replace_once(source,'m_parentObject->SetRenderHead(false);',
            'if(!m_parentObject->gta2kSelectedPlayerSkin && !m_parentObject->gta2kOpeningMaskedHead)m_parentObject->SetRenderHead(false);')
        source=replace_once(source,'if(atm){\n\t\t\tassert(RwObjectGetType((RwObject*)atm) == rpATOMIC);',
            'if(atm && !m_parentObject->gta2kSelectedPlayerSkin && !m_parentObject->gta2kOpeningMaskedHead){\n\t\t\tassert(RwObjectGetType((RwObject*)atm) == rpATOMIC);')
        source=replace_once(source,'RpAtomicSetFlags(atm, RpAtomicGetFlags(atm) & ~rpATOMICRENDER);',
            'if(!Re3AppearancePreserveMistyNeck(atm, obj->GetModelIndex()))RpAtomicSetFlags(atm, RpAtomicGetFlags(atm) & ~rpATOMICRENDER);')
        source=replace_once(source,'CCutsceneHead::Render(void)\n{',
            'CCutsceneHead::Render(void)\n{\n\tif(m_parentObject->gta2kSelectedPlayerSkin || m_parentObject->gta2kOpeningMaskedHead)return;')
    elif name=='CutsceneMgr.cpp':
        source=replace_once(source,'\tCWorld::Add(pHead);',
            '\tif(((CCutsceneObject*)pObject)->gta2kSelectedPlayerSkin || ((CCutsceneObject*)pObject)->gta2kOpeningMaskedHead)pHead->bIsVisible=false;\n\tCWorld::Add(pHead);')
    return source
