cmake_minimum_required(VERSION 3.22)
project(Eliya377 VERSION 2.3.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.14
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Separate product: its own name and plugin code, so it loads next to v1 (R377).
juce_add_plugin(Eliya377
    PRODUCT_NAME "Eliya Tape"
    PLUGIN_NAME "Eliya Tape"
    COMPANY_NAME "HomeStudio"
    PLUGIN_MANUFACTURER_CODE Hmst
    PLUGIN_CODE ETap
    BUNDLE_ID com.homestudio.eliyatape
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Distortion Delay
    IS_SYNTH FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Artwork is shared with v1 and only read.
juce_add_binary_data(Eliya377Art SOURCES Assets/plate.jpg Assets/knob.png ../Assets/reel_l.png ../Assets/reel_r.png)
set_target_properties(Eliya377Art PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Eliya377 PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Eliya377 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Eliya377
    PRIVATE Eliya377Art juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

enable_testing()
add_executable(Eliya377Tests Tests/test_studio.cpp)
add_test(NAME dsp COMMAND Eliya377Tests)
add_executable(EliyaTapeTests Tests/test_tape.cpp)
add_test(NAME tape COMMAND EliyaTapeTests)
