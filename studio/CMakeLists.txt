cmake_minimum_required(VERSION 3.22)
project(Reel377Studio VERSION 2.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.14
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Separate product: its own name and plugin code, so it loads next to v1 (R377).
juce_add_plugin(Reel377Studio
    PRODUCT_NAME "Reel377Studio"
    PLUGIN_NAME "Reel377 Studio"
    COMPANY_NAME "HomeStudio"
    PLUGIN_MANUFACTURER_CODE Hmst
    PLUGIN_CODE R37S
    BUNDLE_ID com.homestudio.reel377studio
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Distortion Delay
    IS_SYNTH FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Artwork is shared with v1 and only read.
juce_add_binary_data(Reel377StudioArt SOURCES ../Assets/plate.jpg ../Assets/reel_l.png ../Assets/reel_r.png)
set_target_properties(Reel377StudioArt PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Reel377Studio PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Reel377Studio PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Reel377Studio
    PRIVATE Reel377StudioArt juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

enable_testing()
add_executable(Reel377StudioTests Tests/test_studio.cpp)
add_test(NAME dsp COMMAND Reel377StudioTests)
