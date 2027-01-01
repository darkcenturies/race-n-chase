add_executable(rnc_bind_tests Test.cpp)
target_compile_features(rnc_bind_tests PRIVATE cxx_std_17)
target_compile_definitions(rnc_bind_tests PRIVATE VK_NO_PROTOTYPES WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(rnc_bind_tests PRIVATE
    "${headers}/include" "${CMAKE_CURRENT_LIST_DIR}/../../../src/unified/optimization")
add_test(NAME rnc_bind_tests COMMAND rnc_bind_tests)
add_test(NAME rnc_bind_disabled COMMAND rnc_bind_tests disabled)
