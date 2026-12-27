#include "common.h"
#include "CollectionFeatures.h"
#include "TextureMipmapHost.h"
#include "DarkelSceneHost.h"
#include "DarkelHost.h"
#include "CutsceneMgr.h"
#include "CutsceneObject.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "Streaming.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Wanted.h"
#include "Camera.h"
#include "Frontend.h"
#include "Timer.h"
#include "Font.h"
#include "FontHost.h"
#include "MenuHost.h"
#include "RpAnimBlend.h"
#include "RwHelper.h"
#include "Bones.h"
#include "TxdStore.h"
#include "main.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace {
using Matrix=Re3CharacterMatrix;using Vector=Re3CharacterVector;
const Re3DarkelSceneService* Api(){const auto*d=Re3CampaignDarkel();if(!d || !d->scenes)return nullptr;const auto*s=d->scenes;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
Vector Copy(const CVector&v){return {v.x,v.y,v.z};}
Matrix Copy(const RwMatrix&m){return {{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}};}
bool Finite(const Matrix&m){for(auto v:{m.right,m.up,m.at,m.position})if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;return true;}
RwMatrix Copy(const Matrix&m){RwMatrix n;RwMatrixSetIdentity(&n);n.right={m.right.x,m.right.y,m.right.z};n.up={m.up.x,m.up.y,m.up.z};n.at={m.at.x,m.at.y,m.at.z};n.pos={m.position.x,m.position.y,m.position.z};RwMatrixUpdate(&n);return n;}
uint64_t sequence=0,sceneLease=0;uint64_t Next(){if(++sequence==0)++sequence;return sequence;}
std::array<char,32> sceneName{};int heldModel=-1;uint8 priorFlags=0;Re3DarkelToken savedPlayer{};std::array<bool,9> savedFlags{};
CEntity* actors[2]{};
#include "BetaDarkelFace.inc"
struct BoneState{RwFrame* frame=nullptr;RwMatrix* skin=nullptr;RwMatrix saved{},world{};};
BoneState head,arm[3];CEntity* posedHead=nullptr;bool posedArm=false,palmReady=false;RwV3d palmLocal{};
uint64_t posedModel=0;RwMatrix caneWorld{};
bool ReadBone(CEntity*entity,int tag,BoneState&bone){bone={};if(!entity||!entity->GetClump())return false;auto*clump=entity->GetClump();
 if(IsClumpSkinned(clump)){auto*h=GetAnimHierarchyFromSkinClump(clump);if(!h)return false;const int index=RpHAnimIDGetIndex(h,tag);if(index<0||index>=h->numNodes)return false;bone.skin=&RpHAnimHierarchyGetMatrixArray(h)[index];bone.saved=bone.world=*bone.skin;}
 else{auto*d=RpAnimBlendClumpFindFrame(clump,ConvertBoneTag2BoneName(tag));if(!d||!d->frame||!RwFrameGetParent(d->frame))return false;bone.frame=d->frame;bone.saved=*RwFrameGetMatrix(bone.frame);bone.world=*RwFrameGetLTM(bone.frame);}return true;
}
void WriteBone(BoneState&bone,const RwMatrix&world){if(bone.skin)*bone.skin=world;else if(bone.frame){RwMatrix inverse;RwMatrixInvert(&inverse,RwFrameGetLTM(RwFrameGetParent(bone.frame)));rw::Matrix::mult(RwFrameGetMatrix(bone.frame),&world,&inverse);RwMatrixUpdate(RwFrameGetMatrix(bone.frame));RwFrameUpdateObjects(bone.frame);}}
void RestoreBone(BoneState&bone){if(bone.skin)*bone.skin=bone.saved;else if(bone.frame){*RwFrameGetMatrix(bone.frame)=bone.saved;RwFrameUpdateObjects(bone.frame);}bone={};}
void RestoreArm(){if(posedArm)for(auto&bone:arm)RestoreBone(bone);posedArm=false;posedModel=0;}
void End(void*,uint64_t lease){if(!lease||lease!=sceneLease)return;RestoreArm();if(posedHead){DarkelPerformance::current().restore(false);RestoreBone(head);posedHead=nullptr;}actors[0]=actors[1]=nullptr;
 if(!strcasecmp(CCutsceneMgr::GetCutsceneName(),sceneName.data())){CCutsceneMgr::ms_cutsceneLoadStatus=0;CCutsceneMgr::DeleteCutsceneData();}
 auto*p=FindPlayerPed();if(p&&p==Re3DarkelNativePed(&savedPlayer)){p->bBulletProof=savedFlags[0];p->bFireProof=savedFlags[1];p->bCollisionProof=savedFlags[2];p->bMeleeProof=savedFlags[3];p->bOnlyDamagedByPlayer=savedFlags[4];p->bExplosionProof=savedFlags[5];p->m_bCanBeDamaged=savedFlags[6];p->bIsVisible=savedFlags[7];if(p->m_pWanted)p->m_pWanted->m_bIgnoredByEveryone=savedFlags[8];}
 if(heldModel>=0)CStreaming::ms_aInfoForModel[heldModel].m_flags=priorFlags;heldModel=-1;sceneLease=0;savedPlayer={};sceneName={};palmReady=false;
}
uint64_t Begin(void*,const Re3DarkelSceneRequest*r)noexcept{try{
 if(!r||r->size<sizeof(*r)||!r->name||std::strlen(r->name)>=sceneName.size()||!r->contact_name||!r->contact_animation||!r->player_animation||sceneLease||CCutsceneMgr::HasLoaded()||CCutsceneMgr::IsCutsceneProcessing())return 0;
 if(!std::isfinite(r->floor.x)||!std::isfinite(r->floor.y)||!std::isfinite(r->floor.z)||r->contact_model<0||r->contact_model>=MODELINFOSIZE)return 0;
 auto*info=CModelInfo::GetModelInfo(r->contact_model);auto*p=FindPlayerPed();if(!p||!p->m_pWanted||!info||info->GetModelType()!=MITYPE_PED||std::strcmp(info->GetModelName(),r->contact_name)||!CStreaming::ms_aInfoForModel[r->contact_model].GetCdSize())return 0;
 priorFlags=CStreaming::ms_aInfoForModel[r->contact_model].m_flags;heldModel=r->contact_model;CStreaming::RequestModel(heldModel,STREAMFLAGS_DONT_REMOVE);CStreaming::LoadAllRequestedModels(false);
 if(!CStreaming::HasModelLoaded(heldModel)){CStreaming::ms_aInfoForModel[heldModel].m_flags=priorFlags;heldModel=-1;return 0;}
 savedPlayer=Re3DarkelPedToken(p);savedFlags={bool(p->bBulletProof),bool(p->bFireProof),bool(p->bCollisionProof),bool(p->bMeleeProof),bool(p->bOnlyDamagedByPlayer),bool(p->bExplosionProof),bool(p->m_bCanBeDamaged),bool(p->bIsVisible),bool(p->m_pWanted->m_bIgnoredByEveryone)};std::strcpy(sceneName.data(),r->name);sceneLease=Next();palmReady=false;
 CCutsceneMgr::LoadCutsceneData(r->name);CCutsceneMgr::SetCutsceneOffset(CVector(r->floor.x,r->floor.y,r->floor.z));
 if(!CCutsceneMgr::HasAnimation(r->contact_animation)||!CCutsceneMgr::HasAnimation(r->player_animation)){End(nullptr,sceneLease);return 0;}
 auto*contact=CCutsceneMgr::CreateCutsceneObject(r->contact_model);if(!contact||!contact->GetClump()){End(nullptr,sceneLease);return 0;}CCutsceneMgr::SetCutsceneAnim(r->contact_animation,contact);actors[0]=contact;
 auto*player=CCutsceneMgr::CreateCutsceneObject(MI_PLAYER);if(!player||!player->GetClump()){End(nullptr,sceneLease);return 0;}CCutsceneMgr::SetCutsceneAnim(r->player_animation,player);actors[1]=player;
 CCutsceneMgr::ms_cutsceneLoadStatus=1;return sceneLease;
 }catch(...){End(nullptr,sceneLease);return 0;}}
uint32_t Frame(void*,Re3DarkelSceneFrame*out){if(!out||out->size<sizeof(*out))return 0;*out={};out->size=sizeof(*out);out->time=CCutsceneMgr::GetCutsceneTimeInMilleseconds();out->flags=(CCutsceneMgr::IsRunning()?RE3_DS_RUNNING:0)|(CCutsceneMgr::HasLoaded()?RE3_DS_LOADED:0)|(CCutsceneMgr::IsCutsceneProcessing()?RE3_DS_PROCESSING:0)|(CCutsceneMgr::IsRunning()&&CCutsceneMgr::HasCutsceneFinished()?RE3_DS_FINISHED:0)|(CTimer::GetIsPaused()?RE3_DS_PAUSED:0)|(FrontEndMenuManager.m_bMenuActive?RE3_DS_MENU:0)|(CMenuManager::m_PrefsShowSubtitles?RE3_DS_SUBTITLES:0);out->gain=float(CMenuManager::m_PrefsSfxVolume)/127.f;out->width=SCREEN_WIDTH;out->height=SCREEN_HEIGHT;out->camera=Copy(TheCamera.GetPosition());out->right=Copy(TheCamera.GetRight());out->forward=Copy(TheCamera.GetForward());return 1;}
struct Sound{uint64_t lease=0;ALCcontext* context=nullptr;ALuint source=0,buffer=0;float duration=0;};std::array<Sound,2> sounds;
Sound* FindSound(uint64_t lease){if(!lease)return nullptr;for(auto&s:sounds)if(s.lease==lease)return &s;return nullptr;}
void CloseSound(void*,uint64_t lease){auto*s=FindSound(lease);if(!s)return;if(s->context&&s->context==alcGetCurrentContext()){if(s->source){alSourceStop(s->source);alDeleteSources(1,&s->source);}if(s->buffer)alDeleteBuffers(1,&s->buffer);}*s={};}
uint64_t SoundCreate(void*,const int16_t*pcm,uint32_t count,uint32_t rate){if(!pcm||!count||count>2880000||rate<8000||rate>48000||!alcGetCurrentContext())return 0;auto found=std::find_if(sounds.begin(),sounds.end(),[](const Sound&s){return !s.lease;});if(found==sounds.end())return 0;auto&s=*found;s.context=alcGetCurrentContext();s.lease=Next();s.duration=float(count)/rate;
 DarkelPerformance::current().analyse(pcm,count,rate);
 alGetError();alGenBuffers(1,&s.buffer);alBufferData(s.buffer,AL_FORMAT_MONO16,pcm,ALsizei(count*2),rate);alGenSources(1,&s.source);alSourcei(s.source,AL_BUFFER,s.buffer);alSourcei(s.source,AL_SOURCE_RELATIVE,AL_TRUE);alSourcef(s.source,AL_ROLLOFF_FACTOR,0);if(alGetError()!=AL_NO_ERROR){CloseSound(nullptr,s.lease);return 0;}return s.lease;
}
uint32_t SoundState(void*,uint64_t lease,Re3DarkelSoundState*out){auto*s=FindSound(lease);if(!s||!out||out->size<sizeof(*out)||s->context!=alcGetCurrentContext())return 0;ALint state=0;alGetSourcei(s->source,AL_SOURCE_STATE,&state);out->playing=state==AL_PLAYING;out->paused=state==AL_PAUSED;alGetSourcef(s->source,AL_SEC_OFFSET,&out->seconds);return 1;}
void SoundCommand(void*,uint64_t lease,uint32_t op,float x,float y,float z){auto*s=FindSound(lease);if(!s||s->context!=alcGetCurrentContext()||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return;
 switch(op){case RE3_DS_PLAY:alSourcePlay(s->source);break;case RE3_DS_PAUSE:alSourcePause(s->source);break;case RE3_DS_REWIND:alSourceRewind(s->source);break;case RE3_DS_SEEK:if(x>=0&&x<s->duration)alSourcef(s->source,AL_SEC_OFFSET,x);break;case RE3_DS_GAIN:alSourcef(s->source,AL_GAIN,std::clamp(x,0.f,1.f));break;case RE3_DS_POSITION:alSource3f(s->source,AL_POSITION,x,y,z);break;}
}
uint64_t modelLease=0;RpClump* model=nullptr;int modelTxd=-1;
void ModelClose(void*,uint64_t lease){if(!lease||lease!=modelLease)return;RestoreArm();if(model)RpClumpDestroy(model);model=nullptr;if(modelTxd>=0)CTxdStore::RemoveTxdSlot(modelTxd);modelTxd=-1;modelLease=0;}
uint64_t ModelOpen(void*,const char*dff,const char*txd)noexcept{try{if(!dff||!txd||modelLease)return 0;modelLease=Next();modelTxd=CTxdStore::AddTxdSlot("re3_scene_attachment");if(modelTxd<0){ModelClose(nullptr,modelLease);return 0;}CTxdStore::AddRef(modelTxd);
 auto*stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,txd);if(!stream){ModelClose(nullptr,modelLease);return 0;}auto*dict=RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nullptr,nullptr)?rw::TexDictionary::streamRead(stream):nullptr;RwStreamClose(stream,nullptr);if(!dict){ModelClose(nullptr,modelLease);return 0;}CTxdStore::GetSlot(modelTxd)->texDict=dict;
 RwTexDictionaryForAllTextures(dict,[](RwTexture*t,void*)->RwTexture*{if(t->raster)t->raster=rw::Raster::convertTexToCurrentPlatform(t->raster);Re3CompleteTextureMips(t);return t;},nullptr);
 struct TxdScope{TxdScope(int id){CTxdStore::PushCurrentTxd();CTxdStore::SetCurrentTxd(id);}~TxdScope(){CTxdStore::PopCurrentTxd();}}scope(modelTxd);
 stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,dff);if(stream){if(RwStreamFindChunk(stream,rwID_CLUMP,nullptr,nullptr))model=RpClumpStreamRead(stream);RwStreamClose(stream,nullptr);}if(!model){ModelClose(nullptr,modelLease);return 0;}return modelLease;
 }catch(...){ModelClose(nullptr,modelLease);return 0;}}
void Text(void*,const Re3MenuText*t,uint32_t shadow,Re3MenuColour colour){if(!t||t->size<sizeof(*t)||!t->text||t->width<=0||shadow>8)return;const auto saved=CFont::Details;
 CFont::SetJustifyOff();CFont::SetRightJustifyOff();CFont::SetCentreOff();CFont::SetBackgroundOff();if(t->alignment==1){CFont::SetCentreOn();CFont::SetCentreSize(t->width);}else if(t->alignment==2)CFont::SetRightJustifyOn();else CFont::SetWrapx(t->x+t->width);
 CFont::SetFontStyle(FONT_BANK);CFont::SetScale(t->scale_x,t->scale_y);CFont::SetColor(CRGBA(t->colour.r,t->colour.g,t->colour.b,t->colour.a));CFont::SetDropShadowPosition(shadow);CFont::SetDropColor(CRGBA(colour.r,colour.g,colour.b,colour.a));CFont::PrintString(t->x,t->y,const_cast<wchar*>(reinterpret_cast<const wchar*>(t->text)));CFont::DrawFonts();CFont::Details=saved;
}
Re3DarkelSceneHost host{sizeof(host),1,nullptr,nullptr,Frame,Begin,End,SoundCreate,CloseSound,SoundState,SoundCommand,ModelOpen,ModelClose,Text};
RpAtomic* Palm(RpAtomic*atomic,void*){if(!arm[2].frame||RpAtomicGetFrame(atomic)!=arm[2].frame)return atomic;auto*g=RpAtomicGetGeometry(atomic);if(!g||RpGeometryGetNumVertices(g)<=0)return atomic;auto*v=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(g,0));if(!v)return atomic;RwV3d lo=v[0],hi=v[0];for(int i=1;i<RpGeometryGetNumVertices(g);++i){lo.x=std::min(lo.x,v[i].x);lo.y=std::min(lo.y,v[i].y);lo.z=std::min(lo.z,v[i].z);hi.x=std::max(hi.x,v[i].x);hi.y=std::max(hi.y,v[i].y);hi.z=std::max(hi.z,v[i].z);}palmLocal={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f,(lo.z+hi.z)*.5f};return atomic;}
}
const Re3DarkelSceneHost* Re3DarkelSceneNative(){host.canvas=Re3MenuCanvas();return &host;}
uint32_t Re3DarkelSceneAvailable(void*,int32_t job){const auto*s=Api();return s?s->available(s->user,job):0;}
uint32_t Re3DarkelSceneStart(void*,int32_t job,const Re3DarkelPoint*floor){const auto*s=Api();return s?s->start(s->user,Re3DarkelSceneNative(),job,floor):0;}
uint32_t Re3DarkelSceneState(void*){const auto*s=Api();return s?s->state(s->user,Re3DarkelSceneNative()):0;}
void Re3DarkelSceneStop(void*){if(const auto*s=Api())s->stop(s->user,Re3DarkelSceneNative());End(nullptr,sceneLease);for(auto&s:sounds)CloseSound(nullptr,s.lease);ModelClose(nullptr,modelLease);}
bool Re3DarkelCutsceneActive(){const auto*s=Api();return s&&s->active(s->user);}
std::string Re3DarkelCutsceneFile(const char*file){const auto*s=Api();const char*path=s?s->file(s->user,file):nullptr;return path?path:"";}
void Re3DarkelCutsceneAudio(){if(const auto*s=Api())s->audio(s->user,Re3DarkelSceneNative());}
void Re3DarkelCutsceneDraw(){if(const auto*s=Api()){Re3FontScope scope(RE3_FONT_SUBTITLE);s->draw(s->user,Re3DarkelSceneNative());}}
void Re3DarkelCutscenePose(CEntity*entity){if(!sceneLease||posedHead||!CCutsceneMgr::IsRunning()||(entity!=actors[0]&&entity!=actors[1]))return;const auto*s=Api();if(!s)return;BoneState target,left,right;auto*other=entity==actors[0]?actors[1]:actors[0];if(!ReadBone(entity,BONE_head,head)||!ReadBone(other,BONE_head,target)||!ReadBone(entity,BONE_upperarml,left)||!ReadBone(entity,BONE_upperarmr,right))return;
 Re3DarkelHeadFrame frame{sizeof(frame),uint32_t(CCutsceneMgr::GetCutsceneTimeInMilleseconds()),Copy(head.world),Copy(CVector(target.world.pos)),Copy(CVector(left.world.pos)),Copy(CVector(right.world.pos))};Matrix out{};if(s->head(s->user,&frame,&out)&&Finite(out)){
        auto transform = Copy(out);
        if (entity == actors[0])
            DarkelPerformance::current().begin(entity->GetClump(), head.frame, transform, frame.time);
        WriteBone(head, transform);
        posedHead = entity;}
}
void Re3DarkelCutsceneRestorePose(CEntity*entity){if(entity==posedHead){DarkelPerformance::current().restore(true);RestoreBone(head);posedHead=nullptr;}}
void Re3DarkelCanePose(CEntity*entity){if(!sceneLease||entity!=actors[0]||!model||posedArm||!CCutsceneMgr::IsRunning())return;const auto*s=Api();if(!s)return;constexpr int tags[]={BONE_upperarmr,BONE_lowerarmr,BONE_Rhand};for(int i=0;i<3;++i)if(!ReadBone(entity,tags[i],arm[i]))return;BoneState left;if(!ReadBone(entity,BONE_upperarml,left))return;if(!palmReady){palmLocal={};if(arm[2].frame)RpClumpForAllAtomics(entity->GetClump(),Palm,nullptr);palmReady=true;}
 Re3DarkelArmFrame frame{sizeof(frame),uint32_t(CCutsceneMgr::GetCutsceneTimeInMilleseconds()),{Copy(arm[0].world),Copy(arm[1].world),Copy(arm[2].world)},Copy(CVector(left.world.pos)),Copy(CVector(palmLocal))};Re3DarkelArmResult out{};out.size=sizeof(out);if(!s->arm(s->user,&frame,&out)||out.model!=modelLease||!Finite(out.cane))return;for(const auto&m:out.arm)if(!Finite(m))return;for(int i=0;i<3;++i)WriteBone(arm[i],Copy(out.arm[i]));caneWorld=Copy(out.cane);posedModel=out.model;posedArm=true;
}
void Re3DarkelCaneRender(CEntity*entity){if(entity!=actors[0]||!posedArm)return;if(model&&posedModel==modelLease){auto*frame=RpClumpGetFrame(model);if(frame){*RwFrameGetMatrix(frame)=caneWorld;RwFrameUpdateObjects(frame);RpClumpRender(model);}}RestoreArm();}
