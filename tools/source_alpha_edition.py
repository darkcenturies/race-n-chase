"""Independent local Alpha Edition loading/exhaust assets on the native host."""
def patch_alpha_edition(name,source):
    if name in ('main.cpp','win.cpp','glfw.cpp'):
        # Startup/restart previously bypassed the selector with a fixed image.
        import re
        source=re.sub(r'(LoadingScreen\([^;\n]*,\s*)"loadsc(?:0|24)"(\);)',r'\1GetRandomSplashScreen()\2',source)
    if name=='Script6.cpp':
        marker='\t\tLoadSplash(tmp);'
        if source.count(marker)!=1:raise ValueError('Pinned script splash command differs')
        source=source.replace(marker,'''        LoadSplash((!strncmp(tmp,"loadsc",6) || !strncmp(tmp,"splash",6) || !strncmp(tmp,"mainsc",6))?GetRandomSplashScreen():tmp);''')
    if name=='Automobile.cpp':
        marker='\t\tCVector exhaustPos = mi->m_positions[CAR_POS_EXHAUST];'
        if source.count(marker)!=1:raise ValueError('Pinned native exhaust emitter differs')
        source='#include "AlphaEditionAssets.h"\n'+source.replace(marker,marker+'\n        Gta2kEditionExhaustPosition(this,exhaustPos);')
    if name=='main.cpp':
        old='CTxdStore::LoadTxd(splashTxdId, ModLoader_RegisterAndGetSplashFile_Unsafe(filename));'
        if source.count(old)!=1:raise ValueError('Pinned splash loader differs')
        source='#include "AlphaEditionAssets.h"\n'+source.replace(old,
            'CTxdStore::LoadTxd(splashTxdId, Gta2kEditionSplash(ModLoader_RegisterAndGetSplashFile_Unsafe(filename)).c_str());')
        marker='GetRandomSplashScreen(void)\n{'
        if source.count(marker)!=1:raise ValueError('Pinned random splash selector differs')
        source=source.replace(marker,marker+'\n    if(const char* selected=Gta2kEditionRandomSplash())return selected;')
        marker='GetLevelSplashScreen(int level)\n{'
        if source.count(marker)!=1:raise ValueError('Pinned level splash selector differs')
        start=source.index(marker);end=source.index('\n}',start)+2
        source=source[:start]+marker+'\n    return GetRandomSplashScreen();\n}'+source[end:]
        start=source.index('#ifndef RANDOMSPLASH',source.index('LoadingScreen(const char *'))
        end=source.index('#endif',start)+len('#endif')
        # A disabled/missing optional pool still uses the normal random pool.
        # nil means another progress update of the current loading screen.
        source=source[:start]+source[end:]
    if name=='Particle.cpp':
        source='#include "AlphaEditionAssets.h"\n'+source
        source=source.replace('RwTextureRead(', 'Gta2kEditionParticleTexture(')
        marker='static int Gta2kParticleRasterCount(RwRaster** frames){'
        if source.count(marker)!=1:raise ValueError('Pinned raster bounds helper differs')
        source=source.replace(marker,marker+'\n    if(const int count=Gta2kEditionExhaustRasterCount(frames))return count;')
        start=source.index('void CParticle::ReloadConfig()');end=source.index('void CParticle::Initialise()',start)
        reload=source[start:end];brace=reload.rfind('\n}')
        reload=reload[:brace]+'\n    Gta2kEditionExhaustInit(mod_ParticleSystemManager.m_aParticles);'+reload[brace:]
        reload=reload.replace('void CParticle::ReloadConfig()\n{','void CParticle::ReloadConfig()\n{\n    Gta2kEditionExhaustShutdown();')
        source=source[:start]+reload+source[end:]
        for old,new in (
            ('void CParticle::Initialise()\n{','void CParticle::Initialise()\n{\n    Gta2kEditionExhaustShutdown();\n    Gta2kEditionEffectsInit();'),
            ('\tdebug("CParticle ready");','\tGta2kEditionExhaustInit(mod_ParticleSystemManager.m_aParticles);\n\tdebug("CParticle ready");'),
            ('void CParticle::Shutdown()\n{','void CParticle::Shutdown()\n{\n    Gta2kEditionExhaustShutdown();\n    Gta2kEditionEffectsShutdown();')):
            if source.count(old)!=1:raise ValueError('Pinned particle lifecycle differs')
            source=source.replace(old,new)
    return source
