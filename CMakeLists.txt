cmake_minimum_required(VERSION 3.24)

project(TrackLens VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(TrackLens
    COMPANY_NAME "Plugins by Dom"
    BUNDLE_ID "com.pluginsbydom.tracklens"
    PLUGIN_MANUFACTURER_CODE TrLn
    PLUGIN_CODE TrL1
    FORMATS VST3 Standalone
    PRODUCT_NAME "TrackLens"
    DESCRIPTION "Local tempo, scale, and chord analyzer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(TrackLens PRIVATE
    src/AnalysisTypes.cpp
    src/AnalysisTypes.h
    src/AnalysisWorkerClient.cpp
    src/AnalysisWorkerClient.h
    src/ChordTimeline.cpp
    src/ChordTimeline.h
    src/MidiExporter.cpp
    src/MidiExporter.h
    src/PluginEditor.cpp
    src/PluginEditor.h
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/SafePaths.h
    src/PreviewPlayer.cpp
    src/PreviewPlayer.h
)

file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/worker/analysis_worker.py" TRACKLENS_WORKER_SCRIPT_PATH)

target_compile_definitions(TrackLens PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(TrackLens PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

option(TRACKLENS_DEV_WORKER "Let the plugin run the worker script from this checkout. Never ship this." OFF)
if(TRACKLENS_DEV_WORKER)
    target_compile_definitions(TrackLens PRIVATE
        TRACKLENS_DEV_WORKER=1
        TRACKLENS_WORKER_SCRIPT="${TRACKLENS_WORKER_SCRIPT_PATH}")
endif()

juce_generate_juce_header(TrackLens)

option(TRACKLENS_BUILD_TESTS "Build TrackLens native tests" ON)
if(TRACKLENS_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(TrackLensTests PRODUCT_NAME "TrackLensTests")
    target_sources(TrackLensTests PRIVATE
        tests/TrackLensTests.cpp
        src/AnalysisTypes.cpp
        src/AnalysisTypes.h
        src/MidiExporter.cpp
        src/MidiExporter.h
    )
    target_link_libraries(TrackLensTests PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_core
        juce::juce_data_structures
    )
    target_compile_definitions(TrackLensTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    juce_generate_juce_header(TrackLensTests)
    add_test(NAME TrackLensTests COMMAND TrackLensTests)

    if(WIN32)
        add_executable(TrackLensVstSmoke tests/VstBundleSmoke.cpp)
        add_dependencies(TrackLensVstSmoke TrackLens_VST3)
        add_test(NAME TrackLensVstBundleLoads
                 COMMAND TrackLensVstSmoke "$<TARGET_FILE:TrackLens_VST3>")
    endif()
endif()
