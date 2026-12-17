cmake_minimum_required(VERSION 3.22)

# Runtime estatico en MSVC: el plugin no necesita instalar los VC++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(PluginWheel VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(MSVC)
    add_compile_options(/utf-8)
endif()

set(WHEEL_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h)

function(add_wheel_plugin target_name product_name plugin_code is_synth)
    juce_add_plugin(${target_name}
        COMPANY_NAME "808anarchy"
        PLUGIN_MANUFACTURER_CODE Anrc
        PLUGIN_CODE ${plugin_code}
        FORMATS VST3
        PRODUCT_NAME "${product_name}"
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(${target_name} PRIVATE ${WHEEL_SOURCES})
    target_include_directories(${target_name} PRIVATE Source)

    target_compile_definitions(${target_name} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_PLUGINHOST_VST3=1)

    target_link_libraries(${target_name}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags)
endfunction()

# Version efecto (para el mixer de FL Studio)
add_wheel_plugin(PluginWheelFX   "PluginWheelFX"   Pwfx FALSE)
# Version instrumento (para el canal / Channel rack de FL Studio)
add_wheel_plugin(PluginWheelINST "PluginWheelINST" Pwin TRUE)
