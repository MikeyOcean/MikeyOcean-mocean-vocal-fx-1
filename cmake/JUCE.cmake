# Fetch JUCE (pinned) or use a local checkout via -DMVFX_JUCE_PATH=/path/to/JUCE
include(FetchContent)

set(MVFX_JUCE_TAG "9.0.7" CACHE STRING "JUCE git tag")

if(MVFX_JUCE_PATH)
    add_subdirectory(${MVFX_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${MVFX_JUCE_TAG}
        GIT_SHALLOW    ON
        GIT_PROGRESS   ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(MVFX_CLAP)
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        main
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(clap-juce-extensions)
endif()
