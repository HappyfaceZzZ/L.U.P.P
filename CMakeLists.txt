cmake_minimum_required(VERSION 3.22)

project(LUPP VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE: use a local checkout if JUCE_DIR is given, otherwise fetch from GitHub
#   cmake -B build -DJUCE_DIR=C:/path/to/JUCE
# ---------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Path to an existing JUCE checkout (optional)")

if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.18-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

option(LUPP_COPY_AFTER_BUILD "Copy the VST3 to the system VST3 folder (needs admin on Windows)" OFF)

juce_add_plugin(LUPP
    # The maker shown in hosts. The codes and the bundle id below identify the plugin in
    # saved projects and must never change (the bundle id keeps its value from before
    # the company got its name).
    COMPANY_NAME                "Little Red Cabin"
    BUNDLE_ID                   com.Rasmus.LUPP
    PLUGIN_MANUFACTURER_CODE    Rsms
    PLUGIN_CODE                 Lupp
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "L.U.P.P"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES             Analyzer Tools
    COPY_PLUGIN_AFTER_BUILD     ${LUPP_COPY_AFTER_BUILD})

target_sources(LUPP PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ReferenceLibrary.cpp
    Source/ui/AnalyserPanel.cpp
    Source/ui/ViewData.cpp
    Source/ui/BandController.cpp
    Source/ui/Pages.cpp
    Source/ui/Overlays.cpp)

target_include_directories(LUPP PRIVATE Source)

target_compile_definitions(LUPP PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=1)

# Embedded fonts (Inter + JetBrains Mono, both SIL OFL) so the UI looks the same everywhere
juce_add_binary_data(LuppFonts
    HEADER_NAME LuppFonts.h
    NAMESPACE LuppFonts
    SOURCES
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-Medium.otf
        Resources/fonts/Inter-SemiBold.otf
        Resources/fonts/JetBrainsMono-Regular.ttf
        Resources/fonts/JetBrainsMono-Bold.ttf)
set_target_properties(LuppFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(LUPP
    PUBLIC
        LuppFonts
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Small console test for the loudness meter (EBU R128 sanity checks)
# ---------------------------------------------------------------------------
option(LUPP_BUILD_TESTS "Build the loudness test program" OFF)
if(LUPP_BUILD_TESTS)
    add_executable(LoudnessTest Tests/LoudnessTest.cpp)
    target_include_directories(LoudnessTest PRIVATE Source)
    target_compile_features(LoudnessTest PRIVATE cxx_std_20)

    # Processor end-to-end test, links against the plugin's shared code
    add_executable(ProcessorTest Tests/ProcessorTest.cpp)
    target_include_directories(ProcessorTest PRIVATE Source $<TARGET_PROPERTY:LUPP,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ProcessorTest PRIVATE $<TARGET_PROPERTY:LUPP,COMPILE_DEFINITIONS>)
    target_compile_features(ProcessorTest PRIVATE cxx_std_20)
    target_link_libraries(ProcessorTest PRIVATE LUPP)

    add_executable(RobustnessTest Tests/RobustnessTest.cpp)
    target_include_directories(RobustnessTest PRIVATE Source $<TARGET_PROPERTY:LUPP,INCLUDE_DIRECTORIES>)
    target_compile_definitions(RobustnessTest PRIVATE $<TARGET_PROPERTY:LUPP,COMPILE_DEFINITIONS>)
    target_compile_features(RobustnessTest PRIVATE cxx_std_20)
    target_link_libraries(RobustnessTest PRIVATE LUPP)

    # Renders every page for docs/promo images
    add_executable(LuppScreenshots Tests/ScreenshotTool.cpp)
    target_include_directories(LuppScreenshots PRIVATE Source $<TARGET_PROPERTY:LUPP,INCLUDE_DIRECTORIES>)
    target_compile_definitions(LuppScreenshots PRIVATE $<TARGET_PROPERTY:LUPP,COMPILE_DEFINITIONS>)
    target_compile_features(LuppScreenshots PRIVATE cxx_std_20)
    target_link_libraries(LuppScreenshots PRIVATE LUPP)

    # Loads the built VST3 like a DAW and validates it (pluginval-style checks)
    juce_add_console_app(LuppHostTest PRODUCT_NAME "LuppHostTest")
    target_sources(LuppHostTest PRIVATE Tests/HostTest.cpp)
    target_compile_definitions(LuppHostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(LuppHostTest PRIVATE
        juce::juce_audio_processors juce::juce_audio_formats
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
