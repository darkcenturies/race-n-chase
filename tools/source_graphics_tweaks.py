"""Native equivalents of GraphicsTweaker controls; no SA executable hooks."""
def one(s,old,new):
    if s.count(old)!=1:raise ValueError('Pinned graphics source differs: '+old)
    return s.replace(old,new,1)
def patch_graphics_tweaks(name,s):
    if name=='Timecycle.cpp':
        s='#include "GraphicsTweaks.h"\n'+s
        s=one(s,'\tif(TheCamera.m_BlurType ==', '\tGta2kGraphicsFilter(m_fCurrentBlurRed,m_fCurrentBlurGreen,m_fCurrentBlurBlue,m_fCurrentBlurAlpha);\n\tif(TheCamera.m_BlurType ==')
        s=one(s,'Gta2kHorizonClip(m_fCurrentFarClip)','Gta2kHorizonClip(Gta2kGraphicsFarClip(m_fCurrentFarClip))')
        s=one(s,'\tm_nCurrentFogColourRed =','\tm_fCurrentFogStart = Gta2kGraphicsFogStart(m_fCurrentFogStart,m_fCurrentFarClip);\n\tGta2kGraphicsFogEnd(m_fCurrentFogStart,m_fCurrentFarClip);\n\tm_nCurrentFogColourRed =')
    elif name=='Lights.cpp':
        s='#include "GraphicsTweaks.h"\n'+s
        at=s.index('SetLightsWithTimeOfDayColour(');end=s.index('\nRpWorld*',at)
        body=s[at:end];pos=body.rfind('\n}')
        s=s[:at]+body[:pos]+'\n\tGta2kGraphicsLights();'+body[pos:]+s[end:]
    elif name=='TexRead.cpp':
        s='#include "GraphicsTweaks.h"\n'+s
        s=one(s,'RpAnisotTextureSetMaxAnisotropy(tex, RpAnisotGetMaxSupportedMaxAnisotropy());','RpAnisotTextureSetMaxAnisotropy(tex, Gta2kGraphicsAnisotropy(RpAnisotGetMaxSupportedMaxAnisotropy()));')
    elif name=='TxdStore.h':
        s=one(s,'\tstatic void Initialise(void);','\tstatic void Gta2kForAllTextures(RwTextureCallBack callback);\n\tstatic void Initialise(void);')
    elif name=='TxdStore.cpp':
        s+='''
void CTxdStore::Gta2kForAllTextures(RwTextureCallBack callback){
    if(!ms_pTxdPool)return;
    for(int i=0;i<ms_pTxdPool->GetSize();++i){auto* slot=ms_pTxdPool->GetSlot(i);
        if(slot && slot->texDict)RwTexDictionaryForAllTextures(slot->texDict,callback,nil);
    }
}
'''
    elif name=='Game.cpp':
        s='#include "GraphicsTweaks.h"\n'+s
        s=one(s,'\tCPad::UpdatePads();','\tCPad::UpdatePads();\n\tGta2kGraphicsProcess();')
    return s
def patch_graphics_fog(s):
    # The D3D9 shader normally uses the camera's far plane for fog end. Keep
    # projection/visibility unchanged while permitting an independent fog end.
    s=one(s,'namespace d3d {','namespace d3d {\nstatic float gta2kFogEnd=0;\nvoid gta2kSetFogEnd(float end){gta2kFogEnd=end;}')
    s=one(s,'d3dShaderState.fogData.end = cam->farPlane;','d3dShaderState.fogData.end = gta2kFogEnd>0 && gta2kFogEnd>cam->fogPlane?gta2kFogEnd:cam->farPlane;')
    s=one(s,'1.0f/(cam->fogPlane - cam->farPlane)','1.0f/(cam->fogPlane - d3dShaderState.fogData.end)')
    s+='\nnamespace rw {namespace d3d {float gta2kReadFogEnd(){return d3dShaderState.fogData.end;}}}\n'
    return s
