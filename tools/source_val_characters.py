"""Cutscene resource and bind-pose callbacks; native clump ownership stays local."""
from pathlib import PurePosixPath
from tools.patch_character_rigs import replace_once


def patch(files):
    for path, data in tuple(files.items()):
        name = PurePosixPath(path).name
        if name not in {'CutsceneObject.cpp', 'AnimBlendAssocGroup.cpp', 'ClumpModelInfo.cpp',
                        'CutsceneMgr.cpp', 'CutsceneHead.cpp'}:
            continue
        source = '#include "CharacterHost.h"\n' + data.decode('latin1')
        if name == 'CutsceneObject.cpp':
            source = replace_once(source, '\tCEntity::SetModelIndex(id);',
                                  '\tRe3CharacterCloneScope cutsceneScope;\n\tCEntity::SetModelIndex(id);')
            source = replace_once(source, 'CCutsceneObject::Render(void)\n{',
                                  'CCutsceneObject::Render(void)\n{\n\tRe3CharacterEmbeddedHead(GetClump(), bRenderHead);')
        elif name == 'AnimBlendAssocGroup.cpp':
            site = '\t\tRpClump *clump = (RpClump*)model->CreateInstance();'
            source = replace_once(source, site, '\t\tRe3CharacterCloneScope cutsceneScope;\n' + site)
        elif name == 'ClumpModelInfo.cpp':
            source = replace_once(source, '\tRpSkinAtomicSetHAnimHierarchy(atomic, (RpHAnimHierarchy*)data);\n\treturn nil;',
                                  '\tRpSkinAtomicSetHAnimHierarchy(atomic, (RpHAnimHierarchy*)data);\n\treturn atomic;')
            source = replace_once(source, '\tm_clump = clump;', '\tm_clump = clump;\n\tRe3CharacterModelTextures(clump, GetModelName());')
            source = replace_once(source, '\tRpClump *clone = RpClumpClone(m_clump);',
                                  '\tRpClump *clone = Re3CharacterCloneCutscene(m_clump, GetModelName());\n\tif(clone)CVisibilityPlugins::SetClumpModelInfo(clone, this);')
        elif name == 'CutsceneMgr.cpp':
            source = replace_once(source, '\tpHead->SetModelIndex(modelId);',
                                  '\tpHead->SetModelIndex(modelId);\n\tRe3CharacterHeadBindPose(pHead->GetClump());')
            source = replace_once(source, 'CAnimManager::LoadAnimFile(file, false);',
                'const auto loose=Re3CharacterAnimation(gString);\n'
                '\t\tconst int replacement=loose.empty()?0:CFileMgr::OpenFile(loose.c_str(),"rb");\n'
                '\t\tCAnimManager::LoadAnimFile(replacement?replacement:file,false);\n'
                '\t\tif(replacement)CFileMgr::CloseFile(replacement);')
        elif name == 'CutsceneHead.cpp':
            source = replace_once(source, '\tCEntity::CreateRwObject();',
                                  '\tRe3CharacterCloneScope headScope(true);\n\tCEntity::CreateRwObject();')
            assignment = 'RpHAnimHierarchySetCurrentAnim(hier, anim);'
            if source.count(assignment) != 2:
                raise ValueError('Pinned facial-animation binding sites changed')
            source = source.replace(assignment,
                'if(anim && anim->getNumNodes()==hier->numNodes)RpHAnimHierarchySetCurrentAnim(hier,anim);else if(anim)RpHAnimAnimationDestroy(anim);')
            source = source.replace('hier = RpSkinAtomicGetHAnimHierarchy(atm);',
                                    'if(!atm)return;\n\thier = RpSkinAtomicGetHAnimHierarchy(atm);\n\tif(!hier)return;')
            source = source.replace('int idx = RpHAnimIDGetIndex(hier, BONE_head);',
                                    'if(!hier)return;\n\t\tint idx = RpHAnimIDGetIndex(hier, BONE_head);\n\t\tif(idx<0 || idx>=hier->numNodes)return;')
            source = source.replace('RpHAnimHierarchyUpdateMatrices(hier);\n\t\tif(!hier)return;',
                                    'if(!hier)return;\n\t\tRpHAnimHierarchyUpdateMatrices(hier);')
            source = replace_once(source, 'sprintf(gString, "%s.anm", animName);',
                'sprintf(gString, "%s.anm", animName);\n'
                '\tconst auto loose=Re3CharacterAnimation(gString);\n'
                '\tif(!loose.empty()){\n'
                '\t\tstream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,loose.c_str());\n'
                '\t\tbool loaded=false;\n'
                '\t\tif(stream){\n'
                '\t\t\tif(RwStreamFindChunk(stream,rwID_HANIMANIMATION,nil,nil)){anim=RpHAnimAnimationStreamRead(stream);if(anim && anim->getNumNodes()==hier->numNodes){RpHAnimHierarchySetCurrentAnim(hier,anim);loaded=true;}else if(anim)RpHAnimAnimationDestroy(anim);}\n'
                '\t\t\tRwStreamClose(stream,nil);\n'
                '\t\t}\n\t\tif(loaded)return;\n\t}')
            site = '\t\tif(RwV3dLength(&mat->pos) > 100.0f){\n\t\t\tm_matrix.SetRotateY(PI/2);\n\t\t\tm_matrix = CMatrix(mat) * m_matrix;\n\t\t}'
            if source.count(site) != 2:
                raise ValueError('Pinned facial attachment transform sites changed')
            source = source.replace(site, '\t\tm_matrix.SetRotateY(PI/2);\n\t\tm_matrix = CMatrix(mat) * m_matrix;')
        files[path] = source.encode('latin1')
