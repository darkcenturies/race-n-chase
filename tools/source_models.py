"""Safe animation storage, rig bounds and loose cutscene animation reads."""
from tools.patch_character_rigs import replace_once

def patch_blend_storage(name,source):
    if name=='RpAnimBlend.h':
        source=replace_once(source,'CAnimBlendNode *nodes[16];','CAnimBlendNode **nodes;')
    if name=='RpAnimBlend.cpp':
        source='#include <vector>\n'+source
        source=replace_once(source,'AnimBlendFrameUpdateData updateData;','''AnimBlendFrameUpdateData updateData;
    // Keep ordinary blends on the stack; spill before exhausting the space
    // needed by the null terminator. Never drop an active association.
    CAnimBlendNode *inlineNodes[16];
    std::vector<CAnimBlendNode*> overflowNodes;
    updateData.nodes = inlineNodes;''')
        source=replace_once(source,'updateData.nodes[i++] = assoc->GetNode(0);','''if(i < 15)
                inlineNodes[i] = assoc->GetNode(0);
            else {
                if(overflowNodes.empty())
                    overflowNodes.assign(inlineNodes, inlineNodes + i);
                overflowNodes.push_back(assoc->GetNode(0));
            }
            ++i;''')
        source=replace_once(source,'updateData.nodes[i] = nil;','''if(overflowNodes.empty())
        inlineNodes[i] = nil;
    else {
        overflowNodes.push_back(nil);
        updateData.nodes = overflowNodes.data();
    }''')
    return source


def patch_models(name,source):
    source=patch_blend_storage(name,source)
    if name=='RpAnimBlend.cpp':
        source=replace_once(source,'RwV3d boneTab[64];','std::vector<RwV3d> boneTab;')
        source=replace_once(source,'memset(boneTab, 0, sizeof(boneTab));','if(numBones<=0 || !hier || hier->numNodes!=numBones)return;\n\tboneTab.resize(numBones);')
        source=replace_once(source,'SkinGetBonePositionsToTable(clump, boneTab);','SkinGetBonePositionsToTable(clump, boneTab.data());')
    if name=='RwHelper.cpp':
        source='#include <vector>\n'+source
        begin=source.index('SkinGetBonePositionsToTable(')
        end=source.index('HAnimAnimationCreateForHierarchy(',begin)
        function=source[begin:end]
        function=replace_once(function,'int stack[32];','std::vector<int> stack;')
        source=source[:begin]+function+source[end:]
        source=replace_once(source,'numBones = RpSkinGetNumBones(skin);','numBones = RpSkinGetNumBones(skin);\n\tif(numBones<=0 || !hier || hier->numNodes!=numBones)return;\n\tstack.resize(numBones+1);')
        source=replace_once(source,'int stack[32];','std::vector<int> stack(hier->numNodes+1);')
        source=source.replace('RenderSkeleton(RpHAnimHierarchy *hier)\n{','RenderSkeleton(RpHAnimHierarchy *hier)\n{\n\tif(!hier || hier->numNodes<=0)return;')
        source=source.replace('float sum = weights->w0 + weights->w1 + weights->w2 + weights->w3;','float sum = weights->w0 + weights->w1 + weights->w2 + weights->w3;\n\t\t\tif(!(sum>0.0f))continue;')
    if name in ('CutsceneMgr.cpp','CutsceneHead.cpp'):
        source='#include "FolderLoader.hpp"\n#include "Gta2kSettings.h"\n'+source
    if name=='CutsceneMgr.cpp':
        source=replace_once(source,'CAnimManager::LoadAnimFile(file, false);','extended::FolderLoader folders(Gta2kGameDirectory());folders.Scan();\n\t\tconst auto loose=folders.Resolve(gString);\n\t\tconst int replacement=std::filesystem::is_regular_file(loose)?CFileMgr::OpenFile(loose.string().c_str(),"rb"):0;\n\t\tCAnimManager::LoadAnimFile(replacement?replacement:file,false);\n\t\tif(replacement)CFileMgr::CloseFile(replacement);')
    if name=='CutsceneHead.cpp':
        source='#include "ExtendedCutsceneModels.h"\n'+source
        source=replace_once(source,'\tCEntity::CreateRwObject();','\tExtendedCutsceneCloneScope headScope(true);\n\tCEntity::CreateRwObject();')
        # A long animation can still target a different facial rig. Check the
        # actual node count before the interpolator reads any of its frames.
        assignment='RpHAnimHierarchySetCurrentAnim(hier, anim);'
        if source.count(assignment)!=2:raise ValueError('Facial animation assignment sites changed')
        source=source.replace(assignment,'if(anim && anim->getNumNodes()==hier->numNodes)RpHAnimHierarchySetCurrentAnim(hier,anim);else if(anim)RpHAnimAnimationDestroy(anim);')
        source=source.replace('hier = RpSkinAtomicGetHAnimHierarchy(atm);','if(!atm)return;\n\thier = RpSkinAtomicGetHAnimHierarchy(atm);\n\tif(!hier)return;')
        source=source.replace('int idx = RpHAnimIDGetIndex(hier, BONE_head);','if(!hier)return;\n\t\tint idx = RpHAnimIDGetIndex(hier, BONE_head);\n\t\tif(idx<0 || idx>=hier->numNodes)return;')
        source=replace_once(source,'sprintf(gString, "%s.anm", animName);','sprintf(gString, "%s.anm", animName);\n\textended::FolderLoader folders(Gta2kGameDirectory());folders.Scan();\n\tconst auto loose=folders.Resolve(gString);\n\tif(std::filesystem::is_regular_file(loose)){\n\t\tstream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,loose.string().c_str());\n\t\tbool loaded=false;\n\t\tif(stream){\n\t\t\tif(RwStreamFindChunk(stream,rwID_HANIMANIMATION,nil,nil)){anim=RpHAnimAnimationStreamRead(stream);if(anim && anim->getNumNodes()==hier->numNodes){RpHAnimHierarchySetCurrentAnim(hier,anim);loaded=true;}else if(anim)RpHAnimAnimationDestroy(anim);}\n\t\t\tRwStreamClose(stream,nil);\n\t\t}\n\t\tif(loaded)return;\n\t}')
    return source
