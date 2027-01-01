cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(Reel377 VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.14
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Reel377
    PRODUCT_NAME "Reel377"
    COMPANY_NAME "HomeStudio"
    PLUGIN_MANUFACTURER_CODE Hmst
    PLUGIN_CODE R377
    BUNDLE_ID com.homestudio.reel377
    FORMATS VST3 AU Standalone
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    IS_SYNTH FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE)

juce_add_binary_data(Reel377Art SOURCES Assets/plate.jpg Assets/reel_l.png Assets/reel_r.png)
set_target_properties(Reel377Art PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Reel377 PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Reel377 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Reel377
    PRIVATE Reel377Art juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

enable_testing()
add_executable(Reel377Tests Tests/test_dsp.cpp)
add_test(NAME dsp COMMAND Reel377Tests)
