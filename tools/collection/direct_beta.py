"""Link both desktop Beta profiles into the Windows Collection host."""
from pathlib import Path
import shutil

from .build import SOURCE, build_profile_library
from .prepare_re3 import replace_once


def integrate(engine: Path):
    win = engine / "src/skel/win/win.cpp"
    text = win.read_text(encoding="latin-1")
    text = replace_once(text, "int PASCAL\nWinMain(HINSTANCE instance,",
                        "static int RunGame(HINSTANCE, CMDSTR, int);\n\nint PASCAL\nWinMain(HINSTANCE instance,")
    marker = "if (preset >= 0) ExitProcess(static_cast<UINT>(preset));"
    text = replace_once(text, marker, marker + r"""
    return RunGame(instance, GetCommandLine(), cmdShow);
}

static bool runningProfile = false;
static bool verifyBeta = false;
bool CollectionVerifying() { return verifyBeta; }
bool CollectionProfileRunning() { return runningProfile; }

// Called on the profile STA with only the native game arguments.
extern "C" __declspec(dllexport) int WINAPI CollectionPlay(char *args)
{
    // Environment.SetEnvironmentVariable updates Win32. Refresh the CRT copy
    // consumed by native feature switches before RenderWare starts.
    LPCH block = GetEnvironmentStringsA();
    if (!block) return 1;
    for (const char *entry = block; *entry; entry += strlen(entry) + 1)
        if (!_strnicmp(entry, "GTA_COLLECTION_", 15)) _putenv(entry);
    FreeEnvironmentStringsA(block);
    verifyBeta = strcmp(args, "re3.exe --verify-beta") == 0;
    if (verifyBeta) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        const char* wave = getenv("BETA_CREDITS_WAVE");
        _putenv_s("ALSOFT_DRIVERS", wave && !strcmp(wave, "1") ? "wave" : "null");
    }
    runningProfile = true;
    return RunGame(GetModuleHandle(nullptr), args, SW_SHOWNORMAL);
}

static int RunGame(HINSTANCE instance, CMDSTR cmdLine, int cmdShow)
{""")
    text = replace_once(text, "\tcmdLine = GetCommandLine();", "\t// cmdLine already includes the executable.")
    # PortableGTA keeps userfiles beside the executable. The standalone launcher
    # names the Classic, E3 and Story folders through this environment variable.
    user_files = """ static CHAR szUserFiles[1024];
 const char *configured = getenv("GTA_COLLECTION_USERFILES");
 if (configured && configured[0] && strlen(configured) < sizeof(szUserFiles))
  strcpy(szUserFiles, configured);
 else
  strcpy(szUserFiles, "userfiles");
 _psCreateFolder(szUserFiles);
 return szUserFiles;"""
    spaced = """ static CHAR szUserFiles[256];
 strcpy(szUserFiles, "userfiles");
 _psCreateFolder(szUserFiles);
 return szUserFiles;"""
    tabbed = "\tstatic CHAR szUserFiles[256];\n\tstrcpy(szUserFiles, \"userfiles\");\n\t_psCreateFolder(szUserFiles);\n\treturn szUserFiles;"
    text = replace_once(text, spaced if spaced in text else tabbed, user_files)
    win.write_bytes(text.encode("latin-1"))
    # CollectionPlay already entered the selected profile. Raw game launches
    # still start in the executable directory.
    startup = engine / "src/extras/RuntimeStartup.cpp"
    code = startup.read_text(encoding="latin-1")
    code = replace_once(code, "const auto root=std::filesystem::path(executable).parent_path();",
                        "const auto root = CollectionProfileRunning() ? std::filesystem::current_path() : "
                        "std::filesystem::path(executable).parent_path();")
    startup.write_bytes(("extern bool CollectionProfileRunning();\n" + code).encode("latin-1"))
    folder = engine / "src/profile"
    folder.mkdir(exist_ok=True)
    build_profile_library(folder, integrated=True, standalone=True)
    shutil.copyfile(SOURCE / "menu-labels.xml", folder / "menu-labels.xml")
    # Minimal Build Tools installations may only have the CLR hosting headers.
    (folder / "mscoree.def").write_text("LIBRARY mscoree.dll\nEXPORTS\n_CorExeMain\n_CorDllMain\n", encoding="ascii")
    with (engine / "src/CMakeLists.txt").open("a", encoding="ascii") as output:
        output.write(r"""
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Integrated Collection profiles require Windows MSVC x64")
endif()
set(profile_dir "${CMAKE_CURRENT_SOURCE_DIR}/profile")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mscoree.lib"
    COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${profile_dir}/mscoree.def"
            "/out:${CMAKE_CURRENT_BINARY_DIR}/mscoree.lib"
    DEPENDS "${profile_dir}/mscoree.def" VERBATIM)
add_custom_target(CollectionCLR DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/mscoree.lib")
add_dependencies(${EXECUTABLE} CollectionCLR)
target_compile_definitions(${EXECUTABLE} PRIVATE INTEGRATED_BETA RNC_STANDALONE)
target_link_directories(${EXECUTABLE} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_options(${EXECUTABLE} PRIVATE /LTCG /INCREMENTAL:NO
    "${profile_dir}/Collection.netmodule" "/ASSEMBLYRESOURCE:${profile_dir}/menu-labels.xml,menu-labels.xml")
set_property(TARGET ${EXECUTABLE} APPEND PROPERTY LINK_DEPENDS
    "${profile_dir}/Collection.netmodule" "${profile_dir}/menu-labels.xml")
""")

def defer_profile_settings(engine: Path):
    # A child process used to inherit the switches before CRT initializers ran.
    # Our own static initializers run before the managed profile is selected.
    root = engine / "src"

    def update(file, pairs):
        target = root / file
        text = target.read_text(encoding="latin-1")
        for before, after in pairs:
            text = replace_once(text, before, after)
        target.write_bytes(text.encode("latin-1"))

    update("renderer/Font.cpp", [
        ('static bool collectionAlphaFonts = CollectionFeatures::Component("alpha-fonts",false);',
         """static bool& CollectionAlphaFonts()
{
    static bool enabled = CollectionFeatures::Component("alpha-fonts", false);
    return enabled;
}"""),
        ("collectionAlphaFonts=enabled;", "CollectionAlphaFonts()=enabled;"),
        ("CollectionAlphaWidths(collectionAlphaFonts);", "CollectionAlphaWidths(CollectionAlphaFonts());")])
    update("core/re3.cpp", [
        ("!CollectionFeatures::IiiBeta() && featuresIni.read(featuresCfg)",
         '!CollectionFeatures::Enabled("GTA_COLLECTION_III_BETA") && featuresIni.read(featuresCfg)')])
    update("extras/PixelHost.cpp", [
        ('bool pixelSuspended=std::getenv("GTA_COLLECTION_PIXEL") && !CollectionFeatures::Enabled("GTA_COLLECTION_PIXEL");',
         "bool pixelSuspended=false;"),
        ("void Re3PixelHostInit(){rw::d3d::re3PixelDepthProvider=Depth;",
         """void Re3PixelHostInit(){
    pixelSuspended = std::getenv("GTA_COLLECTION_PIXEL") && !CollectionFeatures::Enabled("GTA_COLLECTION_PIXEL");
    rw::d3d::re3PixelDepthProvider=Depth;""")])
