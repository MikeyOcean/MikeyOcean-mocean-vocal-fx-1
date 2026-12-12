include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.1
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(Catch2)

add_executable(ocean_dsp_tests
    TempoMathTests.cpp
    StutterTests.cpp)

target_link_libraries(ocean_dsp_tests PRIVATE ocean::dsp Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(ocean_dsp_tests)

# Offline render harness (demo audio / listening tests)
add_executable(ocean_render_demo ${PROJECT_SOURCE_DIR}/tools/render_demo.cpp)
target_link_libraries(ocean_render_demo PRIVATE ocean::dsp)
