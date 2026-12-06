# Don - Key Drums
# Copyright (C) 2026 Don - Key Drums contributors
# SPDX-License-Identifier: AGPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()

project(DonKeyDrums VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DKD_BUILD_TESTS "Build the dkd-test offline render/test tool" ON)

add_subdirectory(external/JUCE)

# Engine sources are compiled into each target (JUCE modules are per-target).
set(DKD_ENGINE_SOURCES
    source/engine/SfzParser.cpp
    source/engine/SampleStore.cpp
    source/engine/Kit.cpp
    source/engine/DrumEngine.cpp)

# Embedded resources: groove library (original MIDI, CC0), logo, credits.
file(GLOB DKD_GROOVE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/grooves/*/*.mid")
juce_add_binary_data(DonKeyDrumsData
    HEADER_NAME DonKeyDrumsData.h
    NAMESPACE DonKeyDrumsData
    SOURCES
        resources/grooves/index.json
        resources/branding/don-key-icon-256.png
        resources/CREDITS.txt
        ${DKD_GROOVE_FILES})

set(DKD_UI_SOURCES
    source/grooves/GroovePlayer.cpp
    source/plugin/PluginProcessor.cpp
    source/plugin/PluginEditor.cpp
    source/ui/KitView.cpp
    source/ui/MainPanel.cpp
    source/ui/Theme.cpp)

set(DKD_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    DKD_VERSION_STRING="${PROJECT_VERSION}")

# ---------------------------------------------------------------------------
juce_add_plugin(DonKeyDrums
    PRODUCT_NAME "Don - Key Drums"
    COMPANY_NAME "Don-Key"
    BUNDLE_ID "com.mj.donkeydrums"
    PLUGIN_MANUFACTURER_CODE Mjsy
    PLUGIN_CODE Dkdr
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Drum
    COPY_PLUGIN_AFTER_BUILD ${APPLE}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(DonKeyDrums PRIVATE
    ${DKD_ENGINE_SOURCES}
    ${DKD_UI_SOURCES})

target_compile_definitions(DonKeyDrums PUBLIC
    ${DKD_COMMON_DEFINITIONS}
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DonKeyDrums
    PRIVATE
        DonKeyDrumsData
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
if(DKD_BUILD_TESTS)
    juce_add_console_app(dkd-test PRODUCT_NAME "dkd-test")
    target_sources(dkd-test PRIVATE
        ${DKD_ENGINE_SOURCES}
        tools/dkd-test/Main.cpp
        tools/dkd-test/TestKit.cpp)
    target_compile_definitions(dkd-test PRIVATE ${DKD_COMMON_DEFINITIONS})
    target_link_libraries(dkd-test
        PRIVATE
            juce::juce_audio_formats
            juce::juce_events
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# dkd-snapshot: renders the editor to PNG files (UI checks without a host).
if(DKD_BUILD_TESTS)
    juce_add_console_app(dkd-snapshot PRODUCT_NAME "dkd-snapshot")
    target_sources(dkd-snapshot PRIVATE
        ${DKD_ENGINE_SOURCES}
        ${DKD_UI_SOURCES}
        tools/dkd-snapshot/Main.cpp)
    target_compile_definitions(dkd-snapshot PRIVATE ${DKD_COMMON_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(dkd-snapshot
        PRIVATE
            DonKeyDrumsData
            juce::juce_audio_utils
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
