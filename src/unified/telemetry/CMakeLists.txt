add_library(rnc_telemetry SHARED FrameReport.cpp)
target_compile_features(rnc_telemetry PRIVATE cxx_std_17)
target_compile_options(rnc_telemetry PRIVATE /W4 /utf-8)
set_target_properties(rnc_telemetry PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
    OUTPUT_NAME FrameReport
    RUNTIME_OUTPUT_DIRECTORY "${stage}/profiles/Frame report/mods")
if(BUILD_TESTING)
    add_executable(rnc_telemetry_tests Test.cpp)
    target_compile_features(rnc_telemetry_tests PRIVATE cxx_std_17)
    set_target_properties(rnc_telemetry_tests PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
    add_dependencies(rnc_telemetry_tests rnc_telemetry)
    add_test(NAME rnc_telemetry_tests COMMAND rnc_telemetry_tests $<TARGET_FILE:rnc_telemetry>)
endif()
