set(stage "${CMAKE_BINARY_DIR}/unified/$<CONFIG>")
add_subdirectory("${PROJECT_SOURCE_DIR}/tools/unified/stories" stories)
set(iii "${stage}/engines/iii")
target_sources(re3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/IiiPlayer.cpp")
target_compile_definitions(re3 PRIVATE RNC_UNIFIED)
set_target_properties(re3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${iii}"
    LIBRARY_OUTPUT_DIRECTORY "${iii}" OUTPUT_NAME player)
add_custom_target(rnc_stage_iii ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${RNC_hez}/gamefiles" "${iii}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${RNC_SDK_DIR}/vendor/openal-soft/dist/Win64/OpenAL32.dll"
        "${RNC_SDK_DIR}/vendor/mpg123/dist/Win64/libmpg123-0.dll"
        "${iii}" VERBATIM)
add_dependencies(rnc_stage_iii re3)
add_executable(regta Host.cpp GameData.cpp Discovery.cpp mods/PluginHost.cpp)
target_compile_features(regta PRIVATE cxx_std_20)
# Windows.Data.Json uses standard coroutines. Keep the UTF-8 ABI as char*.
target_compile_options(regta PRIVATE /W4 /utf-8 /Zc:char8_t-)
set_target_properties(regta PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${stage}" OUTPUT_NAME reGTA)
if(BUILD_TESTING)
    set(tests "${PROJECT_SOURCE_DIR}/tests/unified")
    add_subdirectory("${tests}/mods" mod_tests)
    add_executable(rnc_data_tests "${tests}/GameDataTests.cpp" GameData.cpp Discovery.cpp)
    target_compile_features(rnc_data_tests PRIVATE cxx_std_20)
    target_compile_definitions(rnc_data_tests PRIVATE RNC_DISCOVERY_TESTS)
    target_compile_options(rnc_data_tests PRIVATE /Zc:char8_t-)
    target_include_directories(rnc_data_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME rnc_data_tests COMMAND rnc_data_tests)
endif()
