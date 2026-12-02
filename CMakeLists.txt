cmake_minimum_required(VERSION 3.22)

project(IsoRoom VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

option(ISOROOM_BUILD_PLUGIN "Build JUCE 8 IsoRoom audio plugin targets" ON)

include(CTest)

add_library(IsoRoomDsp STATIC
    source/dsp/Iso226.h
    source/dsp/Iso226.cpp
    source/dsp/ContourFilterBank.h
    source/dsp/ContourFilterBank.cpp
)

target_include_directories(IsoRoomDsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/source
)

target_compile_features(IsoRoomDsp PUBLIC cxx_std_20)
set_target_properties(IsoRoomDsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(IsoRoomDsp PRIVATE /W4)
else()
    target_compile_options(IsoRoomDsp PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ISOROOM_BUILD_PLUGIN)
    include(FetchContent)

    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.17-security
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    if(APPLE)
        set(ISOROOM_PLUGIN_FORMATS AU VST3 Standalone)
    else()
        set(ISOROOM_PLUGIN_FORMATS VST3 Standalone)
    endif()

    juce_add_plugin(IsoRoom
        COMPANY_NAME "IsoRoom Audio"
        BUNDLE_ID "com.isoroom.IsoRoom"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Isrm
        PLUGIN_CODE IsRm
        FORMATS ${ISOROOM_PLUGIN_FORMATS}
        PRODUCT_NAME "IsoRoom"
    )

    target_sources(IsoRoom PRIVATE
        source/PluginProcessor.h
        source/PluginProcessor.cpp
        source/PluginEditor.h
        source/PluginEditor.cpp
    )

    target_compile_features(IsoRoom PUBLIC cxx_std_20)

    target_compile_definitions(IsoRoom
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
    )

    target_link_libraries(IsoRoom
        PRIVATE
            IsoRoomDsp
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
endif()

if(BUILD_TESTING)
    add_executable(IsoRoomTests
        tests/Iso226Tests.cpp
    )
    target_link_libraries(IsoRoomTests PRIVATE IsoRoomDsp)
    target_compile_features(IsoRoomTests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(IsoRoomTests PRIVATE /W4)
    else()
        target_compile_options(IsoRoomTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME IsoRoomCpp20Tests COMMAND IsoRoomTests)
endif()
