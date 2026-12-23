"""Generated active-SCM loop metadata for module policy, never native engine data."""
import argparse,re
from pathlib import Path
from tools.source_script_area_layout import loop_ranges,fingerprint,MISSION_BASE
from tools.scm_gta3 import decode
ROOT=Path(__file__).resolve().parents[1]
def metadata():
    from tools.game_workspace import plan
    from tools.game_content import select
    source=select(plan(ROOT/'game'))['gta3d-campaign/data/main.scm'];data=source.read_bytes()
    rows=re.findall(r'\{(?:"([A-Z0-9_]+)"|nullptr),"([snv]*)",(?:true|false)\}',(ROOT/'src/val/MissionFlowSchema.h').read_text())
    schema={i:(name,[{'s':'ARGTYPE_STRING','v':'ARGUMENTS','n':'ARGTYPE_INT'}[c] for c in args]) for i,(name,args) in enumerate(rows) if name}
    _,sections=decode(data,schema);loops=[];bodies=[]
    for section in sections:
        ranges=loop_ranges(section)
        if not ranges:continue
        first=len(loops);loops.extend(ranges);mission=section['index']>=0
        names=sorted({str(c['args'][0]['value'])[:8].lower() for c in section['commands'] if c['name']=='SCRIPT_NAME'}) if mission else ['']
        for name in names:bodies.append((name,MISSION_BASE if mission else section['start'],section['end']-section['start'],fingerprint(data[section['start']:section['end']]),mission,first,len(ranges)))
    lines=['#pragma once','#include <cstdint>','struct Re3AreaLoop {uint32_t begin,end;};','struct Re3AreaBody {const char* name;uint32_t start,size;uint64_t hash;bool mission;uint32_t first,count;};','inline constexpr Re3AreaLoop re3AreaLoops[]={']
    lines+=['{%d,%d},'%row for row in loops];lines+=['};','inline constexpr Re3AreaBody re3AreaBodies[]={']
    lines+=['{"%s",%d,%d,0x%016xull,%s,%d,%d},'%(name,start,size,digest,str(mission).lower(),first,count) for name,start,size,digest,mission,first,count in bodies]
    return ('\n'.join(lines+['};',''])).encode()
def write_headers(output):
    output=Path(output);output.mkdir(parents=True,exist_ok=True);path=output/'ScriptAreaLayoutData.h';data=metadata()
    if not path.is_file() or path.read_bytes()!=data:path.write_bytes(data)
def patch(files):
    from tools.source_val_campaign import one
    path='src/control/Script.cpp';s='#include "ScriptAreaHost.h"\n'+files[path].decode('utf8')
    s=one(s,'void CTheScripts::Init()\n{','void CTheScripts::Init()\n{\n    Re3ScriptAreasReset();')
    s=one(s,'if (CTimer::GetTimeInMilliseconds() >= m_nWakeTime){','if (CTimer::GetTimeInMilliseconds() >= m_nWakeTime){\n        Re3ScriptAreaScope areaScope(this);')
    s=one(s,'int8 CRunningScript::ProcessOneCommand()\n{','int8 CRunningScript::ProcessOneCommand()\n{\n    Re3ScriptAreaCommandScope areaCommand(this);')
    s=one(s,'void CRunningScript::RemoveScriptFromList(CRunningScript** ppScript)\n{','void CRunningScript::RemoveScriptFromList(CRunningScript** ppScript)\n{\n    Re3ScriptAreasForget(this);');files[path]=s.encode('utf8')
    path='src/core/Game.cpp';s='#include "ScriptAreaHost.h"\n'+files[path].decode('utf8')
    if s.count('CTheScripts::Process();')!=3:raise ValueError('Script process native consumers changed')
    s=s.replace('CTheScripts::Process();','CTheScripts::Process();\n        Re3ScriptAreasDraw();');files[path]=s.encode('utf8')
    path='src/render/Shadows.cpp' if 'src/render/Shadows.cpp' in files else 'src/renderer/Shadows.cpp';s='#include "ScriptAreaHost.h"\n'+files[path].decode('utf8')
    s=one(s,'C3dMarkers::PlaceMarkerSet(nID, MARKERTYPE_CYLINDER, *pPosn, Max(fFrontX, -fSideY),\n\t\t\t0, 128, 255, 128,\n\t\t\t2048, 0.2f, 0);','Re3QueueScriptArea(nID,*pPosn,Max(fFrontX,-fSideY),128,2048,0.2f,0,128,255);');files[path]=s.encode('utf8')
    path='src/control/Script4.cpp';s='#include "ScriptAreaHost.h"\n'+files[path].decode('utf8')
    s=one(s,'Gta2kPlaceObjectiveMarkerSet((uintptr)this + m_nIp, MARKERTYPE_CYLINDER, pos, *(float*)&ScriptParams[3],\n\t\t\tSPHERE_MARKER_R, SPHERE_MARKER_G, SPHERE_MARKER_B, SPHERE_MARKER_A,\n\t\t\tSPHERE_MARKER_PULSE_PERIOD, SPHERE_MARKER_PULSE_FRACTION, 0);','Re3QueueScriptArea((uintptr)this+m_nIp,pos,*(float*)&ScriptParams[3],SPHERE_MARKER_A,SPHERE_MARKER_PULSE_PERIOD,SPHERE_MARKER_PULSE_FRACTION,SPHERE_MARKER_R,SPHERE_MARKER_G,SPHERE_MARKER_B);')
    s=one(s,'Gta2kPlaceObjectiveMarkerSet(ScriptSphereArray[i].m_Id, MARKERTYPE_CYLINDER, ScriptSphereArray[i].m_vecCenter, ScriptSphereArray[i].m_fRadius,\n\t\t\t\tSPHERE_MARKER_R, SPHERE_MARKER_G, SPHERE_MARKER_B, SPHERE_MARKER_A, SPHERE_MARKER_PULSE_PERIOD, SPHERE_MARKER_PULSE_FRACTION, 0);','Re3PlaceScriptDome(ScriptSphereArray[i].m_Id,ScriptSphereArray[i].m_vecCenter,ScriptSphereArray[i].m_fRadius,SPHERE_MARKER_A,SPHERE_MARKER_PULSE_PERIOD,SPHERE_MARKER_PULSE_FRACTION,SPHERE_MARKER_R,SPHERE_MARKER_G,SPHERE_MARKER_B);');files[path]=s.encode('utf8')
    path='src/renderer/SpecialFX.cpp';s='#include "ScriptAreaHost.h"\n'+files[path].decode('utf8')
    s=one(s,'\tRpAtomicRender(m_pAtomic);','\tRpAtomicRender(m_pAtomic);\n    Re3ScriptMarkerLayers(this,matrix);')
    s=one(s,'\tSetBrightMarkerColours(m_fBrightness);','\tSetBrightMarkerColours(m_fBrightness);\n    Re3ScriptMarkerLights(m_nType);')
    s=one(s,'pos.z = z - 0.05f * size;','pos.z = z - Re3ScriptMarkerGroundOffset(type,0.05f*size);')
    if s.count('"models/generic/zonecylb.dff"')!=2:raise ValueError('Native marker model paths changed')
    s=s.replace('"models/generic/zonecylb.dff"','Re3ScriptAreaModelFile("models/generic/zonecylb.dff")');files[path]=s.encode('utf8')
    path='src/core/Radar.cpp';s=files[path].decode('utf8')
    if s.count('Gta2kPlaceObjectiveMarker(')==3:s=s.replace('Gta2kPlaceObjectiveMarker(','Gta2kPlaceEntityObjectiveMarker(')
    elif s.count('Gta2kPlaceEntityObjectiveMarker(')!=3:raise ValueError('Native entity-marker consumers changed')
    files[path]=s.encode('utf8')
    for name in ('ScriptAreaService.h','ScriptAreaHost.h','ScriptAreaHost.cpp'):files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--headers',type=Path,required=True);args=parser.parse_args();write_headers(args.headers)
