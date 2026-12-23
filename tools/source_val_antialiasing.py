"""Pinned SMAA shader inputs belong to the campaign module, not the engine."""
from pathlib import Path
import hashlib
import json
from tools.source_distances import one
ROOT=Path(__file__).resolve().parents[1]
def headers(destination):
    destination=Path(destination);destination.mkdir(parents=True,exist_ok=True)
    source=ROOT/'vendor/smaa';pin=json.loads((source/'pin.json').read_text())
    for name,digest in pin['files'].items():
        if hashlib.sha256((source/name).read_bytes()).hexdigest()!=digest:raise ValueError('SMAA input differs: '+name)
    shader=(ROOT/'src/source/SmaaShader.hlsl').read_text().replace('#include "SMAA.hlsl"',(source/'SMAA.hlsl').read_text())
    files={'SmaaSource.h':('static const char Gta2kSmaaSource[]=\n'+''.join('R"smaa('+shader[i:i+12000]+')smaa"\n' for i in range(0,len(shader),12000))+';\n').encode(),'SmaaAreaTex.h':(source/'AreaTex.h').read_bytes(),'SmaaSearchTex.h':(source/'SearchTex.h').read_bytes()}
    for name,data in files.items():
        path=destination/name
        if not path.exists() or path.read_bytes()!=data:path.write_bytes(data)
    return destination

def patch(files):
    for name in ('SmaaHost.cpp','SmaaHost.h','SmaaService.h'):files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/main.cpp';s=files[path].decode('latin1');s='#include "SmaaHost.h"\n'+s
    s=one(s,'Render2dStuff(void)\n{','Render2dStuff(void)\n{\n    Re3SmaaRender();')
    s=one(s,'\t\ttbStartTimer(0, "RenderScene");\n\t\tRenderScene();','\t\ttbStartTimer(0, "RenderScene");\n\t\tRe3SmaaSceneBegin();\n\t\tRenderScene();\n\t\tRe3SmaaSceneEnd();')
    s=one(s,'\tCClouds::RenderBackground(TopRed, TopGreen, TopBlue, BottomRed, BottomGreen, BottomBlue, Alpha);','\tif(Re3SmaaCutsceneInkEnabled()){TopRed=145;TopGreen=180;TopBlue=215;BottomRed=242;BottomGreen=248;BottomBlue=255;}\n\tCClouds::RenderBackground(TopRed, TopGreen, TopBlue, BottomRed, BottomGreen, BottomBlue, Alpha);')
    s=one(s,'\tFlushObrsPrintfs();','\tFlushObrsPrintfs();\n    Re3SmaaRender(true);');files[path]=s.encode('latin1')
    path='src/renderer/Particle.cpp';s=files[path].decode('latin1');s='#include "SmaaHost.h"\n'+s
    # Flush before changing identity: a sprite batch must never mix blood and smoke.
    s=one(s,'    bool previousOverlay=false;','    bool previousOverlay=false,previousBlood=false;')
    s=one(s,'        const int32 i=item.type;','''        const int32 i=item.type;
        const bool blood=i==PARTICLE_BLOOD || i==PARTICLE_BLOOD_SMALL || i==PARTICLE_BLOOD_SPURT || i==PARTICLE_BLOOD_SPLASH;
        if(blood!=previousBlood){CSprite::FlushSpriteBuffer();previousBlood=blood;Re3SmaaBloodDraw(blood);}''')
    # The final flush must still carry the final particle's identity.
    at=s.index('void CParticle::Render()');end=s.index('POP_RENDERGROUP();',at)
    section=s[at:end];last=section.rfind('CSprite::FlushSpriteBuffer();')
    if last<0:raise ValueError('Particle final flush missing')
    section=section[:last]+section[last:].replace('CSprite::FlushSpriteBuffer();','CSprite::FlushSpriteBuffer();\n    Re3SmaaBloodDraw(false);',1)
    s=s[:at]+section+s[end:];files[path]=s.encode('latin1')
    path='src/renderer/Shadows.cpp';s=files[path].decode('latin1');s='#include "SmaaHost.h"\n'+s
    s=one(s,'            Gta2kShadowTextureScope sampler(asShadowsStored[i].m_pTexture);','            Gta2kShadowTextureScope sampler(asShadowsStored[i].m_pTexture);\n            Re3SmaaBloodDraw(asShadowsStored[i].m_pTexture==gpBloodPoolTex);')
    s=one(s,'\t\t\tSetRenderModeForShadowType(aStaticShadows[i].m_nType);','\t\t\tRe3SmaaBloodDraw(aStaticShadows[i].m_pTexture==gpBloodPoolTex);\n\t\t\tSetRenderModeForShadowType(aStaticShadows[i].m_nType);')
    flush='\t\t\tRenderBuffer::RenderStuffInBuffer();'
    if s.count(flush)!=2:raise ValueError('Shadow batch count changed')
    s=s.replace(flush,flush+'\n            Re3SmaaBloodDraw(false);')
    files[path]=s.encode('latin1')

def library(files,renderer):
    if renderer!='d3d9':return
    path='vendor/librw/src/d3d/d3ddevice.cpp';s=files[path].decode('latin1')
    s=one(s,'D3d9Globals d3d9Globals;','D3d9Globals d3d9Globals;\nvoid (*re3PostAAReleaseProvider)()=nil;\nvoid* re3InkShaders[3]={};\nvoid* re3InkPigment=nil;\nbool re3InkVehicleDraw=false;\nvoid* re3InkWorldOriginal=nil;\nunsigned re3InkDrawCounts[8]={};')
    s=one(s,'releaseVideoMemory(void)\n{','releaseVideoMemory(void)\n{\n    if(re3PostAAReleaseProvider)re3PostAAReleaseProvider();')
    s=one(s,'bool re3InkVehicleDraw=false;','bool re3InkVehicleDraw=false;\nbool re3InkBloodDraw=false;\nbool (*re3BloodBegin)()=nil;\nvoid (*re3BloodEnd)()=nil;')
    files[path]=s.encode('latin1')
    path='vendor/librw/src/d3d/d3dimmed.cpp';s=files[path].decode('latin1')
    # Both sprites (im2d) and projected blood pools (im3d) use these native draws.
    s='namespace rw { namespace d3d {extern bool re3InkBloodDraw;extern bool (*re3BloodBegin)();extern void (*re3BloodEnd)();}}\n'+s
    import re
    pattern=r'(d3ddevice->Draw(?:Indexed)?Primitive\([^;]+;)'
    def replay(m):
        draw=m.group(1)
        return draw+'\n    if(re3InkBloodDraw && re3BloodBegin && re3BloodEnd && re3BloodBegin()){'+draw+'re3BloodEnd();}'
    s,count=re.subn(pattern,replay,s)
    if count!=4:raise ValueError('Immediate blood draw sites changed: '+str(count))
    files[path]=s.encode('latin1')
    path='vendor/librw/src/d3d/d3d9render.cpp';s=files[path].decode('latin1')
    s=one(s,'namespace rw {\nnamespace d3d9 {','namespace rw {\nnamespace d3d {extern void* re3InkShaders[3];extern void* re3InkPigment;extern bool re3InkVehicleDraw;extern void* re3InkWorldOriginal;extern unsigned re3InkDrawCounts[8];}\nnamespace d3d9 {')
    old='''\td3d::flushCache();
\td3ddevice->DrawIndexedPrimitive((D3DPRIMITIVETYPE)header->primType, inst->baseIndex,
\t                                0, inst->numVertices,
\t                                inst->startIndex, inst->numPrimitives);'''
    new='''\td3d::flushCache();
    IDirect3DPixelShader9* oldPS=nil;IDirect3DBaseTexture9* oldTex=nil;
    DWORD oldU=0,oldV=0,oldMin=0,oldMag=0,oldMip=0,oldSrgb=0;
    int mode=-1;bool changed=false;
    if(d3d::re3InkVehicleDraw)d3d::re3InkDrawCounts[3]++;
    if(d3d::re3InkPigment && !d3d::re3InkVehicleDraw && SUCCEEDED(d3ddevice->GetPixelShader(&oldPS)) && oldPS){
        if(oldPS==d3d::default_PS)mode=0;else if(oldPS==d3d::default_tex_PS)mode=1;
        else if(oldPS==d3d::re3InkWorldOriginal)mode=2;
        d3d::re3InkDrawCounts[mode>=0?mode:6]++;
        if(mode>=0 && d3d::re3InkShaders[mode] && SUCCEEDED(d3ddevice->GetTexture(3,&oldTex)) &&
           SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_ADDRESSU,&oldU)) && SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_ADDRESSV,&oldV)) &&
           SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_MINFILTER,&oldMin)) && SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_MAGFILTER,&oldMag)) &&
           SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_MIPFILTER,&oldMip)) && SUCCEEDED(d3ddevice->GetSamplerState(3,D3DSAMP_SRGBTEXTURE,&oldSrgb))){
            changed=true;d3ddevice->SetTexture(3,(IDirect3DBaseTexture9*)d3d::re3InkPigment);
            d3ddevice->SetSamplerState(3,D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);d3ddevice->SetSamplerState(3,D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP);
            d3ddevice->SetSamplerState(3,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d3ddevice->SetSamplerState(3,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
            d3ddevice->SetSamplerState(3,D3DSAMP_MIPFILTER,D3DTEXF_NONE);d3ddevice->SetSamplerState(3,D3DSAMP_SRGBTEXTURE,FALSE);
            if(FAILED(d3ddevice->SetPixelShader((IDirect3DPixelShader9*)d3d::re3InkShaders[mode])))d3d::re3InkDrawCounts[7]++;
        }
    }
\td3ddevice->DrawIndexedPrimitive((D3DPRIMITIVETYPE)header->primType, inst->baseIndex,
\t                                0, inst->numVertices,
\t                                inst->startIndex, inst->numPrimitives);
    if(changed){d3ddevice->SetPixelShader(oldPS);d3ddevice->SetTexture(3,oldTex);
        d3ddevice->SetSamplerState(3,D3DSAMP_ADDRESSU,oldU);d3ddevice->SetSamplerState(3,D3DSAMP_ADDRESSV,oldV);
        d3ddevice->SetSamplerState(3,D3DSAMP_MINFILTER,oldMin);d3ddevice->SetSamplerState(3,D3DSAMP_MAGFILTER,oldMag);
        d3ddevice->SetSamplerState(3,D3DSAMP_MIPFILTER,oldMip);d3ddevice->SetSamplerState(3,D3DSAMP_SRGBTEXTURE,oldSrgb);}
    if(oldTex)oldTex->Release();if(oldPS)oldPS->Release();'''
    s=one(s,old,new);files[path]=s.encode('latin1')

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--headers',required=True,type=Path);args=parser.parse_args();headers(args.headers)
