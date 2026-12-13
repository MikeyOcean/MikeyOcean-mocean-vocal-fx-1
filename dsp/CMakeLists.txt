add_library(ocean_dsp STATIC
    src/Version.cpp
    src/stutter/StutterProcessor.cpp
    src/capture/TakeRecorder.cpp
    src/reverb/FdnReverb.cpp
    src/reverb/ReverseReverb.cpp
)
add_library(ocean::dsp ALIAS ocean_dsp)

target_include_directories(ocean_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(ocean_dsp PUBLIC cxx_std_17)
set_target_properties(ocean_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(ocean_dsp PRIVATE /W4 /permissive-)
else()
    target_compile_options(ocean_dsp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()
