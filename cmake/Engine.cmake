# Build the native runtime and, optionally, the pack's managed launcher.
# The upstream project builds its own vendored librw in the same build tree.
function(rnc_add_engine)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Race'n'Chase requires MSVC x64")
    endif()
    set(LIBRW_PLATFORM D3D9 CACHE STRING "RenderWare backend" FORCE)
    set(RE3_AUDIO OAL CACHE STRING "Audio backend" FORCE)
    set(OPENAL_INCLUDE_DIR "${RNC_SDK_DIR}/vendor/openal-soft/include")
    set(OPENAL_LIBRARY "${RNC_SDK_DIR}/vendor/openal-soft/libs/Win64/OpenAL32.lib")
    set(mpg123_INCLUDE_DIR "${RNC_SDK_DIR}/vendor/mpg123/include")
    set(mpg123_LIBRARIES "${RNC_SDK_DIR}/vendor/mpg123/lib/Win64/libmpg123-0.lib")
    add_subdirectory("${RNC_SOURCE_DIR}/engine" "${CMAKE_BINARY_DIR}/engine")

    # This historic flag also selects the engine's live component registry.
    # Keep the native ABI identical whether or not a profile is supplied.
    target_compile_definitions(re3 PRIVATE INTEGRATED_BETA)
    if(NOT RNC_WITH_LAUNCHER)
        set_source_files_properties("${RNC_SOURCE_DIR}/engine/src/skel/win/CollectionPreset.cpp"
            TARGET_DIRECTORY re3 PROPERTIES HEADER_FILE_ONLY TRUE)
        target_sources(re3 PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/NativeEntry.cpp")
        # A plain game directory doesn't contain the two Win64 audio runtimes.
        set(runtime "${CMAKE_BINARY_DIR}/engine/src/$<CONFIG>")
        set_target_properties(re3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${runtime}")
        add_custom_target(rnc_audio
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${runtime}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${RNC_SDK_DIR}/vendor/openal-soft/dist/Win64/OpenAL32.dll"
                "${RNC_SDK_DIR}/vendor/mpg123/dist/Win64/libmpg123-0.dll"
                "${runtime}" VERBATIM)
        add_dependencies(re3 rnc_audio)
        return()
    endif()

    target_include_directories(re3 PRIVATE "${RNC_SDK_DIR}/netfx")
    get_filename_component(root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    set(profile_sources "${root}/tools/collection")
    set(sources
        Collection.cs BetaMount.cs BetaSession.cs ModPriorities.cs FocusAudio.cs
        RecordingMode.cs OriginalPayloads.cs WorldParts.cs WorldModelVariants.cs
        ArchiveReuse.cs FrontendText.cs PixelGfx.cs CollectionModProfile.cs
        NativeGta2000.cs DropInMods.cs BetaWeaponIcons.cs BetaOriginal.cs
        DirectBeta.cs)
    list(TRANSFORM sources PREPEND "${profile_sources}/")
    foreach(unit IN ITEMS FirstLaunch SetupGuard RaceControl ModPresets)
        list(APPEND sources "${root}/mods/open_beta/${unit}.cs")
    endforeach()
    list(APPEND sources "${profile_sources}/BetaAssets.cs"
        "${profile_sources}/PortableBeta.cs" "${profile_sources}/BetaJobs.cs")
    # Framework csc treats forward slashes in source arguments as switches.
    cmake_path(CONVERT "${sources}" TO_NATIVE_PATH_LIST csc_sources)

    find_program(RNC_CSC csc.exe PATHS "$ENV{SystemRoot}/Microsoft.NET/Framework64/v4.0.30319"
                 NO_DEFAULT_PATH REQUIRED)
    set(profile "${RNC_SOURCE_DIR}/engine/src/profile")
    set(output "${CMAKE_BINARY_DIR}/engine/src")
    set(module "${output}/Collection.netmodule")
    if(RNC_QA)
        target_compile_definitions(re3 PRIVATE RNC_QA)
    else()
        set(player /define:RNC_PLAYER)
    endif()
    add_custom_command(OUTPUT "${module}"
        # MSBuild's native LIB path may include optional SDKs missing from Build Tools.
        COMMAND "${CMAKE_COMMAND}" -E env --unset=LIB "${RNC_CSC}"
                /nologo /warnaserror+ /optimize+ /platform:anycpu /target:module
                /define:RNC_STANDALONE /define:STANDALONE /define:INTEGRATED_BETA ${player}
                /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll
                /reference:Microsoft.CSharp.dll /reference:System.Xml.Linq.dll
                "/out:${module}" ${csc_sources}
        DEPENDS ${sources} "${profile}/menu-labels.xml" VERBATIM)
    # Minimal Build Tools installations lack the CLR import library.
    add_custom_command(OUTPUT "${output}/mscoree.lib"
        COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${profile}/mscoree.def"
                "/out:${output}/mscoree.lib"
        DEPENDS "${profile}/mscoree.def" VERBATIM)
    add_custom_target(CollectionCLR DEPENDS "${module}" "${output}/mscoree.lib")
    add_dependencies(re3 CollectionCLR)
    target_compile_definitions(re3 PRIVATE RNC_STANDALONE)
    target_link_directories(re3 PRIVATE "${output}")
    target_link_options(re3 PRIVATE /LTCG /INCREMENTAL:NO
        "${module}" "/ASSEMBLYRESOURCE:${profile}/menu-labels.xml,menu-labels.xml")
    set_property(TARGET re3 APPEND PROPERTY LINK_DEPENDS "${module}" "${profile}/menu-labels.xml")
endfunction()
