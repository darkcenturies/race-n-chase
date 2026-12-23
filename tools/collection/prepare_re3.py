"""Prepare Hezkore re3 source with the collection's optional native controls."""

from pathlib import Path
import shutil

from tools.collection.build import SOURCE


ENGINE = "4b9007403805304b0c8eeb1f87a40b46ac99b9eb"
VICE = "c94a1d65f8cd0afc35fa4c535c2a8f42ca96f435"
LIBRW = "e5e485b345b34557d5a4ae6020eaf848503edea4"
ENGINE_HASH = "65e10953577e2ca2ddc6938d6d8830053b7eaae42f96e49c72a8175b28cf253a"
VICE_HASH = "2ef12e97f652210aa619fca4834558e827a4efa5b25e27a08389787d9b788c28"
LIBRW_HASH = "e9efefa70d01c80e007b8e34b0ba94d1bdabb287c8186e4441e844a18e97dee3"


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError(f"Hezkore's pinned engine changed near {before[:80]!r}")
    return text.replace(before, after)


def patch_native_window_focus(source):
    win = source / "src/skel/win/win.cpp"
    text = win.read_text(encoding="latin-1")
    mouse = "psMouseSetPos(RwV2d *pos)\n{"
    activation = "case WM_ACTIVATEAPP:\n\t\t{"
    edits = (
        (mouse, mouse + "\n\tif (GetForegroundWindow() != PSGLOBAL(window)) return;"),
        ("return !!ForegroundApp;", "return !!ForegroundApp && GetForegroundWindow() == PSGLOBAL(window);"),
        (activation, activation + """
\t\t\tif (!(BOOL)wParam) {
\t\t\t\tClipCursor(nil);
\t\t\t\tReleaseCapture();
\t\t\t\tif (PSGLOBAL(mouse)) PSGLOBAL(mouse)->Unacquire();
\t\t\t}"""),
    )
    # The merged GTA 2000 host can already carry the same Extended guards.
    for before, after in edits:
        if after not in text:
            text = replace_once(text, before, after)
    win.write_text(text, encoding="latin-1")


def patch_native_d3d9_startup(source):
    engine = source / "vendor/librw/src/engine.cpp"
    text = engine.read_text(encoding="latin-1")
    text = replace_once(text, '\tengine->device.system(DEVICEOPEN, (void*)p, 0);',
                        '''#ifdef RW_D3D9
    // DEVICEOPEN owns rollback of the native object when it returns failure.
    if (!engine->device.system(DEVICEOPEN, (void*)p, 0)) {
        rwFree(engine);
        engine = nil;
        return 0;
    }
#else
    engine->device.system(DEVICEOPEN, (void*)p, 0);
#endif''')
    text = replace_once(text, '\tengine->device.system(DEVICEINIT, nil, 0);',
                        '''#ifdef RW_D3D9
    // Leave the engine open so the caller can close it after failed creation.
    if (!engine->device.system(DEVICEINIT, nil, 0))
        return 0;
#else
    engine->device.system(DEVICEINIT, nil, 0);
#endif''')
    engine.write_text(text, encoding="latin-1")

    skeleton = source / "src/skel/skeleton.cpp"
    text = skeleton.read_text(encoding="latin-1")
    for call, message in (
        ("RwEngineOpen(&openParams)", "Native Direct3D 9 could not open a display adapter."),
        ("RwEngineStart()", "Native Direct3D 9 could not start the selected video mode."),
    ):
        marker = f'\tif (!{call})\n\t{{'
        report = f'''#ifdef RW_D3D9
        if (FILE* output = fopen("collection-renderer-error.txt", "w")) {{
            fputs("{message}\\n", output);
            fclose(output);
        }}
#endif'''
        text = replace_once(text, marker, marker + "\n" + report)
    skeleton.write_text(text, encoding="latin-1")

    win = source / "src/skel/win/win.cpp"
    text = win.read_text(encoding="latin-1")
    original = '''\tif( rsEVENTERROR == RsEventHandler(rsRWINITIALIZE, PSGLOBAL(window)) )
\t{
\t\tDestroyWindow(PSGLOBAL(window));

\t\tRsEventHandler(rsTERMINATE, nil);

\t\treturn FALSE;
\t}'''
    text = replace_once(text, original, original.replace('\t\treturn FALSE;', '\t\treturn 1;'))
    win.write_text(text, encoding="latin-1")


def patch_file(core, name, edits):
    path = core / name
    text = path.read_text(encoding="latin-1")
    for before, after in edits:
        text = replace_once(text, before, after)
    path.write_text('#include "CollectionFeatures.h"\n' + text, encoding="latin-1")


def patch_demos(source, *, extended=False):
    from tools.collection.d3d9_recovery import patch as patch_d3d9_recovery

    patch_d3d9_recovery(source, replace_once)
    core = source / "src"
    intro = 'gGameState = GS_START_UP;' if extended else 'gGameState = CIntroMovie::FirstState();'
    patch_file(core, "skel/win/win.cpp", [
        (intro, 'gGameState = CollectionFeatures::IiiDemo() ? GS_INIT_ONCE : ' + intro.split(' = ')[1]),
        ('gGameState = GS_INIT_FRONTEND;\n\t\t\t\t\t\tTRACE("gGameState = GS_INIT_FRONTEND;");',
         'gGameState = CollectionFeatures::IiiDemo() ? GS_INIT_PLAYING_GAME : GS_INIT_FRONTEND;'),
        ('if ( FrontEndMenuManager.m_bFirstTime == true )',
         'if ( FrontEndMenuManager.m_bFirstTime == true && !CollectionFeatures::IiiDemo() )'),
    ])
    patch_file(core, "core/Game.cpp", [
        ('if (!CCutsceneMgr::IsCutsceneProcessing() && !CTimer::GetIsCodePaused() && !FrontEndMenuManager.m_bMenuActive)\n'
         '\t\tFrontEndMenuManager.Process();',
         'if (CollectionFeatures::IiiDemo()) {\n'
         '\t\tif (!CTimer::GetIsCodePaused() && CPad::GetPad(0)->GetEscapeJustDown()) {\n'
         '\t\t\tif (CTimer::GetIsUserPaused())\n\t\t\t\tCTimer::EndUserPause();\n'
         '\t\t\telse\n\t\t\t\tCTimer::StartUserPause();\n\t\t}\n'
         '\t} else if (!CCutsceneMgr::IsCutsceneProcessing() && !CTimer::GetIsCodePaused() && !FrontEndMenuManager.m_bMenuActive) {\n'
         '\t\tFrontEndMenuManager.Process();\n\t}'),
    ])
    patch_file(core, "core/main.cpp", [
        ('if(name == nil)\n\t\treturn &splash;',
         'if(name == nil)\n\t\treturn &splash;\n\tif (CollectionFeatures::IiiBeta())\n\t\tname = "loadsc0";'),
    ])
    patch_file(core, "core/Streaming.cpp", [
        # Alpha streams the combined classic and GTA3D archives. Keep the
        # stock directory size for the Beta demo and optional reload mod.
        ('ms_pExtraObjectsDir = new CDirectory(EXTRADIRSIZE);',
         'ms_pExtraObjectsDir = new CDirectory(CollectionFeatures::IiiAlpha() ? 8192 : EXTRADIRSIZE);'),
        ('CStreaming::Init(void)\n{',
         'CStreaming::Init(void)\n{\n\tif (CollectionFeatures::IiiDemo()) {\n\t\tCStreaming::Init2();\n\t\treturn;\n\t}'),
    ])
    patch_file(core, "core/PlayerInfo.cpp", [
        ('m_pSkinTexture = CPlayerSkin::GetSkinTexture(m_aSkinName);',
         'if (CollectionFeatures::IiiBeta()) {\n\t\tm_pSkinTexture = nil;\n\t\treturn;\n\t}\n\t'
         'm_pSkinTexture = CPlayerSkin::GetSkinTexture(m_aSkinName);'),
    ])
    patch_file(core, "renderer/Hud.cpp", [
        ('CHud::SetVehicleName(wchar *name)\n{\n\tm_pVehicleName = name;',
         'CHud::SetVehicleName(wchar *name)\n{\n\tm_pVehicleName = CollectionFeatures::IiiBeta() ? nil : name;'),
    ])
    patch_file(core, "control/Script.cpp", [
        ('CFileMgr::ChangeDir("\\\\");\n\tswitch (ScriptToLoad)',
         'CFileMgr::ChangeDir("\\\\");\n\tif (CollectionFeatures::IiiDemo())\n'
         '\t\treturn CFileMgr::OpenFile("data\\\\main.scm", "rb");\n\tswitch (ScriptToLoad)'),
    ])


def patch_preset_entry(source, vice):
    shutil.copyfile(SOURCE / "CollectionPreset.cpp", source / "src/skel/win/CollectionPreset.cpp")
    win = source / "src/skel/win/win.cpp"
    text = win.read_text(encoding="latin-1")
    engine_name = "reVC" if vice else "re3"
    text = replace_once(text, "int cmdShow)\n{\n\tMSG message;",
                        f'int cmdShow)\n{{\n\textern int CollectionStartPreset(const wchar_t*);\n'
                        f'\tint preset = CollectionStartPreset(L"{engine_name}");\n'
                        '\tif (preset >= 0) ExitProcess(static_cast<UINT>(preset));\n\tMSG message{};')
    # wParam is meaningful as an exit code only when WM_QUIT was actually received.
    text = text.replace("return message.wParam;", "return message.message == WM_QUIT ? (int)message.wParam : 0;")
    win.write_text(text, encoding="latin-1")
    with (source / "src/CMakeLists.txt").open("a", encoding="ascii") as cmake:
        cmake.write('\ntarget_compile_features(${EXECUTABLE} PRIVATE cxx_std_17)\n'
                    'find_path(COLLECTION_NETFX_INCLUDE metahost.h HINTS "$ENV{NETFXSDKDir}/include/um" REQUIRED)\n'
                    'target_include_directories(${EXECUTABLE} PRIVATE "${COLLECTION_NETFX_INCLUDE}")\n'
                    'target_link_libraries(${EXECUTABLE} PRIVATE shell32)\n')
