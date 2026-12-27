#pragma once
#include "ScriptAreaService.h"
class CRunningScript;class CVector;class C3dMarker;class CMatrix;
class Re3ScriptAreaScope {CRunningScript* owner;CRunningScript* previous;uint64_t lease=0;public:explicit Re3ScriptAreaScope(CRunningScript*);~Re3ScriptAreaScope();Re3ScriptAreaScope(const Re3ScriptAreaScope&)=delete;};
class Re3ScriptAreaCommandScope {uint64_t lease=0;public:explicit Re3ScriptAreaCommandScope(CRunningScript*);~Re3ScriptAreaCommandScope();Re3ScriptAreaCommandScope(const Re3ScriptAreaCommandScope&)=delete;};
void Re3ScriptAreasForget(CRunningScript*);
void Re3ScriptAreasReset();
void Re3ScriptAreasDraw();
void Re3QueueScriptArea(unsigned,const CVector&,float,unsigned char,unsigned short,float,unsigned char,unsigned char,unsigned char);
void Re3PlaceScriptDome(unsigned,CVector,float,unsigned char,unsigned short,float,unsigned char,unsigned char,unsigned char);
const char* Re3ScriptAreaModelFile(const char*);
void Re3ScriptMarkerLights(unsigned short);
Re3ScriptMarkerRender Re3ScriptMarkerLightPolicy(unsigned short);
void Re3ApplyScriptMarkerLights(const Re3ScriptMarkerRender&);
Re3ScriptMarkerRender Re3ScriptMarkerLayerPolicy(unsigned short);
void Re3ScriptMarkerLayers(C3dMarker*, CMatrix&, const Re3ScriptMarkerRender&);
void Re3ScriptMarkerLayers(C3dMarker*,CMatrix&);
float Re3ScriptMarkerGroundOffset(unsigned short,float);
