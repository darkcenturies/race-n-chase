"""Prepare Extended, native Mod Loader and versioned .val capability adapters.

Game policy runs in separate modules. Preparation never compiles, installs or
packages game content. The legacy monolithic pipeline is kept separate until
all retained feature groups have completed migration and native acceptance.
"""
import argparse
import hashlib
import json
from pathlib import Path

from tools.fetch import fetch
from tools.prepare_source_host import archive_files

ROOT = Path(__file__).resolve().parents[1]


def replace_once(files, name, old, new):
    data = files[name]
    if data.count(old) != 1:
        raise ValueError('Pinned base source differs: ' + name)
    files[name] = data.replace(old, new)


def enable_native_save_serialization(engine):
    # This chooses the supported x64 save format; it does not migrate saves.
    replace_once(engine, 'src/core/config.h', b'//#define COMPATIBLE_SAVES',
                 b'#define COMPATIBLE_SAVES')


def enable_native_audio_lifecycle(engine):
    # Bounded script-sound pools belong to the host, including modular builds.
    # Rejected sounds retain caller ownership; only queued sounds reach service.
    from tools.source_audio_lifecycle import patch_audio_lifecycle
    for name in ('src/audio/sampman_oal.cpp', 'src/audio/AudioScriptObject.cpp', 'src/audio/DMAudio.cpp',
                 'src/vehicles/Train.cpp', 'src/weapons/BulletInfo.cpp',
                 'src/control/Script2.cpp'):
        engine[name] = patch_audio_lifecycle(Path(name).name, engine[name].decode()).encode()


def enable_native_phone_reporter_lifecycle(engine):
    # The modular host retains native civilian calls, including their transient
    # reservations. Keep the existing pool/generation guards in this pipeline
    # too; they previously ran only in the legacy feature pipeline.
    from tools.source_phone_reporters import patch_phone_reporters
    for name in ('src/core/templates.h', 'src/peds/Ped.cpp',
                 'src/peds/CivilianPed.cpp', 'src/control/Phones.cpp',
                 'src/control/Phones.h'):
        engine[name] = patch_phone_reporters(Path(name).name, engine[name].decode()).encode()


def sources(cache,renderer='d3d9'):
    """Return verified upstream bytes and the explicitly required build fixes."""
    cache = Path(cache)
    if renderer not in ('d3d9','d3d11'):raise ValueError('Unsupported renderer: '+renderer)
    engine = archive_files(fetch('engine', cache / 'engine.zip'), ['src/', 'cmake/', 'CMakeLists.txt'])
    manifest = json.loads((ROOT / 'config/source-manifest.json').read_text())
    for name, expected in manifest['files'].items():
        if hashlib.sha256(engine[name]).hexdigest() != expected:
            raise ValueError('Extended source pin mismatch: ' + name)
    # Upstream requires field-by-field serialization for x64 loaders.
    enable_native_save_serialization(engine)
    enable_native_audio_lifecycle(engine)
    enable_native_phone_reporter_lifecycle(engine)
    from tools.source_regular_gang_vehicles import patch as patch_regular_gang_vehicles
    patch_regular_gang_vehicles(engine)
    from tools.source_day_length import patch as patch_day_length
    patch_day_length(engine)
    replace_once(engine, 'CMakeLists.txt',
                 b'get_git_head_revision(GIT_REFSPEC GIT_SHA1 "ALLOW_LOOKING_ABOVE_CMAKE_SOURCE_DIR")',
                 ('set(GIT_SHA1 "' + manifest['pin'] + '")').encode())
    replace_once(engine, 'src/CMakeLists.txt', b'if(LIBRW_PLATFORM_D3D9)',
                 b'if(LIBRW_PLATFORM STREQUAL "D3D9")')
    engine['src/CMakeLists.txt'] += b'\nset_property(TARGET re3 PROPERTY CXX_STANDARD 17)\nif(MSVC)\n  target_link_libraries(re3 PRIVATE dbghelp)\nendif()\n'
    if renderer=='d3d9':
        engine['src/CMakeLists.txt']+=b'\nif(MSVC)\n target_compile_definitions(re3 PRIVATE GTA2K_NATIVE_D3D9_BACKEND)\n target_link_libraries(re3 PRIVATE delayimp)\n target_link_options(re3 PRIVATE /DELAYLOAD:d3d9.dll)\nendif()\n'
    for name in ('RuntimeStartup.h','RuntimeStartup.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('TextService.h','TextHost.h','TextHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/text/Text.cpp']=b'#include "TextHost.h"\n'+engine['src/text/Text.cpp']
    replace_once(engine,'src/text/Text.cpp',b'CText::Get(const char *key)\n{',
        b'CText::Get(const char *key)\n{\n    if(const auto* text=Re3ModLoaderText(key))return const_cast<wchar*>(text);')
    replace_once(engine,'src/text/Text.cpp',b'return keyArray.Search(key, data.chars);',
        b'return const_cast<wchar*>(Re3ModTextFallback(key,keyArray.Search(key, data.chars),WideErrorString));')
    replace_once(engine,'src/text/Text.cpp',b'return keyArray.Search(key);',
        b'return const_cast<wchar*>(Re3ModTextFallback(key,keyArray.Search(key),WideErrorString));')
    for name in ('GraphicsBackend.h','GraphicsBackend.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/source'/name).read_bytes()
    # The bridge owns only module lifetime/events. Game features stay outside it.
    for name in ('ModHost.cpp', 'ModHost.h', 'Registry.h', 'Re3ModApi.h'):
        engine['src/extras/' + name] = (ROOT / 'src/mod_api' / name).read_bytes()
    for name in ('src/skel/win/win.cpp', 'src/core/Game.cpp', 'src/core/main.cpp'):
        engine[name] = b'#include "ModHost.h"\n' + engine[name]
    replace_once(engine, 'src/skel/win/win.cpp', b'\tstruct ModLoaderContext\n',
                 b'\tif(!Re3RuntimeStartup())return 1;\n\tRe3ModHostStart();\n\tstruct ModLoaderContext\n')
    engine['src/skel/win/win.cpp']=b'#include "RuntimeStartup.h"\n'+engine['src/skel/win/win.cpp']
    replace_once(engine, 'src/skel/win/win.cpp',
                 b'~ModLoaderContext() { ModLoader_Shutdown(); }',
                 b'~ModLoaderContext() { Re3ModHostEvent(RE3_MOD_HOST_SHUTDOWN); ModLoader_Shutdown(); Re3ModHostStop(); }')
    replace_once(engine, 'src/core/Game.cpp', b'void CGame::Process(void) \n{',
                 b'void CGame::Process(void) \n{\n\tRe3ModHostEvent(RE3_MOD_PROCESS);')
    replace_once(engine, 'src/core/Game.cpp', b'bool CGame::ShutDown(void)\n{',
                 b'bool CGame::ShutDown(void)\n{\n\tRe3ModHostEvent(RE3_MOD_GAME_SHUTDOWN);')
    replace_once(engine, 'src/core/Game.cpp', b'void CGame::ShutDownForRestart(void)\n{',
                 b'void CGame::ShutDownForRestart(void)\n{\n\tRe3ModHostEvent(RE3_MOD_GAME_SHUTDOWN);')
    replace_once(engine, 'src/core/Game.cpp', b'void CGame::ShutdownRenderWare(void)\n{',
                 b'void CGame::ShutdownRenderWare(void)\n{\n\tRe3ModHostEvent(RE3_MOD_RENDERER_SHUTDOWN);')
    replace_once(engine, 'src/core/main.cpp', b'\nRenderScene(void)\n{',
                 b'\nRenderScene(void)\n{\n\tRe3ModHostEvent(RE3_MOD_RENDER_WORLD);')
    for name in ('TimingHost.cpp','TimingService.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for path in ('src/FrameRate.h','src/source/FpsTiming.hpp','src/source/ParticleMotion.hpp'):
        engine['src/extras/'+Path(path).name]=(ROOT/path).read_bytes()
    from tools.source_val_timing import patch as patch_timing
    patch_timing(engine)
    for name in ('FirstPersonClient.h', 'FirstPersonService.h', 'FirstPersonHost.h', 'FirstPersonHost.cpp','FirstPersonRender.h','FirstPersonRender.cpp'):
        engine['src/extras/' + name] = (ROOT / 'src/mod_api' / name).read_bytes()
    engine['src/extras/FirstPersonProfileMath.h'] = (ROOT / 'src/source/FirstPersonProfileMath.h').read_bytes()
    from tools.source_val_first_person import patch as patch_first_person
    patch_first_person(engine)
    # Preserve the retained generator order: range gates precede world routing,
    # which also adapts parked-car quotas. Lifecycle binding follows validation.
    from tools.source_val_spatial import patch as patch_spatial
    patch_spatial(engine)
    engine['src/extras/CampaignHost.cpp'] = (ROOT / 'src/mod_api/CampaignHost.cpp').read_bytes()
    engine['src/extras/CampaignService.h'] = (ROOT / 'src/mod_api/CampaignService.h').read_bytes()
    for name in ('CampaignGameplayHost.h','CampaignGameplayHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('Upstate.h','SaveLayout.h','StatsSerialization.h','CampaignSeats.h'):
        engine['src/extras/' + name] = (ROOT / 'src/source' / name).read_bytes()
    from tools.source_val_campaign import patch as patch_campaign
    patch_campaign(engine)
    for name in ('WorldService.h','WorldHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/WorldRestorations.h']=(ROOT/'src/source/WorldRestorations.h').read_bytes()
    from tools.source_val_world import patch as patch_world
    patch_world(engine)
    from tools.source_collision_spatial import patch_collision_spatial
    world_source='src/core/World.cpp'
    engine[world_source]=patch_collision_spatial('World.cpp',engine[world_source].decode('latin1')).encode('latin1')
    for name in ('BehaviorService.h','BehaviorHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/Gta3dBehavior.h']=(ROOT/'src/source/Gta3dBehavior.h').read_bytes()
    from tools.source_val_behavior import patch as patch_behavior
    patch_behavior(engine)
    for name in ('SpatialService.h','SpatialHost.h','SpatialHost.cpp','PopulationHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('DistanceControls.h','PopulationRange.h'):
        engine['src/extras/'+name]=(ROOT/'src/source'/name).read_bytes()
    from tools.source_val_spatial import lifecycle as spatial_lifecycle
    spatial_lifecycle(engine)
    from tools.source_val_industry import patch as patch_industry
    patch_industry(engine)
    for name in ('GestureService.h','GestureHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/PlayerInsult.h']=(ROOT/'src/source/PlayerInsult.h').read_bytes()
    from tools.source_val_gesture import patch as patch_gesture
    patch_gesture(engine)
    for name in ('EnvironmentService.h','EnvironmentHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('Horizon.h','RoadReflections.h','RoadReflectionsLogic.h','GraphicsTweaksLogic.h','CoronaVisibility.h','AlphaSmoke.h'):
        engine['src/extras/'+name]=(ROOT/'src/source'/name).read_bytes()
    from tools.source_val_environment import patch as patch_environment
    patch_environment(engine)
    for name in ('TimecycleService.h','TimecycleHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/TimecycleChoice.h']=(ROOT/'src/source/TimecycleChoice.h').read_bytes()
    from tools.source_val_timecycle import patch as patch_timecycle
    patch_timecycle(engine)
    for name in ('AnimationService.h','AnimationHost.cpp','AnimationHost.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('VehiclePoseLayers.h','AnimationLayers.h'):
        engine['src/extras/'+name]=(ROOT/'src/source'/name).read_bytes()
    from tools.source_val_animation import patch as patch_animation
    patch_animation(engine)
    for name in ('MaterialService.h','MaterialHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/VehicleMaterials.h']=(ROOT/'src/source/VehicleMaterials.h').read_bytes()
    from tools.source_val_materials import patch as patch_materials
    patch_materials(engine)
    for name in ('MenuService.h','MenuHost.h','MenuHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/GameResourcePath.h']=(ROOT/'src/source/GameResourcePath.h').read_bytes()
    engine['src/core/Frontend.cpp']=b'#include "MenuHost.h"\n'+engine['src/core/Frontend.cpp']
    menu_entry=b'CMenuManager::DrawFrontEndNormal()\n{\n\tCSprite2d::InitPerFrame();\n\tCFont::InitPerFrame();'
    if engine['src/core/Frontend.cpp'].count(menu_entry)!=2:raise ValueError('Pinned PC/PS2 frontend entries differ')
    engine['src/core/Frontend.cpp']=engine['src/core/Frontend.cpp'].replace(menu_entry,menu_entry+b'\n    if(Re3CampaignDrawMenuRoot(*this))return;')
    for name in ('AsyncDiscovery.h','ControllerDiscovery.h','ControllerDiscoveryNative.h','ControllerDiscovery.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/skel/win/win.cpp']=b'#include "ControllerDiscovery.h"\n'+engine['src/skel/win/win.cpp']
    replace_once(engine,'src/skel/win/win.cpp',b'#define WITHDINPUT\n',b'#define WITHDINPUT\n#include "ControllerDiscoveryNative.h"\n')
    replace_once(engine,'src/skel/win/win.cpp',b'\t\t_InputInitialiseJoys();',b'\t\tRe3StartControllerDiscovery();')
    replace_once(engine,'src/skel/win/win.cpp',b'void _InputShutdown()\n{',b'void _InputShutdown()\n{\n    Re3StopControllerDiscovery();')
    replace_once(engine,'src/skel/win/win.cpp',
                 b'hr = PSGLOBAL(dinterface)->EnumDevices(DI8DEVCLASS_GAMECTRL,  _InputEnumDevicesCallback, nil, DIEDFL_ATTACHEDONLY );',
                 b'Re3VisitControllerDevices(_InputEnumDevicesCallback, nil);\n    hr = S_OK;')
    engine['src/core/Pad.cpp']=b'#include "ControllerDiscovery.h"\n'+engine['src/core/Pad.cpp']
    replace_once(engine,'src/core/Pad.cpp',b'void CPad::UpdatePads(void)\n{',b'void CPad::UpdatePads(void)\n{\n#ifdef _WIN32\n    Re3PollControllerDiscovery();\n#endif')
    for name in ('MenuAudioHost.cpp','MenuAudioService.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    engine['src/extras/MenuMusic.h']=(ROOT/'src/source/MenuMusic.h').read_bytes()
    from tools.source_val_menu_audio import patch as patch_menu_audio
    patch_menu_audio(engine)
    for name in ('MenuFlowHost.cpp','MenuFlowHost.h','MenuFlowService.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_menu_flow import patch as patch_menu_flow
    patch_menu_flow(engine)
    from tools.source_val_hud import patch as patch_hud
    patch_hud(engine)
    from tools.source_val_fonts import patch as patch_fonts
    patch_fonts(engine)
    from tools.source_val_menu_presentation import patch as patch_menu_presentation
    patch_menu_presentation(engine)
    from tools.source_val_overlay import patch as patch_overlay
    patch_overlay(engine)
    from tools.source_val_dialogue import patch as patch_dialogue
    patch_dialogue(engine)
    from tools.source_val_effects import patch as patch_effects
    patch_effects(engine)
    for name in ('VehicleShapeHost.cpp','VehicleShapeHost.h','VehicleShapeService.h','VehicleShapeMesh.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_vehicle_shape import patch as patch_vehicle_shape
    patch_vehicle_shape(engine)
    for name in ('CharacterService.h','CharacterHost.h','CharacterHost.cpp','GripHost.h','GripHost.cpp','SteeringHost.h','SteeringHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_characters import patch as patch_characters
    patch_characters(engine)
    from tools.source_val_rigs import patch as patch_rigs
    patch_rigs(engine)
    for name in ('AppearanceService.h','AppearanceHost.cpp','AppearanceHost.h','PreviewHost.cpp','PreviewHost.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('StockSkinArchive.h','StockPlayerModel.h'):
        engine['src/extras/'+name]=(ROOT/'src/source'/name).read_bytes()
    from tools.source_val_appearance import patch as patch_appearance
    patch_appearance(engine)
    from tools.source_val_fire import patch as patch_fire
    patch_fire(engine)
    from tools.source_val_radio import patch as patch_radio
    patch_radio(engine)
    from tools.source_val_darkel import patch as patch_darkel
    patch_darkel(engine)
    from tools.source_val_darkel_scene import patch as patch_darkel_scene
    patch_darkel_scene(engine)
    from tools.source_val_alpha_weapons import patch as patch_alpha_weapons
    patch_alpha_weapons(engine)
    from tools.source_val_shadows import patch as patch_shadows
    patch_shadows(engine)
    from tools.source_val_antialiasing import patch as patch_antialiasing
    patch_antialiasing(engine)
    for name in ('BuskerService.h','BuskerHost.cpp','BuskerHost.h','BuskerSoundHost.cpp','BuskerSoundHost.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_buskers import patch as patch_buskers
    patch_buskers(engine)
    from tools.source_val_industry import patch_ped_render
    patch_ped_render(engine)
    from tools.source_val_pipelines import patch as patch_pipelines
    patch_pipelines(engine)
    from tools.source_val_loading import patch as patch_loading
    patch_loading(engine)
    for name in ('GirlsService.h','GirlsHost.cpp','GirlsHost.h'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_girls import patch as patch_girls
    patch_girls(engine)
    from tools.source_val_player_setup import patch as patch_player_setup
    patch_player_setup(engine)
    from tools.source_val_police import patch as patch_police
    patch_police(engine)
    from tools.source_val_map import patch as patch_map
    patch_map(engine)
    from tools.source_val_mission_flow import patch as patch_mission_flow
    patch_mission_flow(engine)
    from tools.source_val_spawn_policy import patch as patch_spawn_policy
    patch_spawn_policy(engine)
    from tools.source_val_script_areas import patch as patch_script_areas
    patch_script_areas(engine)
    from tools.source_val_gallery import patch as patch_gallery
    patch_gallery(engine)
    from tools.source_val_settings import patch as patch_settings
    patch_settings(engine)
    for name in ('TrainerService.h','TrainerHost.h','TrainerHost.cpp','TrainerCanvasHost.h','TrainerCanvasHost.cpp','TutorialService.h','TutorialHost.h','TutorialHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_trainer import patch as patch_trainer
    patch_trainer(engine)
    from tools.source_val_tutorials import patch as patch_tutorials
    patch_tutorials(engine)
    from tools.source_val_trip_skip import patch as patch_trip_skip
    patch_trip_skip(engine)
    for name in ('SampleBankService.h','SampleBankHost.h','SampleBankHost.cpp'):
        engine['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_sample_bank import patch as patch_sample_bank
    patch_sample_bank(engine)
    from tools.source_val_menu_navigation import patch as patch_menu_navigation
    patch_menu_navigation(engine)
    library='librw_d3d11' if renderer=='d3d11' else 'librw'
    library_archive='librw-d3d11.zip' if renderer=='d3d11' else 'librw.zip'
    engine.update({'vendor/librw/' + name: data for name, data in
                   archive_files(fetch(library, cache / library_archive)).items()})
    pixel_backend = 'PixelHostD3D11.cpp' if renderer == 'd3d11' else 'PixelHost.cpp'
    engine['vendor/librw/src/PixelBuildingSurface.h'] = (ROOT/'src/mod_api/PixelBuildingSurface.h').read_bytes()
    for name in ('PixelHost.h','PixelHostScene.h','PixelHostScene.cpp','PixelWorldProjection.h',pixel_backend,
                 'PixelShadowHost.h','PixelLocalLightHost.h',
                 'PixelService.h','SanAndreasWind.h','TextureMipmapHost.h','TextureMipmapHost.cpp'):
        engine['src/extras/' + name]=(ROOT/'src/mod_api'/name).read_bytes()
    from tools.source_val_pixel import patch as patch_pixel
    patch_pixel(engine,native_d3d9=renderer=='d3d9')
    from tools.source_parametric_water import patch as patch_water
    patch_water(engine, native_d3d9=renderer=='d3d9')
    if renderer=='d3d11':
        from tools.source_d3d11 import integrate_renderer
        integrate_renderer(engine,renderer,None,clean_base=True)
    from tools.source_val_effects import library as patch_effect_library
    patch_effect_library(engine,renderer)
    from tools.source_val_antialiasing import library as patch_antialiasing_library
    patch_antialiasing_library(engine,renderer)
    from tools.source_val_map import library as patch_map_library
    patch_map_library(engine,renderer)
    loader = archive_files(fetch('modloader', cache / 'modloader.zip'))
    replace_once(loader,'src/core/loader.hpp',b'        friend class  TheMenu;',
                 b'        friend class  TheMenu;\n        friend class Re3ModMenuBridge;')
    loader['src/core/re3-menu-bridge.cpp']=(ROOT/'src/modloader/Re3MenuBridge.cpp').read_bytes()
    loader['src/core/CollectionProfile.h']=(ROOT/'src/mod_api/CollectionProfile.h').read_bytes()
    replace_once(loader,'src/core/modinfo.cpp',
                 b'    this->ignored = parent.Profile().IsIgnored(this->GetName());',
                 b'''    extern int Re3ModAssetPriority(const char*,int);
    const auto& profile = parent.Profile();
    const auto& name = this->GetName();
    this->ignored = profile.IsIgnored(name);
    if (loader.game_id == MODLOADER_GAME_RE3)
        this->ignored = Re3ModAssetPriority(name.c_str(),this->ignored ? 0 : profile.GetPriority(name)) == 0;''')
    replace_once(loader,'src/core/modinfo.cpp',
                 b'    auto priority = parent.Profile().GetPriority(this->name);',
                 b'''    auto priority = parent.Profile().GetPriority(this->name);
    extern int Re3ModAssetPriority(const char*,int);
    if (loader.game_id == MODLOADER_GAME_RE3)
        priority = Re3ModAssetPriority(this->name.c_str(),priority);''')
    # Explicit direct mounts are read by their owning module. Do not offer the
    # same world archives/configuration to the retail replacement backends.
    replace_once(loader,'src/core/modinfo.cpp',
                 b'        // Nested Mod Loader folder...\n',
                 b'''        if(loader.game_id == MODLOADER_GAME_RE3 && file.is_dir)
        {
            // Scan runs with the selected mod as its current directory.
            const auto marker = filedir + "\\\\.val-assets";
            const auto attributes = GetFileAttributesA(marker.c_str());
            if(attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
            {
                file.recursive = false;
                return true;
            }
        }
        // Nested Mod Loader folder...
''')
    replace_once(loader, 'src/core/folder.cpp', b'    profiles.clear();',
                 b'    // Unlink each profile before its destructor visits the remaining profiles.\n    RemoveProfiles();')
    loader['CMakeLists.txt'] = (ROOT / 'tools/modloader.cmake').read_bytes()
    # Fatal startup errors can call ExitProcess without loader.Shutdown. Do not
    # let the loader CRT destroy interdependent profile/plugin containers then.
    loader['src/core/ProcessLifetime.h']=(ROOT/'src/mod_api/ProcessLifetime.h').read_bytes()
    replace_once(loader,'src/core/loader.hpp',b'extern class Loader loader;',b'extern class Loader& loader;')
    loader['src/core/loader.cpp']=b'#include "ProcessLifetime.h"\n'+loader['src/core/loader.cpp']
    replace_once(loader,'src/core/loader.cpp',b'Loader loader;',
                 b'static re3mod::ProcessLifetime<Loader> loaderLifetime;\nLoader& loader=loaderLifetime.Get();')
    replace_once(loader,'src/core/loader.cpp',b'    if(fdwReason == DLL_PROCESS_ATTACH)',
                 b'    if(fdwReason == DLL_PROCESS_DETACH && lpvReserved)loaderLifetime.AbandonAtProcessExit();\n    if(fdwReason == DLL_PROCESS_ATTACH)')
    from tools.loader_native_fixes import text_handler,stream_handler
    for name in ('NativeTextBridge.h','TextService.h','Re3ModApi.h'):
        loader['src/plugins/gta3/std.text/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for path,repair in [('src/plugins/gta3/std.text/text.cpp',text_handler),('src/plugins/gta3/std.stream/main.cpp',stream_handler)]:
        loader[path]=repair(loader[path].decode('latin1')).encode('latin1')
    for name in ('Re3ModApi.h', 'ModuleLibrary.h', 'NativeModules.cpp'):
        loader['src/plugins/re3.modules/' + name] = (ROOT / 'src/mod_api' / name).read_bytes()
    loader['CMakeLists.txt'] += b'''\nadd_library(re3.modules SHARED src/plugins/re3.modules/NativeModules.cpp)
set_property(TARGET re3.modules PROPERTY CXX_STANDARD 17)
set_target_properties(re3.modules PROPERTIES PREFIX "")
'''
    return engine, loader


def prepare(cache, output,renderer='d3d9'):
    """Write only into an empty, explicitly selected output directory."""
    output = Path(output).resolve()
    if output.exists() and any(output.iterdir()):
        raise ValueError('Base output must be empty')
    engine, loader = sources(cache,renderer)
    for group, files in (('engine', engine), ('modloader', loader)):
        for name, data in files.items():
            path = output / group / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    return {'engine_files': len(engine), 'loader_files': len(loader),
            'compiled': False, 'module_api_version': 1,'renderer':renderer}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--renderer',choices=('d3d9','d3d11'),default='d3d9')
    args = parser.parse_args()
    print(json.dumps(prepare(args.cache, args.output,args.renderer), indent=2))
