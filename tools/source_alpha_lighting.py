"""Independent Alpha light classes and authored weather calibration."""
from tools.source_graphics_tweaks import one

def patch_alpha_lighting(name,s):
    supported={'Coronas.cpp','TrafficLights.cpp','Automobile.cpp','Entity.cpp','PointLights.cpp','Shadows.cpp','Timecycle.cpp','Lights.cpp','custompipes_d3d9.cpp','custompipes_gl.cpp'}
    if name not in supported:return s
    s='#include "AlphaLighting.h"\n'+s
    if name=='TrafficLights.cpp':
        s=one(s,'if(CClock::GetHours() > 19 || CClock::GetHours() < 6 || CWeather::Foggyness > 0.05f)',
            'if(Gta2kAlphaLightingActive() || CClock::GetHours() > 19 || CClock::GetHours() < 6 || CWeather::Foggyness > 0.05f)')
        s=one(s,'CTrafficLights::DisplayActualLight(CEntity *ent)\n{','CTrafficLights::DisplayActualLight(CEntity *ent)\n{\n\tGta2kAlphaLightScope alphaScope(gta2k::AlphaLight::Traffic);')
        s=s.replace('CTimeCycle::GetSpriteBrightness()','Gta2kAlphaSpriteBrightness(CTimeCycle::GetSpriteBrightness(),true)')
    elif name=='Automobile.cpp':
        s=one(s,'CAutomobile::PreRender(void)\n{','CAutomobile::PreRender(void)\n{\n\tGta2kAlphaLightScope alphaScope(gta2k::AlphaLight::Vehicle);\n#ifdef GTA2K_SOURCE_TESTING\n\tGta2kAlphaTestVehicleControls(this,m_fBrakePedal,m_fGasPedal);\n#endif')
        s=one(s,'CAutomobile::Render(void)\n{','CAutomobile::Render(void)\n{\n\tGta2kAlphaLightScope alphaScope(gta2k::AlphaLight::Vehicle);')
        # Both the direct core and the streak are registered per headlight.
        # Limit their screen footprint without changing road-light intensity.
        start=s.index('\t\t// Headlight coronas')
        end=s.index('\n\t\t// bright lights',start)
        headlights=s[start:end]
        headlights=one(headlights,'float size = 1.0f - behindness;','float size = 0.35f * (1.0f - behindness);')
        if headlights.count(', 1.2f, 45.0f*TheCamera.LODDistMultiplier,') != 4:
            raise ValueError('Expected four direct headlight corona registrations')
        headlights=headlights.replace(', 1.2f, 45.0f*TheCamera.LODDistMultiplier,', ', 0.4f, 45.0f*TheCamera.LODDistMultiplier,')
        s=s[:start]+headlights+s[end:]
        # Restrict compact corona rendering to rear lamps, including lights-off
        # braking/reversing. Headlamps and emergency lights keep native textures.
        s=one(s,'\t\t// Taillight coronas','\t\t{ Gta2kAlphaLightScope alphaRearScope(gta2k::AlphaLight::Rear);\n\t\t// Taillight coronas')
        at=s.index('// Taillight coronas');end=s.index('\n\t\t// bright lights',at)
        s=s[:end]+'\n\t\t}'+s[end:]
        s=one(s,'\t\t// Lights off\n','\t\t// Lights off\n\t\tGta2kAlphaLightScope alphaRearScope(gta2k::AlphaLight::Rear);\n')
    elif name=='Entity.cpp':
        s=one(s,'CEntity::Render(void)\n{','CEntity::Render(void)\n{\n\tGta2kAlphaLightScope alphaScope(IsVehicle()?gta2k::AlphaLight::Vehicle:gta2k::AlphaLight::None);')
    elif name=='Coronas.cpp':
        s=one(s,'CEntity::ProcessLightsForEntity(void)\n{','CEntity::ProcessLightsForEntity(void)\n{\n\tconst char* alphaName=CModelInfo::GetModelInfo(GetModelIndex())->GetModelName();\n\tconst bool alphaStreet=!strncmp(alphaName,"streetlamp",10) || !strncmp(alphaName,"Streetlamp",10) || !strncmp(alphaName,"lamppost",8) || !strncmp(alphaName,"lampost",7);\n\tGta2kAlphaLightScope alphaScope(alphaStreet?gta2k::AlphaLight::Street:gta2k::AlphaLight::World);')
        s=s.replace('CTimeCycle::GetSpriteBrightness()','Gta2kAlphaSpriteBrightness(CTimeCycle::GetSpriteBrightness())')
        s=one(s,'CRegisteredCorona CCoronas::aCoronas[NUMCORONAS];','CRegisteredCorona CCoronas::aCoronas[NUMCORONAS];\nstatic gta2k::AlphaLight alphaCoronaClasses[NUMCORONAS]{};')
        signature='int8 flareType, uint8 reflection, uint8 LOScheck, uint8 drawStreak, float someAngle)\n{\n\tint i;'
        s=one(s,signature,'int8 flareType, uint8 reflection, uint8 LOScheck, uint8 drawStreak, float someAngle)\n{\n\tif(Gta2kAlphaCompactRear()){tex=gpCoronaTexture[TYPE_NORMAL];drawStreak=STREAK_OFF;size*=Gta2kAlphaRearCoreSize();}\n#ifdef GTA2K_SOURCE_TESTING\n\tGta2kAlphaAuditRear(tex==gpCoronaTexture[TYPE_NORMAL],drawStreak,red,green,blue);\n#endif\n\tint i;')
        s=one(s,'\taCoronas[i].red = red;','\talphaCoronaClasses[i] = Gta2kAlphaLightClass;\n\tGta2kAlphaCoronaColour(red,green,blue);\n\taCoronas[i].red = red;')
        s=one(s,'\t\t\t\t\tif(CCoronas::aCoronas[i].id == SUN_CORE)','\t\t\t\t\tGta2kAlphaHalo(aCoronas[i],alphaCoronaClasses[i],spriteCoors,spritew,spriteh,fogscale,totalFade,recipz);\n\t\t\t\t\tif(CCoronas::aCoronas[i].id == SUN_CORE)')
    elif name=='PointLights.cpp':
        signature='CPointLights::AddLight(uint8 type, CVector coors, CVector dir, float radius, float red, float green, float blue, uint8 fogType, bool castExtraShadows)\n{'
        s=one(s,signature,signature+'\n\tGta2kAlphaLightScope alphaPointScope(Gta2kAlphaLightClass==gta2k::AlphaLight::Vehicle && red>0 && green==0 && blue==0?gta2k::AlphaLight::Rear:Gta2kAlphaLightClass);\n\tGta2kAlphaPointLight(type,radius,red,green,blue);')
    elif name=='Shadows.cpp':
        at=s.index('CShadows::StoreCarLightShadow(');brace=s.index('\n{',at)+2
        s=s[:brace]+'\n\tGta2kAlphaLightScope alphaRearSurface(pTexture==gpShadowExplosionTex && nRed>0 && nGreen==0 && nBlue==0?gta2k::AlphaLight::Rear:Gta2kAlphaLightClass);'+s[brace:]
        hook='\n\tGta2kAlphaSurface(ShadowType,fFrontX,fFrontY,fSideX,fSideY,nRed,nGreen,nBlue);'
        for start in ('CShadows::StoreStaticShadow(', 'CShadows::StoreShadowToBeRendered(uint8 ShadowType, RwTexture *'):
            at=s.index(start);brace=s.index('\n{',at)+2;s=s[:brace]+hook+s[brace:]
    elif name.startswith('custompipes_'):
        s=one(s,'m->surfaceProps.specular * VehicleShininess','m->surfaceProps.specular * VehicleShininess * Gta2kAlphaVehicleShininess()')
        s=one(s,'0.0f : VehicleSpecularity','0.0f : VehicleSpecularity * Gta2kAlphaVehicleSpecularity()')
    elif name=='Lights.cpp':
        for channel,field in enumerate(('red','green','blue')):
            s=one(s,f'AmbientLightColourForFrame.{field}*1.3f',f'Gta2kAlphaDynamicAmbient(AmbientLightColourForFrame.{field},{channel})*1.3f')
    elif name=='Timecycle.cpp':
        s=one(s,'\tGta2kGraphicsFilter(','''\tgta2k::AlphaWeatherFrame alphaWeather{
        {float(m_nCurrentSkyTopRed),float(m_nCurrentSkyTopGreen),float(m_nCurrentSkyTopBlue)},
        {float(m_nCurrentSkyBottomRed),float(m_nCurrentSkyBottomGreen),float(m_nCurrentSkyBottomBlue)},
        {m_fCurrentAmbientRed,m_fCurrentAmbientGreen,m_fCurrentAmbientBlue},
        {m_fCurrentBlurRed,m_fCurrentBlurGreen,m_fCurrentBlurBlue,m_fCurrentBlurAlpha},
        {float(m_nCurrentFluffyCloudsTopRed),float(m_nCurrentFluffyCloudsTopGreen),float(m_nCurrentFluffyCloudsTopBlue)},
        {float(m_nCurrentFluffyCloudsBottomRed),float(m_nCurrentFluffyCloudsBottomGreen),float(m_nCurrentFluffyCloudsBottomBlue)},
        {float(m_nCurrentLowCloudsRed),float(m_nCurrentLowCloudsGreen),float(m_nCurrentLowCloudsBlue)},
        {float(m_nCurrentSunCoronaRed),float(m_nCurrentSunCoronaGreen),float(m_nCurrentSunCoronaBlue)}};
    Gta2kAlphaWeather(alphaWeather);
    m_nCurrentSkyTopRed=alphaWeather.skyTop[0];m_nCurrentSkyTopGreen=alphaWeather.skyTop[1];m_nCurrentSkyTopBlue=alphaWeather.skyTop[2];
    m_nCurrentSkyBottomRed=alphaWeather.skyBottom[0];m_nCurrentSkyBottomGreen=alphaWeather.skyBottom[1];m_nCurrentSkyBottomBlue=alphaWeather.skyBottom[2];
    m_fCurrentAmbientRed=alphaWeather.ambient[0];m_fCurrentAmbientGreen=alphaWeather.ambient[1];m_fCurrentAmbientBlue=alphaWeather.ambient[2];
    m_fCurrentBlurRed=alphaWeather.filter[0];m_fCurrentBlurGreen=alphaWeather.filter[1];m_fCurrentBlurBlue=alphaWeather.filter[2];m_fCurrentBlurAlpha=alphaWeather.filter[3];
    m_nCurrentFluffyCloudsTopRed=alphaWeather.cloudTop[0];m_nCurrentFluffyCloudsTopGreen=alphaWeather.cloudTop[1];m_nCurrentFluffyCloudsTopBlue=alphaWeather.cloudTop[2];
    m_nCurrentFluffyCloudsBottomRed=alphaWeather.cloudBottom[0];m_nCurrentFluffyCloudsBottomGreen=alphaWeather.cloudBottom[1];m_nCurrentFluffyCloudsBottomBlue=alphaWeather.cloudBottom[2];
    m_nCurrentLowCloudsRed=alphaWeather.lowCloud[0];m_nCurrentLowCloudsGreen=alphaWeather.lowCloud[1];m_nCurrentLowCloudsBlue=alphaWeather.lowCloud[2];
    m_nCurrentSunCoronaRed=alphaWeather.sunCorona[0];m_nCurrentSunCoronaGreen=alphaWeather.sunCorona[1];m_nCurrentSunCoronaBlue=alphaWeather.sunCorona[2];
\tGta2kGraphicsFilter(''')
    return s

def patch_alpha_matfx(s):
    s='extern float Gta2kAlphaVehicleEnv(float coefficient);\nextern float Gta2kAlphaVehicleFallbackReflection();\nextern void* Gta2kAlphaVehicleTexture();\nextern void* Gta2kAlphaVehicleFrame();\n'+s
    s=one(s,'fxparams.shininess = env->coefficient;','fxparams.shininess = Gta2kAlphaVehicleEnv(env->coefficient);')
    return one(s,'\t\tif(matfx == nil)\n\t\t\tmatfxRender_Default(header, inst, vsBits);', '''\t\tTexture* gta2kEnv = (Texture*)Gta2kAlphaVehicleTexture();
        if(normals && m->surfaceProps.specular > 0 && gta2kEnv && (matfx == nil || matfx->type == MatFX::NOTHING)){
            MatFX::Env env{};
            env.frame = (Frame*)Gta2kAlphaVehicleFrame();
            env.tex = gta2kEnv;
            env.coefficient = m->surfaceProps.specular * 0.5f * Gta2kAlphaVehicleFallbackReflection();
            matfxRender_EnvMap(header, inst, vsBits, &env);
        }else if(matfx == nil)
            matfxRender_Default(header, inst, vsBits);''')
