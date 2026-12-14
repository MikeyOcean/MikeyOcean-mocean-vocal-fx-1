include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.1
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(Catch2)

add_executable(ocean_dsp_tests
    TempoMathTests.cpp
    StutterTests.cpp
    TakeRecorderTests.cpp
    ReverbTests.cpp
    ReverseReverbTests.cpp)

target_link_libraries(ocean_dsp_tests PRIVATE ocean::dsp Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(ocean_dsp_tests)

# Offline render harness (demo audio / listening tests)
add_executable(ocean_render_demo ${PROJECT_SOURCE_DIR}/tools/render_demo.cpp)
target_link_libraries(ocean_render_demo PRIVATE ocean::dsp)

# Integration test against the real plugin processor (needs the plugin targets)
if(MVFX_BUILD_PLUGIN)
    add_executable(plugin_capture_test PluginCaptureTest.cpp)
    target_link_libraries(plugin_capture_test PRIVATE MoceanVocalFX1)
    # Reuse the plugin's own include paths and JUCE/plugin definitions (modules are compiled into MoceanVocalFX1).
    target_include_directories(plugin_capture_test PRIVATE ${PROJECT_SOURCE_DIR}/plugin/source
        $<TARGET_PROPERTY:MoceanVocalFX1,INCLUDE_DIRECTORIES>)
    target_compile_definitions(plugin_capture_test PRIVATE $<TARGET_PROPERTY:MoceanVocalFX1,COMPILE_DEFINITIONS>)
    target_compile_features(plugin_capture_test PRIVATE cxx_std_17)
    add_test(NAME plugin_capture_test COMMAND plugin_capture_test)

    add_executable(plugin_state_test PluginStateTest.cpp)
    target_link_libraries(plugin_state_test PRIVATE MoceanVocalFX1)
    target_include_directories(plugin_state_test PRIVATE ${PROJECT_SOURCE_DIR}/plugin/source
        $<TARGET_PROPERTY:MoceanVocalFX1,INCLUDE_DIRECTORIES>)
    target_compile_definitions(plugin_state_test PRIVATE $<TARGET_PROPERTY:MoceanVocalFX1,COMPILE_DEFINITIONS>)
    target_compile_features(plugin_state_test PRIVATE cxx_std_17)
    add_test(NAME plugin_state_test COMMAND plugin_state_test)
endif()

# Headless UI snapshot with audio running (visual check of the live display)
if(MVFX_BUILD_PLUGIN)
    add_executable(plugin_ui_snapshot ${PROJECT_SOURCE_DIR}/tools/ui_snapshot.cpp)
    target_link_libraries(plugin_ui_snapshot PRIVATE MoceanVocalFX1)
    target_include_directories(plugin_ui_snapshot PRIVATE ${PROJECT_SOURCE_DIR}/plugin/source
        $<TARGET_PROPERTY:MoceanVocalFX1,INCLUDE_DIRECTORIES>)
    target_compile_definitions(plugin_ui_snapshot PRIVATE $<TARGET_PROPERTY:MoceanVocalFX1,COMPILE_DEFINITIONS>)
    target_compile_features(plugin_ui_snapshot PRIVATE cxx_std_17)
endif()

if(MVFX_BUILD_PLUGIN)
    add_executable(plugin_knob_anim ${PROJECT_SOURCE_DIR}/tools/knob_anim.cpp)
    target_link_libraries(plugin_knob_anim PRIVATE MoceanVocalFX1)
    target_include_directories(plugin_knob_anim PRIVATE ${PROJECT_SOURCE_DIR}/plugin/source
        $<TARGET_PROPERTY:MoceanVocalFX1,INCLUDE_DIRECTORIES>)
    target_compile_definitions(plugin_knob_anim PRIVATE $<TARGET_PROPERTY:MoceanVocalFX1,COMPILE_DEFINITIONS>)
    target_compile_features(plugin_knob_anim PRIVATE cxx_std_17)
endif()

if(MVFX_BUILD_PLUGIN)
    add_executable(plugin_cpu_profile ${PROJECT_SOURCE_DIR}/tools/cpu_profile.cpp)
    target_link_libraries(plugin_cpu_profile PRIVATE MoceanVocalFX1)
    target_include_directories(plugin_cpu_profile PRIVATE ${PROJECT_SOURCE_DIR}/plugin/source
        $<TARGET_PROPERTY:MoceanVocalFX1,INCLUDE_DIRECTORIES>)
    target_compile_definitions(plugin_cpu_profile PRIVATE $<TARGET_PROPERTY:MoceanVocalFX1,COMPILE_DEFINITIONS>)
    target_compile_features(plugin_cpu_profile PRIVATE cxx_std_17)
endif()
