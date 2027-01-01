# Vulkan loader ABI headers only. No driver or Vulkan SDK is bundled.
set(pins [=[{"render-headers":{
    "url":"https://codeload.github.com/KhronosGroup/Vulkan-Headers/zip/refs/tags/v1.3.290",
    "sha256":"918a8bb31b8312fd649fd1d1826443da870f33f3187c16c4528aa94927409bab"
}}]=])
rnc_download(render-headers ".zip" archive)
set(headers "${CMAKE_BINARY_DIR}/deps/Vulkan-Headers-1.3.290")
if(NOT EXISTS "${headers}/include/vulkan/vk_layer.h")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_BINARY_DIR}/deps")
endif()
add_library(rnc_render SHARED Render.cpp)
target_compile_features(rnc_render PRIVATE cxx_std_17)
target_compile_definitions(rnc_render PRIVATE VK_NO_PROTOTYPES WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(rnc_render PRIVATE "${headers}/include")
set_target_properties(rnc_render PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${stage}/render" OUTPUT_NAME RncRender)
add_custom_target(rnc_render_manifest
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${stage}/render"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/RncRender.json" "${stage}/render" VERBATIM)
add_dependencies(rnc_render rnc_render_manifest)
if(BUILD_TESTING)
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/unified/optimization" optimization_tests)
    add_executable(rnc_render_tests "${PROJECT_SOURCE_DIR}/tests/unified/render/Test.cpp")
    target_include_directories(rnc_render_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_features(rnc_render_tests PRIVATE cxx_std_17)
    add_test(NAME rnc_render_tests COMMAND rnc_render_tests)
    add_executable(rnc_present_tests "${PROJECT_SOURCE_DIR}/tests/unified/render/Present.cpp")
    target_compile_features(rnc_present_tests PRIVATE cxx_std_17)
    target_compile_definitions(rnc_present_tests PRIVATE VK_NO_PROTOTYPES WIN32_LEAN_AND_MEAN NOMINMAX)
    target_include_directories(rnc_present_tests PRIVATE "${headers}/include")
    add_dependencies(rnc_present_tests rnc_render)
    add_test(NAME rnc_present_tests COMMAND rnc_present_tests "$<TARGET_FILE:rnc_render>")
endif()
