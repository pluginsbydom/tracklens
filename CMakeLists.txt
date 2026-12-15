cmake_minimum_required(VERSION 3.24)

# The worker's libraries (PyTorch, llvmlite) come for Apple Silicon only. Ignored on Windows.
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "")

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

juce_add_binary_data(TrackLensFonts
    HEADER_NAME TrackLensFonts.h
    NAMESPACE TrackLensFonts
    SOURCES
        assets/fonts/Gabarito-400.ttf
        assets/fonts/Gabarito-500.ttf
        assets/fonts/Gabarito-700.ttf
)

set(TRACKLENS_VIEW_SOURCES
    src/AnalysisTypes.cpp
    src/AnalysisTypes.h
    src/ChordTimeline.cpp
    src/ChordTimeline.h
    src/HarmonyWheel.cpp
    src/HarmonyWheel.h
    src/LookAndFeel.cpp
    src/LookAndFeel.h
    src/ReducedMotion.cpp
    src/ReducedMotion.h
    src/TrackLensView.cpp
    src/TrackLensView.h
)

target_sources(TrackLens PRIVATE
    ${TRACKLENS_VIEW_SOURCES}
    src/AnalysisWorkerClient.cpp
    src/AnalysisWorkerClient.h
    src/MidiExporter.cpp
    src/MidiExporter.h
    src/PluginEditor.cpp
    src/PluginEditor.h
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/AppPaths.h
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
    TrackLensFonts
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

    # Renders the window to PNG files, to look at. Not a test.
    juce_add_console_app(TrackLensUiSnapshot PRODUCT_NAME "TrackLensUiSnapshot")
    target_sources(TrackLensUiSnapshot PRIVATE tests/UiSnapshot.cpp ${TRACKLENS_VIEW_SOURCES})
    target_link_libraries(TrackLensUiSnapshot PRIVATE
        TrackLensFonts
        juce::juce_gui_basics
        juce::juce_recommended_warning_flags
    )
    target_compile_definitions(TrackLensUiSnapshot PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    juce_generate_juce_header(TrackLensUiSnapshot)

    if(WIN32 OR APPLE)
        add_executable(TrackLensVstSmoke tests/VstBundleSmoke.cpp)
        add_dependencies(TrackLensVstSmoke TrackLens_VST3)
        add_test(NAME TrackLensVstBundleLoads
                 COMMAND TrackLensVstSmoke "$<TARGET_FILE:TrackLens_VST3>")
    endif()

    if(APPLE)
        juce_add_console_app(TrackLensWorkerTests PRODUCT_NAME "TrackLensWorkerTests")
        target_sources(TrackLensWorkerTests PRIVATE
            tests/WorkerClientTests.cpp
            src/AppPaths.h
            src/AnalysisWorkerClient.cpp
            src/AnalysisWorkerClient.h
            src/AnalysisTypes.cpp
            src/AnalysisTypes.h
        )
        target_link_libraries(TrackLensWorkerTests PRIVATE juce::juce_audio_formats juce::juce_core juce::juce_events)
        target_compile_definitions(TrackLensWorkerTests PRIVATE
            JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1
            TRACKLENS_DEV_WORKER=1 TRACKLENS_WORKER_SCRIPT="")
        juce_generate_juce_header(TrackLensWorkerTests)
        add_test(NAME TrackLensWorkerTests COMMAND TrackLensWorkerTests)
    endif()
endif()
