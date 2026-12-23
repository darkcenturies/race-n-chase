"""Gate native screen-space lens ghosts by visibility of their actual source."""
from tools.source_graphics_tweaks import one

def patch_corona_visibility(name, source):
    if name!='Coronas.cpp':return source
    source='#include "CoronaVisibility.h"\n'+source
    source=one(source,'CCoronas::Render(void)\n{','''CCoronas::Render(void)
{
#ifdef GTA2K_SOURCE_TESTING
    // Clouds update after the fixture's before-render callback. Apply the
    // controlled cloud occlusion here, at the same boundary as native clouds.
    if(Gta2kCoronaProbeCloudBlock)SunBlockedByClouds=true;
#endif''')
    source=one(source,'if(aCoronas[i].flareType != FLARE_NONE){',
        'if(aCoronas[i].flareType != FLARE_NONE && Gta2kCoronaFlareVisible(aCoronas[i])){')
    # Source visibility is tested above. Ghosts are camera optics, not geometry
    # at each ghost's screen pixel; never let unrelated scenery clip them.
    return one(source,'\t\t\t\t\tFlareDef *flare;',
        '''#ifdef GTA2K_SOURCE_TESTING
                    // The negative control retains the native depth state too.
                    if(!getenv("GTA2K_TEST_CORONA_BASELINE"))
#endif
                    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
\t\t\t\t\tFlareDef *flare;''')
