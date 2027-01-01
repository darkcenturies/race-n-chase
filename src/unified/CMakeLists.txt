set(stage "${CMAKE_BINARY_DIR}/unified/$<CONFIG>")
add_subdirectory("${PROJECT_SOURCE_DIR}/tools/unified/stories" stories)
set(iii "${stage}/engines/iii")
target_sources(re3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/IiiPlayer.cpp")
target_compile_definitions(re3 PRIVATE RNC_UNIFIED)
target_include_directories(re3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(re3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${iii}"
    LIBRARY_OUTPUT_DIRECTORY "${iii}" OUTPUT_NAME player)
add_custom_target(rnc_stage_iii ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${RNC_hez}/gamefiles" "${iii}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${RNC_SDK_DIR}/vendor/openal-soft/dist/Win64/OpenAL32.dll"
        "${RNC_SDK_DIR}/vendor/mpg123/dist/Win64/libmpg123-0.dll"
        "${iii}" VERBATIM)
add_dependencies(rnc_stage_iii re3)
add_subdirectory(render)
add_subdirectory(telemetry)
add_executable(regta WIN32 Host.cpp Shelf.cpp Selector.cpp GameData.cpp Discovery.cpp Runtime.cpp
    mods/PluginHost.cpp mods/Profile.cpp)
target_link_options(regta PRIVATE /ENTRY:wmainCRTStartup)
target_link_libraries(regta PRIVATE gdiplus xinput9_1_0)
add_custom_target(rnc_selector
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${stage}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/tools/unified/selector.json"
        "${PROJECT_SOURCE_DIR}/tools/unified/shelf.json" "${stage}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/tools/unified/profiles" "${stage}/profiles" VERBATIM)
add_library(rnc_unified_presets SHARED "${PROJECT_SOURCE_DIR}/mods/open_beta/native/FusionFix.cpp")
target_include_directories(rnc_unified_presets PRIVATE "${PROJECT_SOURCE_DIR}/src/modloader/api")
target_compile_definitions(rnc_unified_presets PRIVATE RNC_PLUGIN_NAME="FusionFix")
set_target_properties(rnc_unified_presets PROPERTIES PREFIX "" SUFFIX ".asi" OUTPUT_NAME "FusionFix"
    RUNTIME_OUTPUT_DIRECTORY "${stage}/profiles/FusionFix 120/mods")
add_custom_target(rnc_profile_files
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:rnc_telemetry>" "${stage}/profiles/FusionFix 120/mods"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${stage}/profiles/Shared/mods"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:rnc_telemetry>" "${stage}/profiles/Shared/mods" VERBATIM)
add_dependencies(rnc_profile_files rnc_selector rnc_telemetry rnc_unified_presets)
add_dependencies(regta rnc_profile_files rnc_render)
target_compile_features(regta PRIVATE cxx_std_20)
# Windows.Data.Json uses standard coroutines. Keep the UTF-8 ABI as char*.
target_compile_options(regta PRIVATE /W4 /utf-8 /Zc:char8_t-)
set_target_properties(regta PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${stage}" OUTPUT_NAME reGTA)
if(BUILD_TESTING)
    set(tests "${PROJECT_SOURCE_DIR}/tests/unified")
    add_subdirectory("${tests}/mods" mod_tests)
    add_executable(rnc_runtime_tests "${tests}/RuntimeTests.cpp" Selector.cpp Runtime.cpp)
    target_compile_features(rnc_runtime_tests PRIVATE cxx_std_20)
    target_compile_options(rnc_runtime_tests PRIVATE /Zc:char8_t-)
    target_include_directories(rnc_runtime_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(rnc_runtime_tests PRIVATE windowsapp)
    add_test(NAME rnc_runtime_tests COMMAND rnc_runtime_tests)
    add_executable(rnc_data_tests "${tests}/GameDataTests.cpp" GameData.cpp Discovery.cpp)
    target_compile_features(rnc_data_tests PRIVATE cxx_std_20)
    target_compile_definitions(rnc_data_tests PRIVATE RNC_DISCOVERY_TESTS)
    target_compile_options(rnc_data_tests PRIVATE /Zc:char8_t-)
    target_include_directories(rnc_data_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME rnc_data_tests COMMAND rnc_data_tests)
endif()
