add_executable(rnc_sim_tests SimulationTests.cpp)
target_compile_features(rnc_sim_tests PRIVATE cxx_std_17)
target_include_directories(rnc_sim_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../../src/chapters/sim")
add_test(NAME rnc_sim_tests COMMAND rnc_sim_tests)
