#include "common.h"
#include "ScriptAreaHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "HudHost.h"
#include "Script.h"
#include "SpecialFX.h"
#include "Replay.h"
#include "World.h"
#include "Lights.h"
#include <array>
#include <cstring>
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
std::array<uint64_t,MAX_NUM_SCRIPTS> tokens{};uint64_t sequence=0;CRunningScript*executing=nullptr;
const Re3ScriptAreaService* Api(){const auto*h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto*c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(script_areas)||!c->script_areas)return nullptr;const auto*s=c->script_areas;return s->size>=sizeof(*s)&&s->version==1?s:nullptr;}
int Index(CRunningScript*s){const auto p=reinterpret_cast<uintptr_t>(s),base=reinterpret_cast<uintptr_t>(CTheScripts::ScriptsArray);if(!s||p<base||p-base>=sizeof(CTheScripts::ScriptsArray)||(p-base)%sizeof(CRunningScript))return -1;return int((p-base)/sizeof(CRunningScript));}
uint64_t Token(CRunningScript*s){const int i=Index(s);if(i<0)return 0;if(!tokens[i]){if(++sequence==0)++sequence;tokens[i]=sequence;}return tokens[i];}
Re3ScriptThread Copy(CRunningScript*s,bool create=true){Re3ScriptThread out{};out.size=sizeof(out);const int index=Index(s);out.token=create?Token(s):index>=0?tokens[index]:0;if(!out.token)return out;out.ip=s->m_nIp;out.depth=s->m_nStackPointer;out.main_size=CTheScripts::MainScriptSize;out.space_size=SIZE_SCRIPT_SPACE;out.mission_base=SIZE_MAIN_SCRIPT;std::memcpy(out.name,s->m_abScriptName,8);return out;}
uint32_t Alive(void*,uint64_t token){if(!token)return 0;for(auto*p=CTheScripts::pActiveScripts;p;p=p->next){const int i=Index(p);if(i>=0&&tokens[i]==token)return 1;}return 0;}
uint32_t Hash(void*,uint32_t begin,uint32_t size,uint64_t*out){if(!out||begin>SIZE_SCRIPT_SPACE||size>SIZE_SCRIPT_SPACE-begin)return 0;uint64_t h=14695981039346656037ull;for(uint32_t i=begin;i<begin+size;++i){h^=CTheScripts::ScriptSpace[i];h*=1099511628211ull;}*out=h;return 1;}
bool Finite(const Re3DarkelPoint*p){return p&&std::isfinite(p->x)&&std::isfinite(p->y)&&std::isfinite(p->z);}
uint32_t Place(void*,const Re3ScriptArea*a,Re3MenuColour c,Re3ScriptMarker*out){if(!a||!out||!Finite(&a->position)||!std::isfinite(a->radius)||a->radius<=0||a->radius>10000||!std::isfinite(a->fraction))return 0;CVector point(a->position.x,a->position.y,a->position.z);auto*m=C3dMarkers::PlaceMarker(a->id,MARKERTYPE_CYLINDER,point,a->radius,c.r,c.g,c.b,c.a,a->period,a->fraction,0);if(!m)return 0;const auto slot=m-C3dMarkers::m_aMarkerArray;if(slot<0||slot>=NUM3DMARKERS)return 0;m->m_Color={c.r,c.g,c.b,c.a};*out={uint32_t(slot),m->m_nIdentifier,m->m_nStartTime,uint64_t(reinterpret_cast<uintptr_t>(m->m_pAtomic)),m->m_fSize,m->m_fStdSize};return 1;}
void Update(void*,const Re3ScriptMarker*s,const Re3DarkelPoint*at,float size,float standard){if(!s||s->slot>=NUM3DMARKERS||!Finite(at)||!std::isfinite(size)||!std::isfinite(standard)||size<=0||size>10000||standard<=0||standard>10000)return;auto&m=C3dMarkers::m_aMarkerArray[s->slot];if(!m.m_bIsUsed||m.m_nIdentifier!=s->id||m.m_nStartTime!=s->start||uint64_t(reinterpret_cast<uintptr_t>(m.m_pAtomic))!=s->token)return;m.m_Matrix.SetTranslate(at->x,at->y,at->z);m.m_fSize=size;m.m_fStdSize=standard;}
float Ground(void*,const Re3DarkelPoint*at){return Finite(at)?CWorld::FindGroundZFor3DCoord(at->x,at->y,at->z,nullptr):0;}
Re3ScriptAreaHost host{sizeof(host),1,NUM3DMARKERS,nullptr,Alive,Hash,Place,Update,Ground};
uint32_t Role(uint16 type){return type==MARKERTYPE_CYLINDER?1u:type==MARKERTYPE_ARROW?2u:0u;}
Re3ScriptMarkerRender Render(uint16 type){Re3ScriptMarkerRender out{sizeof(out),1,1,0,0,0};if(const auto*s=Api())s->render(s->user,Role(type),&out);return out;}
}
Re3ScriptAreaScope::Re3ScriptAreaScope(CRunningScript*s):owner(s),previous(executing){if(const auto*a=Api()){const auto frame=Copy(s);lease=a->scope_begin(a->user,&host,&frame);}executing=s;}
Re3ScriptAreaScope::~Re3ScriptAreaScope(){if(const auto*a=Api()){const auto frame=Copy(owner,false);a->scope_end(a->user,lease,&frame);}executing=previous;}
Re3ScriptAreaCommandScope::Re3ScriptAreaCommandScope(CRunningScript*s){if(const auto*a=Api()){const auto frame=Copy(s);lease=a->command_begin(a->user,&frame);}}
Re3ScriptAreaCommandScope::~Re3ScriptAreaCommandScope(){if(const auto*a=Api())a->command_end(a->user,lease);}
void Re3ScriptAreasForget(CRunningScript*s){const int i=Index(s);if(i>=0){if(const auto*a=Api())a->forget(a->user,tokens[i]);tokens[i]=0;}if(executing==s)executing=nullptr;}
void Re3ScriptAreasReset(){if(const auto*a=Api())a->reset(a->user);tokens={};executing=nullptr;}
void Re3ScriptAreasDraw(){if(const auto*a=Api())a->draw(a->user,&host,CReplay::IsPlayingBack());}
void Re3QueueScriptArea(unsigned id,const CVector&p,float radius,unsigned char alpha,unsigned short period,float fraction,unsigned char r,unsigned char g,unsigned char b){const auto*a=Api();if(!a){auto point=p;C3dMarkers::PlaceMarkerSet(id,MARKERTYPE_CYLINDER,point,radius,r,g,b,alpha,period,fraction,0);return;}const auto frame=Copy(executing);const Re3ScriptArea area{id,{p.x,p.y,p.z},radius,alpha,period,fraction};a->queue(a->user,&host,&frame,&area);}
void Re3PlaceScriptDome(unsigned id,CVector p,float radius,unsigned char alpha,unsigned short period,float fraction,unsigned char r,unsigned char g,unsigned char b){const auto*a=Api();if(!a){C3dMarkers::PlaceMarkerSet(id,MARKERTYPE_CYLINDER,p,radius,r,g,b,alpha,period,fraction,0);return;}const Re3ScriptArea area{id,{p.x,p.y,p.z},radius,alpha,period,fraction};a->place(a->user,&host,&area);}
const char* Re3ScriptAreaModelFile(const char*original){const auto*a=Api();const auto*path=a?a->model(a->user,original):nullptr;return path?path:original;}
Re3ScriptMarkerRender Re3ScriptMarkerLightPolicy(unsigned short type) { return Render(type); }
void Re3ScriptMarkerLights(unsigned short type) { Re3ApplyScriptMarkerLights(Re3ScriptMarkerLightPolicy(type)); }
void Re3ApplyScriptMarkerLights(const Re3ScriptMarkerRender& policy)
{
    if (!policy.light || !std::isfinite(policy.ambient) || !std::isfinite(policy.directional) ||
        policy.ambient < 0 || policy.ambient > 1 || policy.directional < 0 || policy.directional > 1)
        return;
    const RwRGBAReal ambient{policy.ambient, policy.ambient, policy.ambient, 1};
    const RwRGBAReal directional{policy.directional, policy.directional, policy.directional, 1};
    RpLightSetColor(pAmbient, &ambient);
    RpLightSetColor(pDirect, &directional);
}
Re3ScriptMarkerRender Re3ScriptMarkerLayerPolicy(unsigned short type)
{
    auto policy = Render(type);
    if (policy.layers < 2 || policy.layers > 4 || !std::isfinite(policy.scale) || policy.scale <= 0 || policy.scale > 1) {
        policy.layers = 1;
        policy.scale = 1.f;
    }
    return policy;
}
void Re3ScriptMarkerLayers(C3dMarker* marker, CMatrix& matrix, const Re3ScriptMarkerRender& policy)
{
    for (uint32_t layer = 1; layer < policy.layers; ++layer) {
        matrix.Scale(policy.scale);
        matrix.UpdateRW();
        RwFrameUpdateObjects(RpAtomicGetFrame(marker->m_pAtomic));
        RpAtomicRender(marker->m_pAtomic);
    }
}
void Re3ScriptMarkerLayers(C3dMarker* marker, CMatrix& matrix)
{
    if (marker && marker->m_pAtomic)
        Re3ScriptMarkerLayers(marker, matrix, Re3ScriptMarkerLayerPolicy(marker->m_nType));
}
float Re3ScriptMarkerGroundOffset(unsigned short type,float original){const auto*a=Api();if(!a)return original;const auto result=a->ground_offset(a->user,Role(type),original);return std::isfinite(result)?result:original;}
