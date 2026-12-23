"""Bind animation templates to target clumps and keep unanimated helper bones."""


def replace_once(source, before, after):
    if source.count(before) != 1:
        raise ValueError('Pinned character animation site differs: ' + before[:70])
    return source.replace(before, after)


def replace_variants(source,before,after,counts):
    if source.count(before) not in counts:raise ValueError('Pinned character variant sites differ: '+before[:70])
    return source.replace(before,after)

def patch_character_rigs(name, source):
    if name == 'Ped.cpp':
        source = '#include "ExtendedHandGrips.h"\n#include "ExtendedSteering.h"\n' + source
        source = replace_once(source, '\tGta2kBuskerPose(this);', '\tExtendedSteeringPose steeringPose(this);\n\tGta2kBuskerPose(this);')
        source = replace_once(source, '\tnewMat.GetPosition() += Multiply3x3(newMat, seatPos);',
            '\tif (IsPlayer() && m_pMyVehicle->pDriver==this && m_pMyVehicle->GetModelIndex()==MI_COACH) seatPos += CVector(0.0f, 1.2f, 0.4f);\n'
            '#ifdef GTA2K_SOURCE_TESTING\n'
            '\tif (IsPlayer() && m_pMyVehicle->pDriver==this) if(const char* v=getenv("GTA2K_TEST_SEAT_OFFSET")) { float x,y,z; if(sscanf(v,"%f %f %f",&x,&y,&z)==3) seatPos += CVector(x,y,z); }\n'
            '#endif\n\tnewMat.GetPosition() += Multiply3x3(newMat, seatPos);')
        source = replace_once(source, '\t\tif (!bRenderPedInCar)\n\t\t\treturn;',
            '\t\tif (!bRenderPedInCar\n#ifdef EX_FIRST_PERSON\n'
            '\t\t    && !(IsPlayer() && m_pMyVehicle && m_pMyVehicle->pDriver==this && TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON)\n#endif\n'
            '\t\t   ) return;')
        source = replace_variants(source, '\tif(IsClumpSkinned(GetClump())){\n\t\tUpdateRpHAnim();',
                              '\tif(IsClumpSkinned(GetClump())){\n\t\tExtendedPreparePedHandGrips(GetClump(), m_wepModelID, bInVehicle, ExtendedUseDriveByGrip(this));\n\t\tUpdateRpHAnim();\n\t\tExtendedFitPedWeaponGrip(GetClump(), m_wepModelID, bInVehicle);', (1,8))
        source = replace_once(source, '\t\tRwFrame *frame = RpAtomicGetFrame(m_pWeaponModel);\n\t\t*RwFrameGetMatrix(frame) = *mat;',
                              '\t\tRwFrame *frame = RpAtomicGetFrame(m_pWeaponModel);\n\t\tExtendedWeaponAttachment(GetClump(), bInVehicle && !ExtendedUseDriveByGrip(this) ? -1 : m_wepModelID, mat, RwFrameGetMatrix(frame));')
    if name == 'Automobile.cpp':
        source = '#include "ExtendedSteering.h"\n' + source
        source = replace_once(source, '\tif(!CVehicle::bWheelsOnlyCheat)\n\t\tCEntity::Render();',
            '\tif(!CVehicle::bWheelsOnlyCheat) {\n\t\tCEntity::Render();\n\t\tExtendedSteeringWheel(this);\n\t}')
    if name == 'Renderer.cpp':
        source = '#include <vector>\n#include <algorithm>\n' + source
        start=source.index('CRenderer::RenderOneNonRoad(');end=source.index('CRenderer::RenderFirstPersonVehicle(',start)
        body=source[start:end]
        old = "\tif(e->IsVehicle())\n\t\tCVisibilityPlugins::InitAlphaAtomicList();"
        new = old + """
    std::vector<RpMaterial*> coachGlass;
    if(e->IsVehicle() && e->GetModelIndex()==MI_COACH && RwCameraGetCurrentCamera()==Scene.camera && TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON){
        auto* v=static_cast<CVehicle*>(e);
        if(v->pDriver && v->pDriver->IsPlayer() && v->GetClump())
            RpClumpForAllAtomics(v->GetClump(),[](RpAtomic* a,void* raw)->RpAtomic*{
                auto* g=RpAtomicGetGeometry(a);if(!g)return a;
                for(int i=0;i<g->matList.numMaterials;++i){auto* m=g->matList.materials[i];auto* c=RpMaterialGetColor(m);
                    if(!RpMaterialGetTexture(m) && c->red==0 && c->green==0 && c->blue==0 && c->alpha==255){
                        auto& list=*static_cast<std::vector<RpMaterial*>*>(raw);
                        if(std::find(list.begin(),list.end(),m)==list.end()){list.push_back(m);auto color=*c;color.alpha=0;RpMaterialSetColor(m,&color);}
                    }
                }return a;
            },&coachGlass);
    }
"""
        body = replace_once(body, old, new)
        old = "\te->RemoveLighting(resetLights);"
        new = """    for(auto* m:coachGlass){auto color=*RpMaterialGetColor(m);color.alpha=255;RpMaterialSetColor(m,&color);}
""" + old
        body = replace_once(body, old, new)
        source=source[:start]+body+source[end:]
    if name == 'PedFight.cpp':
        source = '#include "ExtendedHandGrips.h"\n' + source
        source = replace_variants(source, '\t\t\tTransformToNode(firePos, weaponAnimAssoc->animId == ANIM_STD_KICKGROUND ? PED_FOOTR : PED_HANDR);',
                              '\t\t\tif(weaponAnimAssoc->animId != ANIM_STD_KICKGROUND) ExtendedOffsetWeaponPoint(GetClump(), bInVehicle ? -1 : m_wepModelID, firePos);\n\t\t\tTransformToNode(firePos, weaponAnimAssoc->animId == ANIM_STD_KICKGROUND ? PED_FOOTR : PED_HANDR);', (1,4))
        source = replace_variants(source, '\t\t\tTransformToNode(firePos, PED_HANDR);',
                              '\t\t\tExtendedOffsetWeaponPoint(GetClump(), bInVehicle ? -1 : m_wepModelID, firePos);\n\t\t\tTransformToNode(firePos, PED_HANDR);', (1,4))
    if name == 'Weapon.cpp':
        source = '#include "ExtendedHandGrips.h"\n' + source
        for variable,indent in (('target','\t\t\t'),('trgt','\t\t\t\t')):
            site=indent+'shooterPed->TransformToNode('+variable+', PED_HANDR);'
            source=replace_variants(source,site,indent+'ExtendedOffsetWeaponPoint(shooterPed->GetClump(), shooterPed->bInVehicle ? -1 : shooterPed->m_wepModelID, '+variable+');\n'+site,(1,16))
    if name == 'CutsceneHead.cpp':
        site = '''\t\tif(RwV3dLength(&mat->pos) > 100.0f){
\t\t\tm_matrix.SetRotateY(PI/2);
\t\t\tm_matrix = CMatrix(mat) * m_matrix;
\t\t}'''
        if source.count(site) != 2:
            raise ValueError('Pinned cutscene head attachment sites differ')
        # HAnim positions are world coordinates; their distance from the world
        # origin says nothing about whether the parent head matrix is valid.
        source = source.replace(site, '''\t\tm_matrix.SetRotateY(PI/2);
\t\tm_matrix = CMatrix(mat) * m_matrix;''')
    if name == 'CutsceneObject.cpp':
        source = '#include "ExtendedCutsceneModels.h"\n#include "ExtendedHandGrips.h"\n' + source
        source=replace_once(source, 'CCutsceneObject::PreRender(void)\n{','CCutsceneObject::PreRender(void)\n{\n\tExtendedFitCutsceneWeaponGrip(GetClump());')
        site = '\tCEntity::SetModelIndex(id);'
        source = replace_once(source, site, '\tExtendedCutsceneCloneScope cutsceneScope;\n' + site)
        source = replace_once(source, 'CCutsceneObject::Render(void)\n{',
                              'CCutsceneObject::Render(void)\n{\n\tExtendedSetEmbeddedHeadVisible(GetClump(), bRenderHead);')
    if name == 'AnimBlendAssocGroup.cpp':
        source = '#include "ExtendedCutsceneModels.h"\n' + source
        site = '\t\tRpClump *clump = (RpClump*)model->CreateInstance();'
        source = replace_once(source, site, '\t\tExtendedCutsceneCloneScope cutsceneScope;\n' + site)
    if name == 'ClumpModelInfo.cpp':
        source = '#include "ExtendedCutsceneModels.h"\n' + source
        source = replace_once(source, '\tRpSkinAtomicSetHAnimHierarchy(atomic, (RpHAnimHierarchy*)data);\n\treturn nil;',
                              '\tRpSkinAtomicSetHAnimHierarchy(atomic, (RpHAnimHierarchy*)data);\n\treturn atomic;')
        source = replace_once(source, '\tm_clump = clump;',
                              '\tm_clump = clump;\n\tExtendedApplyModelTextures(clump, GetModelName());')
        source = replace_once(source, '\tRpClump *clone = RpClumpClone(m_clump);',
                              '\tRpClump *clone = ExtendedCloneCutsceneModel(m_clump, GetModelName());\n\tCVisibilityPlugins::SetClumpModelInfo(clone, this);')
    if name == 'AnimBlendAssociation.h':
        source = replace_once(source, '\tvoid Init(CAnimBlendAssociation &assoc);',
                              '\tvoid Init(CAnimBlendAssociation &assoc);\n\tvoid BindToClump(RpClump *clump);')
    if name == 'AnimBlendAssociation.cpp':
        source = '#include <cmath>\n' + source
        method = '''// Templates can come from a clump with a different bone count or order.
// Rebuild sequence bindings by semantic name before any frame walks the array.
void
CAnimBlendAssociation::BindToClump(RpClump *clump)
{
    CAnimBlendHierarchy *animation = hierarchy;
    FreeAnimBlendNodeArray();
    Init(clump, animation);
    // SetCurrentTime returns before initializing nodes when a non-repeating
    // animation has already reached its end. Rebind to a valid last pose
    // while preserving the association clock and callbacks.
    const float savedTime = currentTime;
    if (!IsRepeating() && animation->totalLength > 0.0f && savedTime >= animation->totalLength) {
        SetCurrentTime(std::nextafter(animation->totalLength, 0.0f));
        currentTime = savedTime;
    } else {
        SetCurrentTime(savedTime);
    }
}

'''
        source = replace_once(source, 'void\nCAnimBlendAssociation::SetBlend(float amount, float delta)',
                              method + 'void\nCAnimBlendAssociation::SetBlend(float amount, float delta)')
    if name == 'AnimBlendNode.cpp':
        # Some sequences end before their hierarchy. Hold their final key
        # instead of leaving frameA beyond the sequence after a skin rebind.
        start = source.index('CAnimBlendNode::FindKeyFrame(float t)')
        end = source.index('CAnimBlendNode::CalcDeltas(void)', start)
        body = source[start:end]
        old = '\t\t\t\tif(!association->IsRepeating())\n\t\t\t\t\treturn false;'
        new = ('\t\t\t\tif(!association->IsRepeating()){\n'
               '\t\t\t\t\tframeA = frameB = sequence->numFrames - 1;\n'
               '\t\t\t\t\tremainingTime = 0.0f;\n'
               '\t\t\t\t\tCalcDeltas();\n'
               '\t\t\t\t\treturn false;\n\t\t\t\t}')
        source = source[:start] + replace_once(body, old, new) + source[end:]
    if name == 'AnimManager.cpp':
        site = '\tCAnimBlendAssociation *anim = CreateAnimAssociation(groupId, animId);'
        if source.count(site) != 2:
            raise ValueError('Pinned animation copy sites differ')
        source = source.replace(site, site + '\n\tanim->BindToClump(clump);')
    if name == 'CutsceneMgr.cpp':
        source = '#include "ExtendedCutsceneModels.h"\n' + source
        source = replace_once(source, '\tpHead->SetModelIndex(modelId);', '\tpHead->SetModelIndex(modelId);\n\tExtendedInitializeHeadPose(pHead->GetClump());')
        site = '\tpNewAnim = ms_cutsceneAssociations.CopyAnimation(animName);'
        source = replace_once(source, site, site + '\n\tpNewAnim->BindToClump((RpClump*)pObject->m_rwObject);')
    if name == 'RpAnimBlend.cpp':
        source = '#include "ExtendedHandGrips.h"\n#include "ExtendedBindPose.h"\n' + source
        site = '\tclumpData->ForAllFrames(FrameUpdateCallBackSkinned, &updateData);'
        # Keep the following else attached to the same skin branch.
        source = replace_once(source, site,
                              '\t{\n'+site+'\n\t\tExtendedUpdateHandGrips(clump);\n\t}')
        site = '\tclumpData->ForAllFrames(FrameInitCBskin, nil);'
        source = replace_once(source, site, site + '''
    const bool classicRig=!strcmp(GetFrameNodeName(RpClumpGetFrame(clump)),"2d-ped");
    if(classicRig)hier->attach();
    for(i = 0; i < numBones; i++){
        auto authored=classicRig?hier->nodeInfo[i].frame:nil;
        if(authored)frames[i].resetPos=RwFrameGetMatrix(authored)->pos;
        if(ConvertBoneTag2BoneName(frames[i].nodeID) == nil){
            frames[i].flag |= AnimBlendFrameData::IGNORE_ROTATION;
            frames[i].hanimFrame->q.real = 1.0f;
            frames[i].hanimFrame->q.imag.x = 0.0f;
            frames[i].hanimFrame->q.imag.y = 0.0f;
            frames[i].hanimFrame->q.imag.z = 0.0f;
            if(authored){
                const auto& m=*RwFrameGetMatrix(authored);
                float a[3][3]={{m.right.x,m.up.x,m.at.x},{m.right.y,m.up.y,m.at.y},{m.right.z,m.up.z,m.at.z}};
                const auto q=extended::BindQuaternion(a);
                frames[i].hanimFrame->q.imag={q[0],q[1],q[2]};frames[i].hanimFrame->q.real=q[3];
            }
        }
    }''')
    return source
