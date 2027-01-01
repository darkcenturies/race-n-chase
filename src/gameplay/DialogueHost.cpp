#ifdef RW_D3D9
#define WITHD3D
#endif
#include "common.h"
#include "CollectionFeatures.h"
#include "DialogueHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "TxdStore.h"
#include "RwHelper.h"
#include "VisibilityPlugins.h"
#include "Sprite2d.h"
#include "Timer.h"
#include "Camera.h"
#include "CutsceneMgr.h"
#include "Hud.h"
#include "Messages.h"
#include "Text.h"
#include "Frontend.h"
#include "PlayerPed.h"
#include "World.h"
#include "Vehicle.h"
#include "CutsceneObject.h"
#include "Bones.h"
#include "ModelIndices.h"
#include "AnimManager.h"
#include "AnimationId.h"
#include "Script.h"
#include "RpAnimBlend.h"
#include "AnimBlendClumpData.h"
#include "main.h"
#include <rpskin.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <fstream>
#include <map>
#include <string>
#include <vector>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
namespace {
struct DialogueAssets {
 std::string event,title,idle,portraits,keys,voice,receiver,speaker,fontSlot,fontTexture;
};
const DialogueAssets& Assets(){
 static const auto assets=[]() -> DialogueAssets {
  DialogueAssets d;
  auto token=[](const std::string& s){
   return !s.empty() && s.size()<=64 &&
          s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos;
  };
  for(const auto& row:ModData::Rows("scripts")){
   if(row.empty())continue;
   if(row[0]=="handoff"){
    if(!d.event.empty() || row.size()!=3 || row[1].empty() || row[1].size()>64 ||
       row[1].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-:")!=std::string::npos ||
       !token(row[2]) || row[2].size()>8)return {};
    d.event=row[1]; d.title=row[2];
   }else if(row[0]=="portraits"){
    if(!d.idle.empty() || row.size()!=10)return {};
    for(size_t i=1;i<row.size();++i)if(!token(row[i]))return {};
    const auto root="modloader/"+row[1]+"/";
    d.idle=root+row[2]+".anm";
    d.portraits=root+"portraits/"+row[3];
    d.keys=root+row[4];
    d.voice=root+row[5]+".wav";
    d.receiver=row[6]; d.speaker=row[7]; d.fontSlot=row[8]; d.fontTexture=row[9];
   }
  }
  return d;
 }();
 return assets;
}
const Re3DialogueService* Service(){if(!CollectionFeatures::Portraits() || Assets().idle.empty())return nullptr;const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(dialogue)||!c->dialogue)return nullptr;return c->dialogue->size>=sizeof(Re3DialogueService)&&c->dialogue->version==1?c->dialogue:nullptr;}
uint64_t FontImage(void*,Re3MenuImage* info){const int slot=CTxdStore::FindTxdSlot(Assets().fontSlot.c_str());const auto* store=slot>=0?CTxdStore::GetSlot(slot):nullptr;auto* texture=store&&store->texDict?RwTexDictionaryFindNamedTexture(store->texDict,Assets().fontTexture.c_str()):nullptr;return texture?Re3MenuCopyRasterImage(texture->raster,info):0;}
struct Portrait {RpClump* clump=nullptr;int txd=-1;std::array<float,7> fit{};};
std::map<std::string,Portrait> portraits;RwCamera* camera=nullptr;RwRaster* depth=nullptr;CSprite2d sprite;RpLight* ambient=nullptr;RpLight* handsetKey=nullptr;RpHAnimAnimation* idle=nullptr;
struct ScriptReply{uint32 ip,until;};std::map<CRunningScript*,ScriptReply> scriptReplies;bool finishReplyUsed=false;uint32 finishReplyUntil=0;bool bridgePending=false,introPlaying=false;uint32 bridgeUntil=0;bool tutorialDeferred=false;uint32 tutorialDuration=0;uint16 tutorialStyle=0;
std::string loadedAudio;CCutsceneObject* phoneActor=nullptr;bool phonePoseReady=false;CVector phoneSource,phoneTarget,phonePosition;float phoneHeading=0,phoneFootZ=0;
ALuint voiceSource=0,voiceBuffer=0;bool voicePaused=false;
ALuint keySource=0,keyBuffer=0;ALCcontext* audioContext=nullptr;std::array<std::vector<int16_t>,3> keyPcm;
struct States {
 static constexpr int ids[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND,rw::CULLMODE};
 std::array<rw::uint32,sizeof(ids)/sizeof(ids[0])> values{};RwRaster* raster=nullptr;
 States(){for(size_t i=0;i<values.size();++i)values[i]=rw::GetRenderState(ids[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);}
 ~States(){for(size_t i=0;i<values.size();++i)rw::SetRenderState(ids[i],values[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
bool PortraitDepth(){
#ifdef RW_D3D9
 // librw inherits window MSAA for every Z raster. This camera renders to a
 // single-sample texture, so its private depth surface must match that target.
 if(!depth)return false;auto* native=GETD3DRASTEREXT(depth);auto* old=static_cast<IDirect3DSurface9*>(native->texture);D3DSURFACE_DESC desc{};
 if(!old||FAILED(old->GetDesc(&desc)))return false;if(desc.MultiSampleType==D3DMULTISAMPLE_NONE)return true;
 IDirect3DSurface9* single=nullptr;if(FAILED(rw::d3d::d3ddevice->CreateDepthStencilSurface(256,192,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&single,nullptr)))return false;
 native->texture=single;old->Release();
#endif
 return true;
}
bool Init(){if(!CollectionFeatures::Portraits() || Assets().idle.empty())return false;if(camera)return idle!=nullptr&&PortraitDepth();camera=RwCameraCreate();if(!camera)return false;auto* frame=RwFrameCreate();if(!frame){RwCameraDestroy(camera);camera=nullptr;return false;}RwCameraSetFrame(camera,frame);auto* colour=RwRasterCreate(256,192,32,rwRASTERTYPECAMERATEXTURE|rwRASTERFORMAT8888);depth=RwRasterCreate(256,192,0,rwRASTERTYPEZBUFFER);if(!colour||!depth){if(colour)RwRasterDestroy(colour);if(depth)RwRasterDestroy(depth);depth=nullptr;RwCameraSetFrame(camera,nullptr);RwCameraDestroy(camera);camera=nullptr;RwFrameDestroy(frame);return false;}RwCameraSetRaster(camera,colour);RwCameraSetZRaster(camera,depth);RwCameraSetNearClipPlane(camera,.05f);RwCameraSetFarClipPlane(camera,10);sprite.m_pTexture=RwTextureCreate(colour);RwTextureSetFilterMode(sprite.m_pTexture,rwFILTERLINEAR);RwTextureSetAddressing(sprite.m_pTexture,rwTEXTUREADDRESSCLAMP);ambient=RpLightCreate(rpLIGHTAMBIENT);RwRGBAReal light{.85f,.85f,.85f,1};RpLightSetColor(ambient,&light);handsetKey=RpLightCreate(rpLIGHTDIRECTIONAL);auto* keyFrame=RwFrameCreate();RpLightSetFrame(handsetKey,keyFrame);RwV3d keyX{1,0,0},keyZ{0,0,1};RwFrameRotate(keyFrame,&keyX,135,rwCOMBINEREPLACE);RwFrameRotate(keyFrame,&keyZ,35,rwCOMBINEPOSTCONCAT);RwRGBAReal keyColour{1.6f,1.6f,1.6f,1};RpLightSetColor(handsetKey,&keyColour);auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,Assets().idle.c_str());if(stream){if(RwStreamFindChunk(stream,rwID_HANIMANIMATION,nullptr,nullptr))idle=RpHAnimAnimationStreamRead(stream);RwStreamClose(stream,nullptr);}return idle!=nullptr&&PortraitDepth();}
Portrait* Load(const char* speaker){if(!speaker||!*speaker)return nullptr;std::string name(speaker);if(name.size()>31||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return nullptr;auto found=portraits.find(name);if(found!=portraits.end())return &found->second;if(portraits.size()>=32)return nullptr;Portrait p;const auto prefix=Assets().portraits+name;std::ifstream fit(prefix+".fit");for(auto& value:p.fit)if(!(fit>>value)||!std::isfinite(value))return nullptr;if(p.fit[2]<=0||p.fit[3]<=0||p.fit[5]<=.1f||p.fit[6]<40||p.fit[6]>200)return nullptr;p.txd=CTxdStore::AddTxdSlot(("dialogue-"+name).c_str());if(!CTxdStore::LoadTxd(p.txd,(prefix+".txd").c_str())){CTxdStore::RemoveTxdSlot(p.txd);return nullptr;}CTxdStore::AddRef(p.txd);CTxdStore::PushCurrentTxd();CTxdStore::SetCurrentTxd(p.txd);auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,(prefix+".dff").c_str());if(stream){if(RwStreamFindChunk(stream,rwID_CLUMP,nullptr,nullptr))p.clump=RpClumpStreamRead(stream);RwStreamClose(stream,nullptr);}CTxdStore::PopCurrentTxd();if(!p.clump){CTxdStore::RemoveRef(p.txd);CTxdStore::RemoveTxdSlot(p.txd);return nullptr;}auto* hierarchy=GetAnimHierarchyFromClump(p.clump);if(hierarchy){RpClumpForAllAtomics(p.clump,[](RpAtomic* a,void* data){RpSkinAtomicSetHAnimHierarchy(a,static_cast<RpHAnimHierarchy*>(data));return a;},hierarchy);RpHAnimHierarchySetFlags(hierarchy,(RpHAnimHierarchyFlag)(rpHANIMHIERARCHYUPDATEMODELLINGMATRICES|rpHANIMHIERARCHYUPDATELTMS));RpHAnimHierarchySetCurrentAnim(hierarchy,idle);RpHAnimHierarchyUpdateMatrices(hierarchy);}RpClumpForAllAtomics(p.clump,[](RpAtomic* a,void* ui){RpGeometryForAllMaterials(RpAtomicGetGeometry(a),[](RpMaterial* m,void* ui){if(ui){RpMaterialSetTexture(m,nullptr);RwRGBA charcoal{48,52,58,255};RpMaterialSetColor(m,&charcoal);m->surfaceProps.ambient=.3f;m->surfaceProps.diffuse=1.f;m->surfaceProps.specular=0.f;}else if(RpMaterialGetTexture(m)){RwRGBA white{255,255,255,255};RpMaterialSetColor(m,&white);}return m;},ui);return a;},name==Assets().receiver?reinterpret_cast<void*>(1):nullptr);return &portraits.emplace(name,p).first->second;}
float PortraitWidth(void*,const char* speaker){if(!Init())return 0;auto* p=Load(speaker);return p?150.f:0;}
uint32_t DrawPortrait(void*,const char* speaker,float seconds,float activity,float left,float top,float scale){if(!Init())return 0;auto* p=Load(speaker);if(!p)return 0;States states;const bool phone=Assets().receiver==speaker;const float yaw=phone?-.6f+.04f*std::sin(seconds*2.f):seconds>.7f?.10f*std::sin(seconds-.7f):0.f;RwV3d up{0,0,1};RwFrameRotate(RpClumpGetFrame(p->clump),&up,yaw*180.f/PI,rwCOMBINEREPLACE);if(phone){RwV3d axis{0,1,0};RwFrameRotate(RpClumpGetFrame(p->clump),&axis,(25.f+(activity?4.f*std::sin(seconds*23.f):.6f*std::sin(seconds*2.f))),rwCOMBINEPOSTCONCAT);}RwFrameUpdateObjects(RpClumpGetFrame(p->clump));auto* hierarchy=GetAnimHierarchyFromClump(p->clump);if(hierarchy)RpHAnimHierarchyUpdateMatrices(hierarchy);RwV2d view{p->fit[2]*150.f/p->fit[6],p->fit[3]};RwCameraSetViewWindow(camera,&view);RwCameraEndUpdate(Scene.camera);auto* frame=RwCameraGetFrame(camera);auto* matrix=RwFrameGetMatrix(frame);RwMatrixSetIdentity(matrix);const float cp=std::cos(p->fit[4]),sp=std::sin(p->fit[4]),distance=p->fit[5];matrix->right={1,0,0};matrix->up={0,-sp,cp};matrix->at={0,-cp,-sp};matrix->pos={p->fit[0],distance*cp,p->fit[1]+distance*sp};RwMatrixUpdate(matrix);RwFrameUpdateObjects(frame);RpWorldAddCamera(Scene.world,camera);RpWorldAddLight(Scene.world,ambient);if(phone)RpWorldAddLight(Scene.world,handsetKey);CVisibilityPlugins::SetRenderWareCamera(camera);RwRGBA clear{0,0,0,0};RwCameraClear(camera,&clear,rwCAMERACLEARIMAGE|rwCAMERACLEARZ);RwCameraBeginUpdate(camera);DefinedState();RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)TRUE);RpClumpRender(p->clump);RwCameraEndUpdate(camera);if(phone)RpWorldRemoveLight(Scene.world,handsetKey);RpWorldRemoveLight(Scene.world,ambient);RpWorldRemoveCamera(Scene.world,camera);CVisibilityPlugins::SetRenderWareCamera(Scene.camera);RwCameraBeginUpdate(Scene.camera);DefinedState();RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);sprite.Draw(CRect(left+9*scale,top+640*scale,left+(9+150.f)*scale,top+760*scale),CRGBA(255,255,255,255));
 return 1;}
void Keys(void*,const uint16_t* word,uint32_t length,float interval){if(!word||!length||length>96||!alcGetCurrentContext())return;auto* context=alcGetCurrentContext();if(audioContext && context!=audioContext){keySource=keyBuffer=0;for(auto& p:keyPcm)p.clear();}audioContext=context;if(!keySource){for(int i=0;i<3;++i){std::ifstream f(Assets().keys+std::to_string(i)+".pcm",std::ios::binary|std::ios::ate);if(!f||f.tellg()!=7200)return;keyPcm[i].resize(3600);f.seekg(0);f.read(reinterpret_cast<char*>(keyPcm[i].data()),7200);if(!f)return;}alGenBuffers(1,&keyBuffer);alGenSources(1,&keySource);alSourcei(keySource,AL_SOURCE_RELATIVE,AL_TRUE);alSourcef(keySource,AL_ROLLOFF_FACTOR,0);}const int step=int(std::clamp(interval,.012f,.04f)*48000);std::vector<int32_t> sum(size_t(step)*(length-1)+3600);for(uint32_t i=0;i<length;++i){const auto& key=keyPcm[(word[i]+i)%3];for(size_t j=0;j<key.size();++j)sum[size_t(i)*step+j]+=key[j];}std::vector<int16_t> pcm(sum.size());for(size_t i=0;i<sum.size();++i)pcm[i]=int16_t(std::clamp(sum[i],-32767,32767));alSourceStop(keySource);alSourcei(keySource,AL_BUFFER,0);alBufferData(keyBuffer,AL_FORMAT_MONO16,pcm.data(),ALsizei(pcm.size()*2),48000);alSourcei(keySource,AL_BUFFER,keyBuffer);alSourcef(keySource,AL_GAIN,.35f*float(CMenuManager::m_PrefsSfxVolume)/127.f);alSourcePlay(keySource);}
Re3DialogueFrame Frame(const uint16* text){auto* player=FindPlayerPed();Re3DialogueFrame f{sizeof(f),uint32_t(CCutsceneMgr::IsRunning()?CCutsceneMgr::GetCutsceneTimeInMilleseconds():CTimer::GetTimeInMillisecondsNonClipped()),(CTimer::GetIsPaused()||FrontEndMenuManager.m_bMenuActive)?1u:0u,(!player||player->DyingOrDead()||CHud::m_BigMessage[2][0])?1u:0u,CCutsceneMgr::IsRunning()?1u:0u,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),text,CCutsceneMgr::GetCutsceneName(),uint32_t(CCutsceneMgr::IsRunning()?CCutsceneMgr::GetCutsceneTimeInMilleseconds():0),0,(!CCutsceneMgr::IsRunning()&&!TheCamera.m_WideScreenOn)?1u:0u};return f;}
}
void Re3DialogueNote(const char* key,const uint16* text,uint32 duration){const auto* s=Service();if(s)s->note(s->user,key,text,duration);}
void Re3DialogueTick(){
 const auto* service=Service();
 if(!service&&!bridgePending&&!tutorialDeferred)return;
 const bool clearScreen=!CCutsceneMgr::IsRunning()&&TheCamera.GetScreenFadeStatus()==FADE_0&&
     !CHud::m_BigMessage[0][0]&&!CHud::m_BigMessage[1][0]&&!CHud::m_BigMessage[2][0];
 if(bridgePending&&clearScreen){
  bridgePending=false;
  const auto duration=Re3DialogueScriptReply(Assets().event.c_str());
  if(duration)bridgeUntil=CTimer::GetTimeInMillisecondsNonClipped()+duration;
 }
 auto frame=Frame(CHud::m_Message);frame.channel=2;
 const bool headed=service&&service->draw(service->user,nullptr,&frame);
 if(tutorialDeferred&&!bridgePending&&(!bridgeUntil||frame.time_ms>=bridgeUntil)&&!headed&&!frame.paused&&!frame.hidden&&clearScreen){
  tutorialDeferred=false;
  CMessages::AddBigMessage(TheText.Get(Assets().title.c_str()),tutorialDuration,tutorialStyle);
 }
if(alcGetCurrentContext()==audioContext){if(frame.paused){if(keySource)alSourceStop(keySource);if(voiceSource){ALint state=0;alGetSourcei(voiceSource,AL_SOURCE_STATE,&state);if(state==AL_PLAYING){alSourcePause(voiceSource);voicePaused=true;}}}else if(voicePaused){if(voiceSource)alSourcePlay(voiceSource);voicePaused=false;}}}
bool Re3DialogueDraw(const uint16* text){const auto* s=Service();if(!s)return false;const auto frame=Frame(text);const Re3DialogueHost host{sizeof(host),nullptr,Re3MenuCanvas(),DrawPortrait,Keys,PortraitWidth,FontImage};return s->draw(s->user,&host,&frame)!=0;}
void Re3DialogueReset(){scriptReplies.clear();finishReplyUsed=false;finishReplyUntil=0;bridgePending=introPlaying=false;bridgeUntil=0;tutorialDeferred=false;voicePaused=false;const auto* s=Service();if(s)s->reset(s->user);if(keySource&&alcGetCurrentContext()==audioContext)alSourceStop(keySource);if(voiceSource&&alcGetCurrentContext()==audioContext)alSourceStop(voiceSource);}
void Re3DialogueRelease(){Re3DialogueReset();Re3DialoguePhoneClear();const auto* s=Service();if(s)s->release(s->user);for(auto& pair:portraits){auto& p=pair.second;if(p.clump)RpClumpDestroy(p.clump);CTxdStore::RemoveRef(p.txd);CTxdStore::RemoveTxdSlot(p.txd);}portraits.clear();if(camera){RwCameraSetRaster(camera,nullptr);RwCameraSetZRaster(camera,nullptr);sprite.Delete();auto* frame=RwCameraGetFrame(camera);RwCameraSetFrame(camera,nullptr);RwCameraDestroy(camera);RwFrameDestroy(frame);camera=nullptr;}if(depth)RwRasterDestroy(depth);depth=nullptr;if(ambient)RpLightDestroy(ambient);ambient=nullptr;if(handsetKey){auto* f=RpLightGetFrame(handsetKey);RpLightSetFrame(handsetKey,nullptr);RpLightDestroy(handsetKey);RwFrameDestroy(f);handsetKey=nullptr;}if(idle)RpHAnimAnimationDestroy(idle);idle=nullptr;if(alcGetCurrentContext()==audioContext){if(voiceSource)alDeleteSources(1,&voiceSource);if(voiceBuffer)alDeleteBuffers(1,&voiceBuffer);if(keySource)alDeleteSources(1,&keySource);if(keyBuffer)alDeleteBuffers(1,&keyBuffer);}voicePaused=false;voiceSource=voiceBuffer=0;keySource=keyBuffer=0;audioContext=nullptr;for(auto& p:keyPcm)p.clear();}

void Re3DialogueAudioLoad(const char* name){finishReplyUsed=false;finishReplyUntil=0;loadedAudio.clear();if(name)for(int i=0;i<8&&name[i];++i)loadedAudio+=name[i];}
void Re3DialogueAudioPlay(){const auto* s=Service();if(s)s->audio(s->user,loadedAudio.c_str(),Frame(nullptr).time_ms);}
void Re3DialogueOverlay(){const auto* s=Service();if(!s)return;auto frame=Frame(CHud::m_Message);frame.channel=1;const Re3DialogueHost host{sizeof(host),nullptr,Re3MenuCanvas(),DrawPortrait,Keys,PortraitWidth,FontImage};s->draw(s->user,&host,&frame);}

void Re3DialogueCarjack(CPed* victim,CVehicle* vehicle){
 auto* player=FindPlayerPed();const auto* service=Service();
 if(!service||!player||!victim||!vehicle||victim==player||vehicle->pDriver!=victim||player->m_pMyVehicle!=vehicle||player->GetPedState()!=PED_CARJACK||CCutsceneMgr::IsRunning()||TheCamera.m_WideScreenOn)return;
 const auto now=CTimer::GetTimeInMillisecondsNonClipped();if(!alcGetCurrentContext())return;
 // A successful native grab is the event. Repeated state polling cannot replay it.
 if(audioContext&&audioContext!=alcGetCurrentContext()){voiceSource=voiceBuffer=keySource=keyBuffer=0;for(auto& p:keyPcm)p.clear();}if(!voiceBuffer){std::ifstream file(Assets().voice,std::ios::binary|std::ios::ate);if(!file||file.tellg()<44||file.tellg()>200000)return;std::vector<char> data(size_t(file.tellg()));file.seekg(0);file.read(data.data(),data.size());if(!file||memcmp(data.data(),"RIFF",4)||memcmp(data.data()+8,"WAVEfmt ",8))return;uint32_t rate=0,bytes=0;memcpy(&rate,data.data()+24,4);memcpy(&bytes,data.data()+40,4);if(data[20]!=1||data[22]!=1||data[34]!=16||memcmp(data.data()+36,"data",4)||bytes+44!=data.size()||rate!=8000)return;audioContext=alcGetCurrentContext();alGenBuffers(1,&voiceBuffer);alBufferData(voiceBuffer,AL_FORMAT_MONO16,data.data()+44,ALsizei(bytes),rate);alGenSources(1,&voiceSource);alSourcei(voiceSource,AL_SOURCE_RELATIVE,AL_TRUE);alSourcef(voiceSource,AL_ROLLOFF_FACTOR,0);alSourcei(voiceSource,AL_BUFFER,voiceBuffer);}
 if(!service->carjack(service->user,now))return;
 alSourcef(voiceSource,AL_GAIN,float(CMenuManager::m_PrefsSfxVolume)/127.f);alSourcePlay(voiceSource);
}

void Re3DialoguePhoneClear(){auto* old=phoneActor;phoneActor=nullptr;if(old)old->PruneReferences();phonePoseReady=false;}
void Re3DialoguePhoneActor(CCutsceneObject* object,int model){if(model!=0)return;Re3DialoguePhoneClear();phoneActor=object;if(phoneActor)phoneActor->RegisterReference(reinterpret_cast<CEntity**>(&phoneActor));}
static bool PhoneNode(RpClump* clump,int tag,CVector& at,CVector local=CVector(0,0,0)){
 if(IsClumpSkinned(clump)){auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);if(!hierarchy)return false;const int index=RpHAnimIDGetIndex(hierarchy,tag);if(index<0||index>=hierarchy->numNodes)return false;RwV3dTransformPoints(&at,&local,1,&RpHAnimHierarchyGetMatrixArray(hierarchy)[index]);return true;}
 auto* node=RpAnimBlendClumpFindFrame(clump,ConvertBoneTag2BoneName(tag));if(!node)return false;at=local;for(auto* frame=node->frame;frame;frame=RwFrameGetParent(frame))RwV3dTransformPoints(&at,&at,1,RwFrameGetMatrix(frame));return true;
}
bool Re3DialoguePhoneScene(){const auto* s=Service();return CCutsceneMgr::IsRunning()&&s&&s->phone_scene(s->user,CCutsceneMgr::GetCutsceneName());}
bool Re3DialoguePhoneCamera(CCam* view){if(!view||!phoneActor||!Re3DialoguePhoneScene())return false;
 auto* clump=phoneActor->GetClump();CVector leftFoot,rightFoot;if(!PhoneNode(clump,BONE_footl,leftFoot)||!PhoneNode(clump,BONE_footr,rightFoot))return false;
 auto feet=(leftFoot+rightFoot)*.5f;
 if(!phonePoseReady){CEntity* booths[8]{};int16 found=0;CWorld::FindObjectsOfTypeInRange(MI_PHONEBOOTH1,feet,8.f,true,&found,8,booths,true,false,false,true,true);if(!found)return false;auto* booth=booths[0];for(int i=1;i<found;++i)if((booths[i]->GetPosition()-feet).MagnitudeSqr()<(booth->GetPosition()-feet).MagnitudeSqr())booth=booths[i];
  CVector forward=booth->GetForward();forward.z=0;if(forward.MagnitudeSqr()<.01f)return false;forward.Normalise();phoneHeading=std::atan2(-forward.x,forward.y);const auto stand=booth->GetPosition()-forward*.7f;phoneFootZ=feet.z;phonePosition=CVector(stand.x,stand.y,feet.z+phoneActor->GetDistanceFromCentreOfMassToBaseOfModel());
  // The standard gameplay telephone pose faces the cabinet, unlike the
  // original cinematic PLAYER animation which turns out toward its camera.
  RpAnimBlendClumpRemoveAllAssociations(clump);CAnimManager::BlendAnimation(clump,ASSOCGRP_STD,ANIM_STD_IDLE,8.f);CAnimManager::BlendAnimation(clump,ASSOCGRP_STD,ANIM_STD_PHONE_TALK,8.f);phonePoseReady=true;
 }
 phoneActor->SetOrientation(0,0,phoneHeading);phoneActor->SetPosition(phonePosition);phoneActor->m_vecMoveSpeed=CVector(0,0,0);phoneActor->GetMatrix().UpdateRW();phoneActor->UpdateRwFrame();if(IsClumpSkinned(clump))phoneActor->UpdateRpHAnim();
 const CVector forward(-std::sin(phoneHeading),std::cos(phoneHeading),0);
 // Fit the standard animation's actual hip axis, including selected skins
 // whose authored rest basis differs from the native player's basis.
 CVector hipL,hipR;if(PhoneNode(clump,BONE_upperlegl,hipL)&&PhoneNode(clump,BONE_upperlegr,hipR)){
  CVector right=hipR-hipL;right.z=0;if(right.MagnitudeSqr()>.001f){right.Normalise();const auto facing=CrossProduct(CVector(0,0,1),right);const float correction=std::atan2(CrossProduct(facing,forward).z,DotProduct(facing,forward));phoneActor->SetOrientation(0,0,phoneHeading+correction);}
 }
 if(PhoneNode(clump,BONE_footl,leftFoot)&&PhoneNode(clump,BONE_footr,rightFoot))phonePosition.z+=phoneFootZ-(leftFoot.z+rightFoot.z)*.5f;
 phoneActor->SetPosition(phonePosition);phoneActor->GetMatrix().UpdateRW();phoneActor->UpdateRwFrame();if(IsClumpSkinned(clump))phoneActor->UpdateRpHAnim();
 feet=phonePosition-CVector(0,0,phoneActor->GetDistanceFromCentreOfMassToBaseOfModel());
 phoneTarget=feet+CVector(0,0,.95f);phoneSource=feet-forward*3.5f+CVector(0,0,1.5f);
 view->Source=phoneSource;view->Front=phoneTarget-phoneSource;view->Front.Normalise();view->Up=CVector(0,0,1);const auto left=CrossProduct(view->Up,view->Front);view->Up=CrossProduct(view->Front,left);view->Up.Normalise();view->FOV=DefaultFOV;view->m_cvecTargetCoorsForFudgeInter=phoneTarget;return true;}

void Re3DialoguePhoneRender(CCutsceneObject* actor){
 if(actor!=phoneActor||!phonePoseReady||!Re3DialoguePhoneScene()||!Init())return;
 auto* receiver=Load(Assets().receiver.c_str());if(!receiver)return;CVector hand;
 if(!PhoneNode(actor->GetClump(),BONE_Lhand,hand))return;
 const CVector forward(-std::sin(phoneHeading),std::cos(phoneHeading),0),right(forward.y,-forward.x,0);
 auto* frame=RpClumpGetFrame(receiver->clump);auto* matrix=RwFrameGetMatrix(frame);RwMatrixSetIdentity(matrix);
 matrix->right=forward;matrix->up=-right;matrix->at=CVector(0,0,1);matrix->pos=hand-right*.025f;RwMatrixUpdate(matrix);RwFrameUpdateObjects(frame);
 if(auto* hierarchy=GetAnimHierarchyFromClump(receiver->clump))RpHAnimHierarchyUpdateMatrices(hierarchy);
 States states;RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)TRUE);RpClumpRender(receiver->clump);
}

uint32 Re3DialogueScriptReply(const char* event){const auto* s=Service();if(!s||!s->reply||!Init()||!Load(Assets().speaker.c_str()))return 0;const Re3DialogueHost host{sizeof(host),nullptr,Re3MenuCanvas(),DrawPortrait,Keys,PortraitWidth,FontImage};return s->reply(s->user,&host,event,Frame(nullptr).time_ms);}
bool Re3DialogueBeforeAudio(CRunningScript* script,const char* name){
 if(!script||!name)return false;const uint32 ip=script->m_nIp-10,now=CTimer::GetTimeInMillisecondsNonClipped();auto found=scriptReplies.find(script);
 if(found!=scriptReplies.end()&&found->second.ip==ip){if(now>=found->second.until){scriptReplies.erase(found);return false;}script->m_nIp=ip;return true;}
 std::string event="before:";for(int i=0;i<8&&name[i];++i)event+=char(std::toupper(static_cast<unsigned char>(name[i])));const auto duration=Re3DialogueScriptReply(event.c_str());if(!duration)return false;scriptReplies[script]={ip,now+duration};script->m_nIp=ip;return true;
}
bool Re3DialogueAudioFinished(bool finished){if(!finished)return false;const auto now=CTimer::GetTimeInMillisecondsNonClipped();if(finishReplyUntil){if(now<finishReplyUntil)return false;finishReplyUntil=0;return true;}if(finishReplyUsed)return true;finishReplyUsed=true;std::string event="after:";for(char c:loadedAudio)event+=char(std::toupper(static_cast<unsigned char>(c)));const auto duration=Re3DialogueScriptReply(event.c_str());if(duration){finishReplyUntil=now+duration;return false;}return true;}
// INTRO's common handoff is reached after both the normal movie and its
// script-owned press/release skip branch, even when the opening scene never loads.
void Re3DialogueIntroState(bool playing){
 if(playing){
  introPlaying=true;
 }else if(introPlaying){
  introPlaying=false;
  const auto* service=Service();
  bridgePending=service&&service->reply&&!Assets().event.empty();
 }
}

// Defer only the title event. The script still initializes weather, clock,
// wanted level and mission state in their original order.
bool Re3DialogueBigMessage(const char* key,uint32 duration,uint16 style){
 if(!key||Assets().title!=key||(!bridgePending&&(!bridgeUntil||CTimer::GetTimeInMillisecondsNonClipped()>=bridgeUntil)))return false;
 tutorialDeferred=true;tutorialDuration=duration;tutorialStyle=style;return true;
}
// Keep native mission speech from playing over the unvoiced opening exchange.
// LOAD remains native; only PLAY yields its own no-argument opcode.
bool Re3DialogueBeforePlay(CRunningScript* script){
 if(!script||script->m_nIp<2||(!bridgePending&&(!bridgeUntil||CTimer::GetTimeInMillisecondsNonClipped()>=bridgeUntil)))return false;
 script->m_nIp-=2;return true;
}
