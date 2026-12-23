"""Give native road-light reflections a visual-only clear-night profile."""
from tools.source_graphics_tweaks import one


def patch_road_reflections(name,source):
    if name!='Coronas.cpp':return source
    source='#include "RoadReflections.h"\n'+source
    a=source.index('CCoronas::RenderReflections(void)');b=source.index('CCoronas::DoSunAndMoon(void)',a)
    body=source[a:b]
    body=one(body,'if(CWeather::WetRoads > 0.0f){','const auto road=Gta2kRoadReflectionsFrame();\n\tif(road.wetness > 0.0f){')
    body=one(body,'int intensity = distanceFade*heightFade * 230.0 * CWeather::WetRoads;',
        'int intensity = int(distanceFade*heightFade * 230.0 * Gta2kRoadReflectionBrightness(road,aCoronas[i]));\n\t\t\t\t\t\tif(intensity<=0)continue;')
    body=one(body,'spritew * aCoronas[i].size * 0.75f,','spritew * aCoronas[i].size * 0.75f * road.width,')
    body=one(body,'spriteh * aCoronas[i].size * 2.0f,','spriteh * aCoronas[i].size * 2.0f * road.length,')
    return source[:a]+body+source[b:]
