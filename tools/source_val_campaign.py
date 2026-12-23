"""Native expanded-world primitives; selected policy is owned by campaign.val."""
from pathlib import Path, PurePosixPath
import re
from tools.source_upstate import patch_upstate
from tools.source_save_compat import patch_stats,patch_storage


def one(source,old,new):
    if source.count(old)!=1:raise ValueError('Pinned campaign host insertion differs: '+old[:80])
    return source.replace(old,new)


def patch_collision_records(source):
    source='#include "CollisionRecord.h"\n'+source
    start=source.index('CFileLoader::LoadCollisionFile(const char *filename)')
    end=source.index('CFileLoader::LoadCollisionModel(',start)
    body=source[start:end]
    body=one(body,'\tColHeader header;','\tstd::vector<uint8_t> collisionRecord;')
    body=one(body,'''\twhile(CFileMgr::Read(fd, (char*)&header, sizeof(header))){
\t\tassert(header.ident == 'LLOC');
\t\tCFileMgr::Read(fd, (char*)work_buff, header.size);
\t\tmemcpy(modelname, work_buff, 24);''','''\tif(fd == 0){
\t\tdebug("Cannot open collision file %s\\n", filename);
\t\tPOP_MEMID();
\t\treturn;
\t}
\tfor(;;){
\t\tconst auto result=re3col::Next([fd](uint8_t* bytes,uint32_t count){
\t\t\treturn CFileMgr::Read(fd,(char*)bytes,count);
\t\t},collisionRecord);
\t\tif(result == re3col::Result::End)break;
\t\tif(result != re3col::Result::Record){
\t\t\tdebug("Invalid or truncated COL1 record in %s\\n",filename);
\t\t\tbreak;
\t\t}
\t\tmemcpy(modelname, collisionRecord.data(), 24);
\t\tmodelname[23]=0;''')
    body=body.replace('LoadCollisionModel(work_buff+24,','LoadCollisionModel(collisionRecord.data()+24,')
    return source[:start]+body+source[end:]


CAPACITY_AND_ROUTING = {
    'config.h','PathFind.h','PathFind.cpp','Script.cpp','PCSave.cpp','CarCtrl.cpp',
    'Population.cpp','Game.cpp','AnimViewer.cpp','FileLoader.cpp','FileMgr.cpp',
    'win.cpp','Pools.cpp','ModelIndices.cpp','ModelIndices.h','Garages.cpp',
    'Pickups.cpp','CarGen.cpp','Phones.cpp','Zones.cpp','ZoneCull.cpp',
    'ParticleObject.h','main.cpp','main.h','GenericGameStorage.cpp','PedAI.cpp',
}


def patch(files):
    files['src/extras/CollisionRecord.h']=(Path(__file__).resolve().parents[1]/'src/mod_api/CollisionRecord.h').read_bytes()
    files['src/extras/StreamingMemory.h']=(Path(__file__).resolve().parents[1]/'src/mod_api/StreamingMemory.h').read_bytes()
    files['src/extras/ExtendedBindPose.h']=(Path(__file__).resolve().parents[1]/'src/ExtendedBindPose.h').read_bytes()
    for path,data in list(files.items()):
        if not path.startswith('src/') or not path.endswith(('.cpp','.h')):continue
        name=PurePosixPath(path).name
        source=data.decode('latin1')
        if name in ('AnimBlendAssociation.h','AnimBlendAssociation.cpp','AnimBlendNode.cpp','AnimManager.cpp'):
            # Associations must be sized and rebound to the actual character's
            # skeleton before FrameUpdate walks that character's frame count.
            from tools.patch_character_rigs import patch_character_rigs
            source=patch_character_rigs(name,source)
        if name=='CutsceneMgr.cpp':
            site='\tpNewAnim = ms_cutsceneAssociations.CopyAnimation(animName);'
            source=one(source,site,site+'\n\tpNewAnim->BindToClump((RpClump*)pObject->m_rwObject);')
        if name=='RpAnimBlend.cpp':
            source='#include "ExtendedBindPose.h"\n'+source
            site='\tclumpData->ForAllFrames(FrameInitCBskin, nil);'
            source=one(source,site,site+'''
    const bool classicRig=!strcmp(GetFrameNodeName(RpClumpGetFrame(clump)),"2d-ped");
    if(classicRig)hier->attach();
    for(i=0;i<numBones;++i){
        auto authored=classicRig?hier->nodeInfo[i].frame:nil;
        if(authored)frames[i].resetPos=RwFrameGetMatrix(authored)->pos;
        if(ConvertBoneTag2BoneName(frames[i].nodeID)==nil){
            frames[i].flag|=AnimBlendFrameData::IGNORE_ROTATION;
            frames[i].hanimFrame->q.real=1.f;frames[i].hanimFrame->q.imag={0,0,0};
            if(authored){
                const auto& m=*RwFrameGetMatrix(authored);
                float a[3][3]={{m.right.x,m.up.x,m.at.x},{m.right.y,m.up.y,m.at.y},{m.right.z,m.up.z,m.at.z}};
                const auto q=extended::BindQuaternion(a);
                frames[i].hanimFrame->q.imag={q[0],q[1],q[2]};frames[i].hanimFrame->q.real=q[3];
            }
        }
    }''')
        # The source fork hardcodes an optional LibertyExtended asset root.
        # The base uses normal game paths, leaving world selection to modules.
        source=re.sub(r'LibertyExtended(?:/|\\\\)', '', source, flags=re.I)
        source=source.replace('CFileMgr::SetDir("LibertyExtended");','CFileMgr::SetDir("");')
        if name=='Collision.cpp':
            source='#include <vector>\n'+source
            source=one(source,'\tstatic int aTriangleIndicesB[MAXNUMTRIS];',
                '\tstatic std::vector<int> aTriangleIndicesB;\n\taTriangleIndicesB.resize(modelB.numTriangles);')
            source=one(source,'\tassert(numTrianglesB <= MAXNUMTRIS);',
                '\tassert(numTrianglesB <= int(aTriangleIndicesB.size()));')
        if name=='re3.cpp':
            # An Abort from the assertion dialog does not reliably create a WER
            # dump. Save its exact text before opening the dialog, with no UI
            # automation and no change to Abort/Retry/Ignore behaviour.
            source=one(source,'void re3_assert(const char *expr, const char *filename, unsigned int lineno, const char *func)\n{',
                '''void re3_assert(const char *expr, const char *filename, unsigned int lineno, const char *func)
{
    if(FILE *diagnostic = fopen("gta-2k-assertion.log", "a")){
        fprintf(diagnostic, "File: %s\\nLine: %u\\nFunction: %s\\nExpression: %s\\n\\n", filename, lineno, func, expr);
        fclose(diagnostic);
    }''')
        if name=='Game.cpp':
            # A rejected campaign has no resource resolver. Check before the
            # legacy version reader tries to seek an unopened retail COL file.
            source=one(source,'\tCFileMgr::Initialise();\n\tCdStreamInit(MAX_CDCHANNELS);',
                       '\tCFileMgr::Initialise();\n\tif(!Re3ModHostValidateRequired())return false;\n\tCdStreamInit(MAX_CDCHANNELS);')
            source=one(source,'\tCFileLoader::LoadLevel("DATA\\\\LibertyEx.DAT");',
                       '\t// Additional worlds are selected by the loaded campaign service.')
            source=one(source,'bool CGame::Initialise(const char* datFile)\n#endif\n{',
                       'bool CGame::Initialise(const char* datFile)\n#endif\n{\n    if(!Re3ModHostValidateRequired())return false;')
            source=one(source,'char CGame::aDatFile[32];','char CGame::aDatFile[256];')
        if name=='Game.h':source=one(source,'static char aDatFile[32];','static char aDatFile[256];')
        if name=='FileLoader.cpp':
            source=patch_collision_records(source)
            # ColTrianglePlane normalisation gives a degenerate face an arbitrary
            # normal, while TestSphereTriangle divides by the AB edge length.
            # Compact collapsed/float-precision sliver faces after native vertex decode.
            source=one(source,'''\t\tfor(i = 0; i < model.numTriangles; i++){
\t\t\tmodel.triangles[i].Set(model.vertices, *(int32*)buf, *(int32*)(buf+4), *(int32*)(buf+8), buf[12], buf[13]);
\t\t\tbuf += 16;
\t\t}''','''        int validTriangles = 0;
        for(i = 0; i < model.numTriangles; i++){
            const auto a = model.vertices[*(int32*)buf].Get();
            const auto b = model.vertices[*(int32*)(buf+4)].Get();
            const auto c = model.vertices[*(int32*)(buf+8)].Get();
            const float areaSqr = CrossProduct(b-a, c-a).MagnitudeSqr();
            const float longest = Max(Max((b-a).MagnitudeSqr(), (c-a).MagnitudeSqr()), (c-b).MagnitudeSqr());
            // Reject altitudes below one millionth of the longest edge: these
            // cannot reliably define a plane in the scalar float32 solver.
            if(areaSqr > longest*longest*1.e-12f && std::isfinite(areaSqr))
                model.triangles[validTriangles++].Set(model.vertices, *(int32*)buf, *(int32*)(buf+4), *(int32*)(buf+8), buf[12], buf[13]);
            buf += 16;
        }
        if(validTriangles != model.numTriangles)
            debug("%s: omitted %d degenerate collision triangles\\n", modelname, model.numTriangles-validTriangles);
        model.numTriangles = validTriangles;''')
        if name=='FileLoader.cpp':
            source=one(source,'CFileLoader::LoadAtomicFile2Return(const char *filename)\n{',
                'CFileLoader::LoadAtomicFile2Return(const char *filename)\n{\n\tconst auto selected=Gta2kUpstateFile(filename);filename=selected.c_str();')
            start=source.index('CFileLoader::LoadAtomicFile2Return(')
            before,body=source[:start],source[start:]
            source=before+one(body,'\tstream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);\n\tif(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil))',
                '\tstream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);\n\tif(!stream)return nil;\n\tif(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil))')
        if name=='VehicleModelInfo.cpp':
            source=one(source,'\tfd = CFileMgr::OpenFile("NEWVEHICLES.IDE", "r");\n\tCFileMgr::ChangeDir("\\\\");',
                '\tfd = CFileMgr::OpenFile("NEWVEHICLES.IDE", "r");\n\tCFileMgr::ChangeDir("\\\\");\n\t// The optional Extended vehicle pack is not a required campaign input.\n\tif(!fd)return;')
        if name=='Stats.cpp':source=patch_stats(source)
        if name=='GenericGameStorage.cpp':
            source='#include "SaveLayout.h"\n'+source
            source=one(source,'\tsize = align4bytes(size);\n\tReadDataFromFile(file, work_buff, size);\n\tbuf = (work_buff + 0x40);','''    if(size > sizeof(work_buff)) { PcSaveHelper.nErrorCode = SAVESTATUS_ERR_LOAD_READ; CloseFile(file); return false; }
\tsize = align4bytes(size);
    if(!ReadDataFromFile(file, work_buff, size)) return false;
    const int gta2kSimpleVars = gta2k_save::SimpleVariablesSize(work_buff, size);
    if(gta2kSimpleVars < 0 || !gta2k_save::ValidBlock(0,work_buff,size)) { PcSaveHelper.nErrorCode = SAVESTATUS_ERR_LOAD_READ; CloseFile(file); return false; }
\tbuf = (work_buff + 0x40);''')
            source=one(source,'\tReadDataFromBufferPointer(buf, CGame::libertyExtendedVersion);',
                       '\tif(gta2kSimpleVars == 0xC0) { ReadDataFromBufferPointer(buf, CGame::libertyExtendedVersion); }')
            before,loading=source.split('GenericLoad()',1)
            source=before+'GenericLoad()'+loading.replace('assert(buf - work_buff == SIZE_OF_SIMPLEVARS);','assert(buf - work_buff == gta2kSimpleVars);',1)
            source=patch_storage(source)
        if name in ('CdStream.cpp','CdStreamPosix.cpp'):
            # Source-module mounts are longer than the inherited 64-byte slot.
            # Check before opening or copying, keeping adjacent image names intact.
            source=one(source,'char gCdImageNames[MAX_CDIMAGES+1][64];',
                       'char gCdImageNames[MAX_CDIMAGES+1][256];')
            source=one(source,'\tASSERT(gNumImages < MAX_CDIMAGES);',
                       '\tASSERT(gNumImages < MAX_CDIMAGES);\n\tif(!path || gNumImages >= MAX_CDIMAGES || strlen(path) >= sizeof(gCdImageNames[0]))return false;')
        if name=='Streaming.cpp':
            from tools.source_streaming_memory import patch_streaming_memory
            source=patch_streaming_memory(source)
            source=one(source,'char dirname[132];','char dirname[256];')
        if name=='Streaming.h':
            from tools.source_streaming_memory import patch_streaming_declarations
            source=patch_streaming_declarations(source)
        if name=='config.h':
            source=one(source, 'MAXVEHICLESLOADED = 50, // 70 on mobile',
                       'MAXVEHICLESLOADED = VEHICLEMODELSIZE, // One cache slot per registered vehicle model.')
        if name=='Renderer.cpp':
            from tools.source_streaming_memory import patch_visibility_requests
            source=patch_visibility_requests(source)
        if name=='FileLoader.cpp':
            source=one(source,'char txdname[64];','char txdname[256];')
        if name in CAPACITY_AND_ROUTING:source=patch_upstate(name,source)
        if name=='Game.cpp':
            source=one(source,'\tstrcpy(aDatFile, datFile);','\tif(!datFile || strlen(datFile)>=sizeof(aDatFile))return false;\n\tstrcpy(aDatFile, datFile);')
        if name=='Script.cpp':
            source='#include "CampaignGameplayHost.h"\n'+source
            source=one(source,'\t\tCClock::SetGameClock(ScriptParams[0], ScriptParams[1]);',
                '\t\tRe3CampaignOpening(this,ScriptParams[0],ScriptParams[1]);\n\t\tCClock::SetGameClock(ScriptParams[0], ScriptParams[1]);')
        if name=='Renderer.cpp':
            source='#include "CampaignGameplayHost.h"\n'+source
            for function in ('SetupEntityVisibility','SetupBigBuildingVisibility'):
                marker='CRenderer::'+function+'(CEntity *ent)\n{'
                source=one(source,marker,marker+'\n\tif(!Re3CampaignWorldEntityVisible(ent))return VIS_INVISIBLE;')
            # This waterfront ground is an orphaned LOD: it has no matching
            # detailed model, yet the native near-distance rule hides it within
            # 100 units. Keep the same geometry and 800-unit far distance; draw
            # it up close only while it has no related detailed replacement.
            start=source.index('CRenderer::SetupBigBuildingVisibility(CEntity *ent)')
            end=source.index('CRenderer::ConstructRenderList',start)
            old='if(dist < mi->GetNearDistance() && dist <'
            new='if((nonLOD != nil || strcmp(mi->GetModelName(), "lodroad_se_18") != 0) && dist < mi->GetNearDistance() && dist <'
            source=source[:start]+one(source[start:end],old,new)+source[end:]
        if name=='PlayerPed.cpp':
            source='#include "CampaignGameplayHost.h"\n'+source
            source=one(source,'CPlayerPed::CPlayerPed(void) : CPed(PEDTYPE_PLAYER1)\n{',
                'CPlayerPed::CPlayerPed(void) : CPed(PEDTYPE_PLAYER1)\n{\n    Re3CampaignNewPlayer(this);')
        if name=='Script6.cpp':
            source='#include "CampaignGameplayHost.h"\n'+source
            marker='\t\tCStats::RegisterLevelAmbulanceMission(ScriptParams[0]);'
            source=one(source,marker,marker+'\n\t\tRe3CampaignParamedic(ScriptParams[0]);')
        if name=='Text.cpp':
            source='#include "Upstate.h"\n'+source
            source=one(source,'\tsprintf(errstr, "%s missing", key);',
                '\tif(auto* label=Gta2kUpstateText(key))return label;\n\tsprintf(errstr, "%s missing", key);')
        if name=='TxdStore.cpp':
            source='#include "Upstate.h"\n'+source
            source=one(source,'CTxdStore::LoadTxd(int slot, const char *filename)\n{',
                'CTxdStore::LoadTxd(int slot, const char *filename)\n{\n    const auto selected=Gta2kUpstateFile(filename);filename=selected.c_str();')
        if name in ('sampman_oal.cpp','stream.cpp'):
            # Direct native audio reads do not pass through CFileMgr. Keep
            # Mod Loader's callbacks; route only their selected filename.
            source='#include "Upstate.h"\n'+source
            if name=='stream.cpp':
                source=one(source,'bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{',
                    'bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{\n    const auto selected=Gta2kUpstateFile(filename);filename=selected.c_str();')
            else:
                for filename in ('SampleBankDescFilename','SampleBankDataFilename'):
                    source=one(source,'fcaseopen('+filename+', "rb")','fcaseopen(Gta2kUpstateFile('+filename+').c_str(), "rb")')
        if name=='skeleton.cpp':
            source='#include "CampaignGameplayHost.h"\n'+source
            source=one(source,'RsGlobal.appName = RWSTRING("GTA3");','RsGlobal.appName = Re3CampaignApplicationName();')
        files[path]=source.encode('latin1')
