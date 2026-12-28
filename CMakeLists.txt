cmake_minimum_required(VERSION 3.22)

project(Shear VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    # Universal binary (Apple Silicon + Intel), runs on macOS 10.15 and later
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures")
endif()

option(SHEAR_BUILD_TESTS "Build the headless DSP test program" ON)
option(SHEAR_COPY_AFTER_BUILD "Copy the plugin into your system plugin folder after building" OFF)

# ---------------------------------------------------------------------------
# JUCE (downloaded automatically the first time you configure)
# ---------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.18-security
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# DSP engine: no GUI code, shared by the plugin and the test program
# ---------------------------------------------------------------------------
add_library(ShearEngine STATIC Source/DSP/ShearEngine.cpp)
target_include_directories(ShearEngine PUBLIC Source)
target_link_libraries(ShearEngine
    PUBLIC
        juce::juce_dsp
    PRIVATE
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
target_compile_definitions(ShearEngine PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

# ---------------------------------------------------------------------------
# The plugin
# ---------------------------------------------------------------------------
set(SHEAR_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SHEAR_FORMATS AU)
endif()

if(SHEAR_COPY_AFTER_BUILD)
    set(_copy TRUE)
else()
    set(_copy FALSE)
endif()

juce_add_plugin(Shear
    COMPANY_NAME                "Shear Audio"
    PLUGIN_MANUFACTURER_CODE    Shra
    PLUGIN_CODE                 Shr1
    FORMATS                     ${SHEAR_FORMATS}
    PRODUCT_NAME                "Shear"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${_copy}
    VST3_CATEGORIES             Fx Distortion
    AU_MAIN_TYPE                kAudioUnitType_Effect
    BUNDLE_ID                   com.shearaudio.shear
)

# The font files are embedded in the plugin (JetBrains Mono, SIL Open Font License)
set(SHEAR_FONT_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/Assets/JetBrainsMono-Medium.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/Assets/JetBrainsMono-Bold.ttf)
set(SHEAR_HAS_FONTS 1)
foreach(f ${SHEAR_FONT_FILES})
    if(NOT EXISTS ${f})
        set(SHEAR_HAS_FONTS 0)
    endif()
endforeach()

if(SHEAR_HAS_FONTS)
    juce_add_binary_data(ShearAssets SOURCES ${SHEAR_FONT_FILES})
    set_target_properties(ShearAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

target_sources(Shear PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Shear PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    SHEAR_HAS_FONTS=${SHEAR_HAS_FONTS})

target_link_libraries(Shear
    PRIVATE
        ShearEngine
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(SHEAR_HAS_FONTS)
    target_link_libraries(Shear PRIVATE ShearAssets)
endif()

# ---------------------------------------------------------------------------
# Headless DSP tests:  cmake --build build --target ShearTests && ./build/ShearTests
# ---------------------------------------------------------------------------
if(SHEAR_BUILD_TESTS)
    enable_testing()
    add_executable(ShearTests tests/EngineTests.cpp)
    add_test(NAME ShearDSP COMMAND ShearTests)
    target_link_libraries(ShearTests PRIVATE
        ShearEngine
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# Optional: render the plugin window to a PNG without a DAW (used for the screenshots)
#   cmake --build build --target ShearSnapshot
# ---------------------------------------------------------------------------
if(SHEAR_BUILD_TESTS)
    juce_add_console_app(ShearSnapshot PRODUCT_NAME "ShearSnapshot")
    set_target_properties(ShearSnapshot PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_sources(ShearSnapshot PRIVATE
        tools/Snapshot.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(ShearSnapshot PRIVATE Source)
    target_compile_definitions(ShearSnapshot PRIVATE
        JucePlugin_Name="Shear"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        SHEAR_HAS_FONTS=${SHEAR_HAS_FONTS})
    target_link_libraries(ShearSnapshot PRIVATE
        ShearEngine
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
    if(SHEAR_HAS_FONTS)
        target_link_libraries(ShearSnapshot PRIVATE ShearAssets)
    endif()
endif()
