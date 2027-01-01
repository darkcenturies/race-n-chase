# Experimental Win64 path. The default engine keeps its original vendored librw.
function(rnc_vulkan_archive key folder output)
    rnc_download("${key}" ".zip" archive)
    string(JSON sha GET "${pins}" "${key}" sha256)
    set(dest "${CMAKE_BINARY_DIR}/deps/${key}")
    if(NOT EXISTS "${dest}/${sha}.stamp" OR NOT IS_DIRECTORY "${dest}/${folder}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dest}")
        if(NOT IS_DIRECTORY "${dest}/${folder}")
            message(FATAL_ERROR "Unexpected ${key} archive layout")
        endif()
        file(TOUCH "${dest}/${sha}.stamp")
    endif()
    set(${output} "${dest}/${folder}" PARENT_SCOPE)
    set(${output}_archive "${archive}" PARENT_SCOPE)
endfunction()

function(rnc_prepare_vulkan staged_engine)
    if(RNC_WITH_LAUNCHER OR RNC_BUILD_MODS OR RNC_BUILD_MODLOADER OR RNC_QA)
        message(FATAL_ERROR "Native Vulkan currently supports plain or unified builds only.")
    endif()
    set(tools "${PROJECT_SOURCE_DIR}/tools/vulkan")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${tools}/pins.json" "${tools}/stage.py")
    file(READ "${tools}/pins.json" pins)
    rnc_vulkan_archive(rnc-librw-vulkan librw-vulkan-0cc4af5669523418999f9d46f13a497468c9f3fd rw)
    rnc_vulkan_archive(rnc-sdl SDL2-2.32.10 sdl)
    rnc_vulkan_archive(rnc-glslang glslang-16.1.0 glslang_source)

    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND "${Python3_EXECUTABLE}" -I -B "${tools}/stage.py"
        "${staged_engine}" "${rw}" "${rw_archive}" "${CMAKE_BINARY_DIR}"
        COMMAND_ERROR_IS_FATAL ANY)

    # The driver supplies vulkan-1.dll. Build only an import library from the
    # standard Vulkan entry point names in the pinned headers.
    set(VULKAN_LIBRARY "${CMAKE_BINARY_DIR}/vulkan-1.lib")
    if(NOT EXISTS "${VULKAN_LIBRARY}" OR "${CMAKE_BINARY_DIR}/vulkan.def" IS_NEWER_THAN "${VULKAN_LIBRARY}")
        execute_process(COMMAND "${CMAKE_AR}" /nologo /machine:x64
            "/def:${CMAKE_BINARY_DIR}/vulkan.def" "/out:${VULKAN_LIBRARY}"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
    set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${glslang_source}" glslang EXCLUDE_FROM_ALL)
    target_compile_options(glslang PRIVATE /MP4 /bigobj)
    set(GLSLANG_INCLUDE_DIR "${glslang_source}")
    set(LIB_glslang_default_resource_limits glslang-default-resource-limits)
    set(LIB_glslang glslang)
    set(LIB_SPIRV SPIRV)
    set(LIBRW_PLATFORM GL3 CACHE STRING "" FORCE)
    set(LIBRW_GL3_GFXLIB SDL2 CACHE STRING "" FORCE)
    set(LIBRW_GL3_VULKAN ON CACHE BOOL "" FORCE)
    set(SDL2_DIR "${sdl}/cmake")
    set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
    add_subdirectory("${rw}" native-librw)
    # This player owns a Win32 HWND. The separate Unix hosted API isn't used.
    file(GLOB hosted "${rw}/src/vulkan/hosted/*.cpp")
    set_source_files_properties(${hosted} TARGET_DIRECTORY librw PROPERTIES HEADER_FILE_ONLY TRUE)
    target_compile_features(librw PRIVATE cxx_std_17)
    target_compile_definitions(librw PRIVATE NOMINMAX)
    target_compile_options(librw PRIVATE /MP4 /bigobj /utf-8
        "/FI${PROJECT_SOURCE_DIR}/src/rendering/vulkan/Msvc.h")
    if(RNC_UNIFIED)
        set(runtime "${CMAKE_BINARY_DIR}/unified/$<CONFIG>/engines/iii")
    else()
        set(runtime "${CMAKE_BINARY_DIR}/engine/src/$<CONFIG>")
    endif()
    set(notices "${runtime}/licenses/native-vulkan")
    add_custom_target(rnc_vulkan_runtime ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${notices}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${sdl}/lib/x64/SDL2.dll" "${runtime}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${rw}/LICENSE" "${notices}/librw.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${sdl}/LICENSE.txt" "${notices}/SDL2.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${glslang_source}/LICENSE.txt" "${notices}/glslang.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${rw}/src/vulkan/ext/astcenc/LICENSE.txt" "${notices}/astcenc.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${rw}/src/vulkan/ext/include/LICENSE-vma.txt"
            "${rw}/src/vulkan/ext/include/LICENSE-vulkan-headers.md" "${notices}" VERBATIM)
endfunction()
