"""Share GTA 2000's projected-mesh service without mounting campaign content."""
from pathlib import Path
import shutil

HERE = Path(__file__).parent
SRC = HERE.parents[1] / "src"


def patch(engine):
    core, extras = engine / "src/core", engine / "src/extras"
    shutil.copyfile(HERE / "CollectionShadows.h", extras / "CollectionShadows.h")
    shutil.copyfile(HERE / "CollectionShadowOptions.inc", core / "CollectionShadowOptions.inc")
    # Keep the existing relative includes within a private module directory.
    policy = extras / "collection-shadows"
    for folder in ("val", "source", "mod_api"):
        (policy / folder).mkdir(parents=True, exist_ok=True)
    for name in ("val/ShadowModule.h", "val/ShadowModule.cpp", "source/ShadowCaptureBounds.h",
                 "source/DistanceLogic.h", "mod_api/ShadowService.h"):
        shutil.copyfile(SRC / name, policy / name)

    def replace(path, anchor, code):
        data = path.read_bytes().replace(b"\r\n", b"\n")
        if data.count(anchor.encode()) != 1:
            raise ValueError(f"{path.name} shadow integration anchor changed: {anchor}")
        path.write_bytes(data.replace(anchor.encode(), code.encode()))

    pixel = extras / "PixelHost.cpp"
    replace(pixel, 'bool CollectionPixelToggle(bool enabled){', '''namespace CollectionShadows {
bool PixelEnabled(){
    const auto* api=Service();
    return api && api->setting && api->setting(api->user,0)!=0;
}
}
bool CollectionPixelToggle(bool enabled){''')
    host = extras / "ShadowHost.cpp"
    replace(host, 'bool Gta2kStoreDynamicShadow(CEntity* entity,bool pedestrian){',
            '''bool Gta2kStoreDynamicShadow(CEntity* entity,bool pedestrian){
 if(CollectionShadows::Active() && !CollectionShadows::PixelEnabled())return false;
 ''')
    replace(host, 'int Gta2kShadowQueueLimit(int capacity){',
            '''int Gta2kShadowQueueLimit(int capacity){
 if(CollectionShadows::Active() && !CollectionShadows::PixelEnabled())return (std::min)(capacity,48);
 ''')
    replace(host, '#include "ShadowHost.h"', '''#include "CollectionShadows.h"
#include "collection-shadows/val/ShadowModule.h"''')
    replace(host, 'const Re3ShadowService* Service(){', '''const Re3ShadowService* Service(){
 if(CollectionShadows::Active())return CampaignShadowApi();''')
    replace(extras / "SpatialHost.cpp", '#include "SpatialHost.h"',
            '#include "SpatialHost.h"\n#include "CollectionShadows.h"')
    replace(extras / "SpatialHost.cpp", 'return Distance(RE3_DISTANCE_SHADOW,value);',
            'return CollectionShadows::Rendering()?value*CollectionShadows::distance:Distance(RE3_DISTANCE_SHADOW,value);')
    settings = core / "re3.cpp"
    replace(settings, '#include "CollectionFeatures.h"', '#include "CollectionShadows.h"')
    replace(settings, 'bool LoadINISettings()\n{', 'bool LoadINISettings()\n{\n    CollectionShadows::Defaults();')
    replace(settings, 'if (!ini.read(cfg))\n\t\treturn false;', '''if (!ini.read(cfg))
        return false;
    if (CollectionShadows::Active()) {
        int32 style = Re3ShadowMode();
        float distance = CollectionShadows::distance, budget = float(Re3ShadowBudget());
        ReadIniIfExists("Graphics", "ShadowStyle", &style);
        ReadIniIfExists("Graphics", "ShadowDistance", &distance);
        ReadIniIfExists("Graphics", "ShadowBudget", &budget);
        CollectionShadows::Apply(style, distance, budget);
    }''')
    replace(settings, 'void SaveINISettings()\n{', '''void SaveINISettings()
{
    if (CollectionShadows::Active()) {
        StoreIni("Graphics", "ShadowStyle", int32(Re3ShadowMode()));
        StoreIni("Graphics", "ShadowDistance", CollectionShadows::distance);
        StoreIni("Graphics", "ShadowBudget", int32(Re3ShadowBudget()));
    }''')
    menu = core / "MenuScreensCustom.cpp"
    replace(menu, '#include "PauseBackdrop.h"', '#include "PauseBackdrop.h"\n#include "CollectionShadows.h"')
    reset = 'void RestoreDefGraphics(int8 action) {\n\tif (action != FEOPTION_ACTION_SELECT)\n\t\treturn;'
    replace(menu, reset, reset + '\n    CollectionShadows::Defaults();')
