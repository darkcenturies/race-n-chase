# Keep the paths consumed by the optional Open Beta packager. Building re3
# alone never pulls in any of the dynamically loaded providers.
function(rnc_add_modloader)
    set(loader_build "${CMAKE_CURRENT_BINARY_DIR}/modloader")
    add_subdirectory("${RNC_SOURCE_DIR}/modloader" "${loader_build}")
    # The standalone loader project uses CMAKE_BINARY_DIR for its outputs.
    # Scope them to its own build directory when nested in Race'n'Chase.
    get_directory_property(targets DIRECTORY "${loader_build}" BUILDSYSTEM_TARGETS)
    set_target_properties(${targets} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${loader_build}/bin"
        LIBRARY_OUTPUT_DIRECTORY "${loader_build}/bin")
endfunction()

function(rnc_add_mods)
    set(plugins "${RNC_SOURCE_DIR}/engine/plugins")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/engine/src")
    add_custom_target(rnc_mods)
    foreach(manifest IN ITEMS modules extra inner)
        set(path "${plugins}/${manifest}.json")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
        file(READ "${path}" entries)
        string(JSON count LENGTH "${entries}")
        math(EXPR last "${count} - 1")
        if(count EQUAL 0)
            continue()
        endif()
        foreach(index RANGE ${last})
            string(JSON mod MEMBER "${entries}" ${index})
            add_library(${mod} MODULE "${plugins}/${mod}.cpp")
            set_target_properties(${mod} PROPERTIES
                SUFFIX ".asi" PREFIX "" CXX_STANDARD 17
                RUNTIME_OUTPUT_DIRECTORY "${output}"
                LIBRARY_OUTPUT_DIRECTORY "${output}")
            # Share the host ABI without linking another copy of RenderWare.
            target_compile_definitions(${mod} PRIVATE RNC_PLUGIN_NAME="${mod}"
                $<TARGET_PROPERTY:re3,COMPILE_DEFINITIONS>)
            target_include_directories(${mod} PRIVATE
                $<TARGET_PROPERTY:re3,INCLUDE_DIRECTORIES>)
            add_dependencies(rnc_mods ${mod})
        endforeach()
    endforeach()
    target_sources(DarkelMissions PRIVATE "${plugins}/DarkelJobs.cpp" "${plugins}/DarkelScenes.cpp")
    target_sources(Appearance PRIVATE "${plugins}/OutfitPreview.cpp")
endfunction()
