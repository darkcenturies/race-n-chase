"""Connect both native plane traffic and the flyable wingless Dodo."""
from tools.source_val_pixel import one


def patch(files):
    name='src/vehicles/Plane.cpp';text=files[name].decode('latin1')
    text=one(text,'CPlane::PreRender(void)\n{','''CPlane::PreRender(void)
{
    if(Re3PixelSkyBodies()){Re3PixelAircraftLights(this);return;}
''')
    files[name]=one(text,'#include "common.h"','#include "common.h"\n#include "PixelHost.h"').encode('latin1')
    name='src/vehicles/Automobile.cpp';text=files[name].decode('latin1')
    text=one(text,'CAutomobile::PreRender(void)\n{','''CAutomobile::PreRender(void)
{
    if(GetModelIndex()==MI_DODO && Re3PixelSkyBodies())Re3PixelAircraftLights(this);
''')
    if '#include "PixelHost.h"' not in text:text='#include "PixelHost.h"\n'+text
    files[name]=text.encode('latin1')
