cmake_minimum_required(VERSION 3.22)

# Static MSVC runtime so the plugin needs no Visual C++ redistributable on Windows.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(SubChoke VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

option(SUBCHOKE_BUILD_TESTS "Build unit tests and the render tool" ON)
set(SUBCHOKE_FORMATS VST3 CACHE STRING "Plugin formats to build")

juce_add_plugin(SubChoke
    COMPANY_NAME "SubChoke"
    PRODUCT_NAME "SUBCHOKE"
    PLUGIN_MANUFACTURER_CODE Schk
    PLUGIN_CODE Sch1
    FORMATS ${SUBCHOKE_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion
    BUNDLE_ID com.subchoke.subchoke)

target_sources(SubChoke PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Presets.cpp)

target_include_directories(SubChoke PUBLIC Source)

target_compile_definitions(SubChoke PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SubChoke
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(SUBCHOKE_BUILD_TESTS)
    # The test runner and the render tool link straight against the plugin's shared code
    # (the static library juce_add_plugin creates), so they exercise exactly the same DSP.
    # The JUCE modules are already compiled into that library, so only borrow its include
    # paths and definitions here rather than linking the modules a second time.
    foreach(tool subchoke_tests subchoke_render)
        add_executable(${tool})
        target_link_libraries(${tool} PRIVATE SubChoke)
        target_include_directories(${tool} PRIVATE $<TARGET_PROPERTY:SubChoke,INCLUDE_DIRECTORIES>)
        target_compile_definitions(${tool} PRIVATE $<TARGET_PROPERTY:SubChoke,COMPILE_DEFINITIONS>)
        target_compile_options(${tool} PRIVATE $<TARGET_PROPERTY:SubChoke,COMPILE_OPTIONS>)
    endforeach()
    target_sources(subchoke_tests PRIVATE tests/TestMain.cpp)
    target_sources(subchoke_render PRIVATE tools/RenderMain.cpp)

    enable_testing()
    add_test(NAME subchoke_tests COMMAND subchoke_tests)
endif()
