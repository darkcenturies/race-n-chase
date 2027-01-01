find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_executable(rnc_timecycle_test Read.cpp)
target_link_libraries(rnc_timecycle_test PRIVATE rnc_stories_content)
add_test(NAME rnc_timecycle
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/check.py" $<TARGET_FILE:rnc_timecycle_test>)
add_executable(rnc_world_read_test WorldRead.cpp)
target_link_libraries(rnc_world_read_test PRIVATE rnc_stories_content)
add_test(NAME rnc_world_read
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/WorldCheck.py" $<TARGET_FILE:rnc_world_read_test>)
