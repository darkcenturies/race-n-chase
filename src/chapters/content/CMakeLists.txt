add_library(rnc_chapter_content STATIC Catalog.cpp Placements.cpp
    ../../unified/Discovery.cpp ../../unified/GameData.cpp)
target_include_directories(rnc_chapter_content PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(rnc_chapter_content PUBLIC cxx_std_20)
target_compile_options(rnc_chapter_content PRIVATE /W4 /utf-8 /Zc:char8_t-)
target_link_libraries(rnc_chapter_content PRIVATE windowsapp advapi32)
