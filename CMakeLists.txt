cmake_minimum_required(VERSION 3.22)

# fjaru-eko-ko: a delay you place: dots on a map of the space around you echo when the traces reach them.
# The version: year month day + that day's count, from 1 (2612181 = 2026-12-18, the first).
# Shown small after the name; hosts get it as 26.1218.1. Bump it for every release.
set(FJARU_VERSION 2612181)
string(SUBSTRING ${FJARU_VERSION} 0 2 _yy)
string(SUBSTRING ${FJARU_VERSION} 2 4 _mmdd)
string(SUBSTRING ${FJARU_VERSION} 6 -1 _n)
project(EKO_KO VERSION ${_yy}.${_mmdd}.${_n} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FJARU_BUILD_TOOLS "Build the editor snapshot test" ON)

add_subdirectory(libs/JUCE EXCLUDE_FROM_ALL)

juce_add_plugin(EkoKo
    COMPANY_NAME "fjaru"
    PLUGIN_MANUFACTURER_CODE Fjru       # 4 chars, at least one upper-case (the same in every fjaru plugin)
    PLUGIN_CODE Fje1                    # 4 chars, exactly one upper-case: NEW for every plugin
    FORMATS VST3 Standalone
    PRODUCT_NAME "fjaru-eko-ko"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE               # so PLAY can show notes (on a MIDI track in fjarudaw)
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(EkoKo PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/Dots.cpp
    src/MapSurface.cpp
    src/FalloffView.cpp
    src/dsp/Engine.cpp
    src/dsp/Head.cpp)
target_include_directories(EkoKo PRIVATE src)

# The shared interface kit (a sibling folder, ../fjaru-ui).
set(FJARU_UI_DIR "${CMAKE_SOURCE_DIR}/../fjaru-ui" CACHE PATH "The fjaru-ui kit")
include(${FJARU_UI_DIR}/fjaru-ui.cmake)
fjaru_ui_add(EkoKo)

target_compile_definitions(EkoKo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(EkoKo
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Renders the editor to PNG and checks the gestures (no host, no window).
if(FJARU_BUILD_TOOLS)
    add_executable(fjaru_editor_snapshot tests/EditorSnapshot.cpp)
    target_include_directories(fjaru_editor_snapshot PRIVATE src $<TARGET_PROPERTY:EkoKo,INCLUDE_DIRECTORIES>)
    target_compile_definitions(fjaru_editor_snapshot PRIVATE $<TARGET_PROPERTY:EkoKo,COMPILE_DEFINITIONS>)
    target_compile_features(fjaru_editor_snapshot PRIVATE cxx_std_20)
    target_link_libraries(fjaru_editor_snapshot PRIVATE EkoKo)

    # The sound: echoes where the dots are, the extras, stop cut, CPU (exit code = failures).
    add_executable(eko_engine_test tests/EngineTest.cpp)
    target_include_directories(eko_engine_test PRIVATE src $<TARGET_PROPERTY:EkoKo,INCLUDE_DIRECTORIES>)
    target_compile_definitions(eko_engine_test PRIVATE $<TARGET_PROPERTY:EkoKo,COMPILE_DEFINITIONS>)
    target_compile_features(eko_engine_test PRIVATE cxx_std_20)
    target_link_libraries(eko_engine_test PRIVATE EkoKo)

    # The README's sound example (docs/eko-ko-example.mp3): eko_render_example <out.wav>.
    add_executable(eko_render_example tests/RenderExample.cpp)
    target_include_directories(eko_render_example PRIVATE src $<TARGET_PROPERTY:EkoKo,INCLUDE_DIRECTORIES>)
    target_compile_definitions(eko_render_example PRIVATE $<TARGET_PROPERTY:EkoKo,COMPILE_DEFINITIONS>)
    target_compile_features(eko_render_example PRIVATE cxx_std_20)
    target_link_libraries(eko_render_example PRIVATE EkoKo juce::juce_audio_formats)

endif()
