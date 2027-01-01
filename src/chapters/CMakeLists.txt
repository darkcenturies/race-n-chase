# One native game. Chapter data supplies no executable files.
set(runtime "${CMAKE_BINARY_DIR}/engine/src/$<CONFIG>")
set_target_properties(re3 PROPERTIES OUTPUT_NAME reGTA)
target_compile_definitions(re3 PRIVATE RNC_UNIFIED RNC_CHAPTERS)
target_include_directories(re3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_custom_target(rnc_chapter_files ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${runtime}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/tools/unified/selector.json"
        "${PROJECT_SOURCE_DIR}/tools/unified/shelf.json" "${runtime}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${RNC_hez}/gamefiles" "${runtime}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/tools/chapters" "${runtime}" VERBATIM)
add_dependencies(re3 rnc_chapter_files rnc_vulkan_runtime)


add_subdirectory(content)
add_subdirectory(stories)
add_subdirectory(stream)
add_library(rnc_chapter_game STATIC ../unified/Shelf.cpp ../unified/Selector.cpp Entry.cpp Campaign.cpp Missions.cpp Scene.cpp Models.cpp Walk.cpp Explore.cpp ScriptStart.cpp)
target_link_libraries(rnc_chapter_game PRIVATE librw::librw)
target_compile_features(rnc_chapter_game PRIVATE cxx_std_20)
target_compile_options(rnc_chapter_game PRIVATE /Zc:char8_t- /W4 /utf-8)
target_link_libraries(rnc_chapter_game PRIVATE rnc_chapter_content rnc_stories_content
    rnc_chapter_stream gdiplus xinput9_1_0 ole32 shell32 windowsapp)
target_link_libraries(re3 PRIVATE rnc_chapter_game)
if(BUILD_TESTING)
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/chapters/core" chapter_core_tests)
    foreach(test IN ITEMS ScriptStart Walk)
        add_executable(rnc_${test}_tests "${PROJECT_SOURCE_DIR}/tests/chapters/${test}Tests.cpp")
        target_include_directories(rnc_${test}_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_compile_features(rnc_${test}_tests PRIVATE cxx_std_20)
        target_link_libraries(rnc_${test}_tests PRIVATE rnc_chapter_game)
        add_test(NAME rnc_${test}_tests COMMAND rnc_${test}_tests)
    endforeach()
    add_executable(rnc_mission_tests "${PROJECT_SOURCE_DIR}/tests/chapters/MissionTests.cpp")
    target_include_directories(rnc_mission_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_features(rnc_mission_tests PRIVATE cxx_std_20)
    target_link_libraries(rnc_mission_tests PRIVATE rnc_chapter_game rnc_chapter_content)
    add_test(NAME rnc_mission_tests COMMAND rnc_mission_tests)
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/chapters/content" chapter_content_tests)
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/chapters/sim" sim_tests)
    add_subdirectory("${PROJECT_SOURCE_DIR}/tests/chapters/stories" stories_tests)
endif()
