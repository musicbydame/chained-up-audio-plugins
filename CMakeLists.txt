cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(Umbra VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(UMBRA_BUILD_PLUGIN  "Build the JUCE plug-in (VST3/AU)" ON)
option(UMBRA_BUILD_TESTS   "Build the core tests" ON)
option(UMBRA_INSTALL_PLUGIN "Copy the plug-in to the user plug-in folders after building" ON)
option(CHAINEDUP_ENABLE_LICENSING "Enable offline license verification in plug-ins (Hub .cualic)" OFF)
add_compile_definitions(CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)

# Per-plugin versions (kept in sync with hub/catalog.json)
set(CHAINEDUP_VERSION_UMBRA     "2.0.0")
set(CHAINEDUP_VERSION_TRANZIT   "2.0.0")
set(CHAINEDUP_VERSION_FUZION    "2.0.0")
set(CHAINEDUP_VERSION_ECLIPZE   "2.0.0")
set(CHAINEDUP_VERSION_QUAZAR    "2.0.0")
set(CHAINEDUP_VERSION_IMPLOZION "2.0.0")
set(CHAINEDUP_VERSION_PRYZM     "2.0.0")
set(CHAINEDUP_VERSION_STARBURZT "2.0.0")
set(CHAINEDUP_VERSION_GYZE      "2.0.0")
set(CHAINEDUP_VERSION_GYZE_FX   "2.0.0")

# ---------------------------------------------------------------- core (no JUCE)
set(UMBRA_CORE_SOURCES core/Fft.cpp core/Suppressor.cpp core/DynamicEq.cpp)

function(umbra_core_library name)
  add_library(${name} STATIC ${UMBRA_CORE_SOURCES})
  target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
  set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_definitions(${name} PUBLIC _USE_MATH_DEFINES)
  endif()
  if(APPLE)
    target_link_libraries(${name} PUBLIC "-framework Accelerate")
  endif()
endfunction()

umbra_core_library(umbra_core)

# ---------------------------------------------------------------- tests and tools
if(UMBRA_BUILD_TESTS)
  enable_testing()
  set(UMBRA_TEST_SOURCES tests/main.cpp tests/test_fft.cpp tests/test_suppressor.cpp tests/test_dynamic_eq.cpp)
  find_program(UMBRA_JSC jsc PATHS
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers)

  function(umbra_test_exe name core)
    add_executable(${name} ${UMBRA_TEST_SOURCES})
    target_link_libraries(${name} PRIVATE ${core})
    target_compile_definitions(${name} PRIVATE UMBRA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(UMBRA_JSC)
      target_compile_definitions(${name} PRIVATE UMBRA_JSC="${UMBRA_JSC}")
    endif()
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  umbra_test_exe(umbra_tests umbra_core)
  if(APPLE)
    # Also test the portable FFT backend that Windows builds use.
    umbra_core_library(umbra_core_portable)
    target_compile_definitions(umbra_core_portable PUBLIC UMBRA_FFT_PORTABLE=1)
    umbra_test_exe(umbra_tests_portable umbra_core_portable)
  endif()

  add_executable(umbra-render tools/umbra-render.cpp)
  target_link_libraries(umbra-render PRIVATE umbra_core)
endif()

# ---------------------------------------------------------------- TRANZIT core + tests
add_library(tranzit_core STATIC tranzit/core/Ducker.cpp tranzit/core/CurveShape.cpp)
target_include_directories(tranzit_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tranzit/core)
set_target_properties(tranzit_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(tranzit_core PUBLIC _USE_MATH_DEFINES)
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(tranzit_tests tests/main.cpp tranzit/tests/test_ducker.cpp)
  target_include_directories(tranzit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(tranzit_tests PRIVATE tranzit_core)
  add_test(NAME tranzit_tests COMMAND tranzit_tests)
endif()

# ---------------------------------------------------------------- FUZION core + tests
add_library(fuzion_core STATIC fuzion/core/FuzionEngine.cpp)
target_include_directories(fuzion_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/fuzion/core)
set_target_properties(fuzion_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(fuzion_core PUBLIC _USE_MATH_DEFINES)
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(fuzion_tests tests/main.cpp fuzion/tests/test_fuzion.cpp)
  target_include_directories(fuzion_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(fuzion_tests PRIVATE fuzion_core)
  add_test(NAME fuzion_tests COMMAND fuzion_tests)
endif()

# ---------------------------------------------------------------- ECLIPZE core + tests
add_library(eclipze_core STATIC eclipze/core/Loudness.cpp eclipze/core/DeMaster.cpp eclipze/core/RefPlayer.cpp)
target_include_directories(eclipze_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/eclipze/core)
set_target_properties(eclipze_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(eclipze_core PUBLIC _USE_MATH_DEFINES)
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(eclipze_tests tests/main.cpp eclipze/tests/test_eclipze.cpp)
  target_include_directories(eclipze_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(eclipze_tests PRIVATE eclipze_core)
  add_test(NAME eclipze_tests COMMAND eclipze_tests)
endif()

# ---------------------------------------------------------------- QUAZAR core + tests
add_library(quazar_core STATIC quazar/core/PitchTracker.cpp quazar/core/QuazarEngine.cpp quazar/core/BassFit.cpp core/Fft.cpp)
target_include_directories(quazar_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/quazar/core ${CMAKE_CURRENT_SOURCE_DIR}/core)
set_target_properties(quazar_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(quazar_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(quazar_core PUBLIC "-framework Accelerate")
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(quazar_tests tests/main.cpp quazar/tests/test_quazar.cpp quazar/tests/test_fit.cpp)
  target_include_directories(quazar_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(quazar_tests PRIVATE quazar_core)
  add_test(NAME quazar_tests COMMAND quazar_tests)
endif()

# ---------------------------------------------------------------- IMPLOZION core + tests
add_library(implozion_core STATIC implozion/core/RiserRender.cpp implozion/core/ImplozionEngine.cpp core/Fft.cpp)
target_include_directories(implozion_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/implozion/core ${CMAKE_CURRENT_SOURCE_DIR}/core)
set_target_properties(implozion_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(implozion_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_definitions(implozion_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(implozion_core PUBLIC "-framework Accelerate")
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(implozion_tests tests/main.cpp implozion/tests/test_implozion.cpp)
  target_include_directories(implozion_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(implozion_tests PRIVATE implozion_core)
  add_test(NAME implozion_tests COMMAND implozion_tests)
endif()

# ---------------------------------------------------------------- PRYZM core + tests
add_library(pryzm_core STATIC pryzm/core/Theory.cpp pryzm/core/Analyzer.cpp pryzm/core/Generator.cpp pryzm/core/Player.cpp pryzm/core/Fit.cpp core/Fft.cpp)
target_include_directories(pryzm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/pryzm/core ${CMAKE_CURRENT_SOURCE_DIR}/core)
set_target_properties(pryzm_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(pryzm_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(pryzm_core PUBLIC "-framework Accelerate")
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(pryzm_tests tests/main.cpp pryzm/tests/test_pryzm.cpp)
  target_include_directories(pryzm_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(pryzm_tests PRIVATE pryzm_core)
  add_test(NAME pryzm_tests COMMAND pryzm_tests)
  add_executable(pryzm-cli pryzm/tools/pryzm-cli.cpp)
  target_link_libraries(pryzm-cli PRIVATE pryzm_core)
endif()

# ---------------------------------------------------------------- STARBURZT core + tests
add_library(starburzt_core STATIC starburzt/core/TransientEngine.cpp core/Fft.cpp)
target_include_directories(starburzt_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/starburzt/core ${CMAKE_CURRENT_SOURCE_DIR}/core)
set_target_properties(starburzt_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(starburzt_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(starburzt_core PUBLIC "-framework Accelerate")
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(starburzt_tests tests/main.cpp starburzt/tests/test_starburzt.cpp)
  target_include_directories(starburzt_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(starburzt_tests PRIVATE starburzt_core)
  add_test(NAME starburzt_tests COMMAND starburzt_tests)
endif()

# ---------------------------------------------------------------- GYZE core + tests + CLI (no JUCE)
add_library(gyze_core STATIC
  gyze/core/BassTheory.cpp
  gyze/core/Generator.cpp
  gyze/core/BassSynth.cpp
  gyze/core/MidiStream.cpp)
target_include_directories(gyze_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/gyze/core)
set_target_properties(gyze_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(gyze_core PUBLIC _USE_MATH_DEFINES)
endif()
if(UMBRA_BUILD_TESTS)
  add_executable(gyze_tests tests/main.cpp gyze/tests/test_gyze.cpp)
  target_include_directories(gyze_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(gyze_tests PRIVATE gyze_core)
  add_test(NAME gyze_tests COMMAND gyze_tests)

  add_executable(gyze-cli gyze/tools/gyze-cli.cpp)
  target_link_libraries(gyze-cli PRIVATE gyze_core)
endif()

# ---------------------------------------------------------------- plug-in
if(UMBRA_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)

  set(UMBRA_FORMATS VST3)
  if(APPLE)
    list(APPEND UMBRA_FORMATS AU)
  endif()

  juce_add_plugin(Umbra
    VERSION ${CHAINEDUP_VERSION_UMBRA}
    PRODUCT_NAME "UMBRA"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/umbra.png"
    BUNDLE_ID "com.chainedupaudio.umbra"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Umbr
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})

  target_sources(Umbra PRIVATE
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp
    plugin/SpectrumDisplay.cpp
    shared/ChainedUpTheme.cpp
    shared/ChainedUpPresets.cpp)
  target_include_directories(Umbra PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)

  target_compile_definitions(Umbra PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)

  target_link_libraries(Umbra
    PRIVATE
      umbra_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # Renders the editor to a PNG after running audio through the processor (UI checks, docs).
  juce_add_console_app(UmbraSnapshot PRODUCT_NAME "umbra-snapshot")
  target_sources(UmbraSnapshot PRIVATE
    tools/umbra-snapshot.cpp
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp
    plugin/SpectrumDisplay.cpp
    shared/ChainedUpTheme.cpp
    shared/ChainedUpPresets.cpp)
  target_include_directories(UmbraSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(UmbraSnapshot PRIVATE
    JucePlugin_Name="UMBRA"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  target_link_libraries(UmbraSnapshot PRIVATE
    umbra_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- TRANZIT plug-in
  juce_add_plugin(Tranzit
    VERSION ${CHAINEDUP_VERSION_TRANZIT}
    PRODUCT_NAME "TRANZIT"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/tranzit.png"
    BUNDLE_ID "com.chainedupaudio.tranzit"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Tzit
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(TRANZIT_UI_SOURCES tranzit/plugin/TranzitProcessor.cpp tranzit/plugin/TranzitEditor.cpp shared/ChainedUpTheme.cpp)
  target_sources(Tranzit PRIVATE ${TRANZIT_UI_SOURCES})
  target_include_directories(Tranzit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Tranzit PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Tranzit
    PRIVATE
      tranzit_core
      juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(TranzitSnapshot PRODUCT_NAME "tranzit-snapshot")
  target_sources(TranzitSnapshot PRIVATE tranzit/tools/tranzit-snapshot.cpp ${TRANZIT_UI_SOURCES})
  target_include_directories(TranzitSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(TranzitSnapshot PRIVATE
    JucePlugin_Name="TRANZIT"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  target_link_libraries(TranzitSnapshot PRIVATE
    tranzit_core
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- FUZION plug-in
  juce_add_plugin(Fuzion
    VERSION ${CHAINEDUP_VERSION_FUZION}
    PRODUCT_NAME "FUZION"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/fuzion.png"
    BUNDLE_ID "com.chainedupaudio.fuzion"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Fzon
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(FUZION_UI_SOURCES fuzion/plugin/FuzionProcessor.cpp fuzion/plugin/FuzionEditor.cpp shared/ChainedUpTheme.cpp shared/ChainedUpPresets.cpp)
  target_sources(Fuzion PRIVATE ${FUZION_UI_SOURCES})
  target_include_directories(Fuzion PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Fuzion PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Fuzion
    PRIVATE
      fuzion_core
      juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(FuzionSnapshot PRODUCT_NAME "fuzion-snapshot")
  target_sources(FuzionSnapshot PRIVATE fuzion/tools/fuzion-snapshot.cpp ${FUZION_UI_SOURCES})
  target_include_directories(FuzionSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(FuzionSnapshot PRIVATE JucePlugin_Name="FUZION" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(FuzionSnapshot PRIVATE
    fuzion_core
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- ECLIPZE plug-in
  juce_add_plugin(Eclipze
    VERSION ${CHAINEDUP_VERSION_ECLIPZE}
    PRODUCT_NAME "ECLIPZE"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/eclipze.png"
    BUNDLE_ID "com.chainedupaudio.eclipze"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Eclz
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(ECLIPZE_UI_SOURCES eclipze/plugin/EclipzeProcessor.cpp eclipze/plugin/EclipzeEditor.cpp shared/ChainedUpTheme.cpp)
  set(ECLIPZE_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
  target_sources(Eclipze PRIVATE ${ECLIPZE_UI_SOURCES})
  target_include_directories(Eclipze PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Eclipze PUBLIC ${ECLIPZE_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Eclipze
    PRIVATE
      eclipze_core
      juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(EclipzeSnapshot PRODUCT_NAME "eclipze-snapshot")
  target_sources(EclipzeSnapshot PRIVATE eclipze/tools/eclipze-snapshot.cpp ${ECLIPZE_UI_SOURCES})
  target_include_directories(EclipzeSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(EclipzeSnapshot PRIVATE ${ECLIPZE_DEFS} JucePlugin_Name="ECLIPZE" JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(EclipzeSnapshot PRIVATE
    eclipze_core
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- QUAZAR plug-in
  juce_add_plugin(Quazar
    VERSION ${CHAINEDUP_VERSION_QUAZAR}
    PRODUCT_NAME "QUAZAR"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/quazar.png"
    BUNDLE_ID "com.chainedupaudio.quazar"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Qzar
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(QUAZAR_UI_SOURCES quazar/plugin/QuazarProcessor.cpp quazar/plugin/QuazarEditor.cpp shared/ChainedUpTheme.cpp)
  target_sources(Quazar PRIVATE ${QUAZAR_UI_SOURCES})
  target_include_directories(Quazar PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  # QUAZAR reads MIDI notes only: no hidden MIDI CC parameters (JUCE adds ~2,000 by default, and
  # automating many at once could grow the MIDI buffer on the audio thread)
  target_compile_definitions(Quazar PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  target_link_libraries(Quazar
    PRIVATE
      quazar_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(QuazarSnapshot PRODUCT_NAME "quazar-snapshot")
  target_sources(QuazarSnapshot PRIVATE quazar/tools/quazar-snapshot.cpp ${QUAZAR_UI_SOURCES})
  target_include_directories(QuazarSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(QuazarSnapshot PRIVATE JucePlugin_Name="QUAZAR" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(QuazarSnapshot PRIVATE
    quazar_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- IMPLOZION plug-in
  juce_add_plugin(Implozion
    VERSION ${CHAINEDUP_VERSION_IMPLOZION}
    PRODUCT_NAME "IMPLOZION"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/implozion.png"
    BUNDLE_ID "com.chainedupaudio.implozion"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Iplz
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(IMPLOZION_UI_SOURCES implozion/plugin/ImplozionProcessor.cpp implozion/plugin/ImplozionEditor.cpp shared/ChainedUpTheme.cpp shared/ChainedUpPresets.cpp)
  # MP3 for dropped samples; no hidden MIDI CC parameters (it only reads notes)
  set(IMPLOZION_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  target_sources(Implozion PRIVATE ${IMPLOZION_UI_SOURCES})
  target_include_directories(Implozion PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Implozion PUBLIC ${IMPLOZION_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Implozion
    PRIVATE
      implozion_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(ImplozionSnapshot PRODUCT_NAME "implozion-snapshot")
  target_sources(ImplozionSnapshot PRIVATE implozion/tools/implozion-snapshot.cpp ${IMPLOZION_UI_SOURCES})
  target_include_directories(ImplozionSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(ImplozionSnapshot PRIVATE ${IMPLOZION_DEFS} JucePlugin_Name="IMPLOZION" JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(ImplozionSnapshot PRIVATE
    implozion_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
  # ---------------------------------------------------------------- PRYZM plug-in
  juce_add_plugin(Pryzm
    VERSION ${CHAINEDUP_VERSION_PRYZM}
    PRODUCT_NAME "PRYZM"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/pryzm.png"
    BUNDLE_ID "com.chainedupaudio.pryzm"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Pryz
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(PRYZM_UI_SOURCES pryzm/plugin/PryzmProcessor.cpp pryzm/plugin/PryzmEditor.cpp shared/ChainedUpTheme.cpp shared/ChainedUpPresets.cpp)
  # MP3 for dropped vocals; no hidden MIDI CC parameters (it takes no MIDI)
  set(PRYZM_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  target_sources(Pryzm PRIVATE ${PRYZM_UI_SOURCES})
  target_include_directories(Pryzm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Pryzm PUBLIC ${PRYZM_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Pryzm
    PRIVATE
      pryzm_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(PryzmSnapshot PRODUCT_NAME "pryzm-snapshot")
  target_sources(PryzmSnapshot PRIVATE pryzm/tools/pryzm-snapshot.cpp ${PRYZM_UI_SOURCES})
  target_include_directories(PryzmSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(PryzmSnapshot PRIVATE ${PRYZM_DEFS} JucePlugin_Name="PRYZM" JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(PryzmSnapshot PRIVATE
    pryzm_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  # ---------------------------------------------------------------- STARBURZT plug-in
  juce_add_plugin(Starburzt
    VERSION ${CHAINEDUP_VERSION_STARBURZT}
    PRODUCT_NAME "STARBURZT"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/starburzt.png"
    BUNDLE_ID "com.chainedupaudio.starburzt"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Sbzt
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  set(STARBURZT_UI_SOURCES starburzt/plugin/StarburztProcessor.cpp starburzt/plugin/StarburztEditor.cpp starburzt/plugin/StarburztDisplay.cpp
      shared/ChainedUpTheme.cpp shared/ChainedUpPresets.cpp)
  target_sources(Starburzt PRIVATE ${STARBURZT_UI_SOURCES})
  target_include_directories(Starburzt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Starburzt PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Starburzt
    PRIVATE
      starburzt_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(StarburztSnapshot PRODUCT_NAME "starburzt-snapshot")
  target_sources(StarburztSnapshot PRIVATE starburzt/tools/starburzt-snapshot.cpp ${STARBURZT_UI_SOURCES})
  target_include_directories(StarburztSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(StarburztSnapshot PRIVATE JucePlugin_Name="STARBURZT" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(StarburztSnapshot PRIVATE
    starburzt_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  # ---------------------------------------------------------------- GYZE Main Instrument (VST3 + AU aumu)
  set(GYZE_UI_SOURCES
    gyze/plugin/GyzeFavorites.cpp
    gyze/plugin/GyzeProcessor.cpp
    gyze/plugin/GyzeEditor.cpp
    shared/ChainedUpTheme.cpp
    shared/ChainedUpPresets.cpp)
  set(GYZE_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)

  juce_add_plugin(Gyze
    VERSION ${CHAINEDUP_VERSION_GYZE}
    PRODUCT_NAME "GYZE"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/gyze.png"
    BUNDLE_ID "com.chainedupaudio.gyze"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Gyze
    FORMATS ${UMBRA_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  target_sources(Gyze PRIVATE ${GYZE_UI_SOURCES})
  target_include_directories(Gyze PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gyze/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(Gyze PUBLIC ${GYZE_COMMON_DEFS} GYZE_IS_FX=0 GYZE_IS_AU_MIDIFX=0)
  target_link_libraries(Gyze
    PRIVATE
      gyze_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # ---------------------------------------------------------------- GYZE FX VST3 (Ableton Live / FL / Bitwig / Cubase / Reaper)
  # Ableton Live requires VST3 MIDI generators to declare IS_SYNTH TRUE, IS_MIDI_EFFECT FALSE,
  # and expose a dummy silent stereo output bus so it loads on a MIDI track and appears in Track MIDI From.
  juce_add_plugin(GyzeFxVst3
    VERSION ${CHAINEDUP_VERSION_GYZE_FX}
    PRODUCT_NAME "GYZE FX"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/gyze.png"
    BUNDLE_ID "com.chainedupaudio.gyze.fx.vst3"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Gyzx
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Tools
    COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
  target_sources(GyzeFxVst3 PRIVATE ${GYZE_UI_SOURCES})
  target_include_directories(GyzeFxVst3 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gyze/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(GyzeFxVst3 PUBLIC ${GYZE_COMMON_DEFS} GYZE_IS_FX=1 GYZE_IS_AU_MIDIFX=0)
  target_link_libraries(GyzeFxVst3
    PRIVATE
      gyze_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # ---------------------------------------------------------------- GYZE FX AU (Logic Pro / MainStage MIDI FX aumi)
  if(APPLE)
    juce_add_plugin(GyzeFxAu
      VERSION ${CHAINEDUP_VERSION_GYZE_FX}
      PRODUCT_NAME "GYZE FX"
      COMPANY_NAME "Chained Up Audio"
      ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/gyze.png"
      BUNDLE_ID "com.chainedupaudio.gyze.fx.au"
      PLUGIN_MANUFACTURER_CODE Chup
      PLUGIN_CODE Gyzm
      FORMATS AU
      IS_SYNTH FALSE
      NEEDS_MIDI_INPUT TRUE
      NEEDS_MIDI_OUTPUT TRUE
      IS_MIDI_EFFECT TRUE
      EDITOR_WANTS_KEYBOARD_FOCUS FALSE
      AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
      COPY_PLUGIN_AFTER_BUILD ${UMBRA_INSTALL_PLUGIN})
    target_sources(GyzeFxAu PRIVATE ${GYZE_UI_SOURCES})
    target_include_directories(GyzeFxAu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gyze/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_compile_definitions(GyzeFxAu PUBLIC ${GYZE_COMMON_DEFS} GYZE_IS_FX=1 GYZE_IS_AU_MIDIFX=1)
    target_link_libraries(GyzeFxAu
      PRIVATE
        gyze_core
        juce::juce_audio_utils
      PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
  endif()

  # ---------------------------------------------------------------- GYZE Snapshot / Audit Tool
  juce_add_console_app(GyzeSnapshot PRODUCT_NAME "gyze-snapshot")
  target_sources(GyzeSnapshot PRIVATE gyze/tools/gyze-snapshot.cpp ${GYZE_UI_SOURCES})
  target_include_directories(GyzeSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gyze/plugin ${CMAKE_CURRENT_SOURCE_DIR}/shared)
  target_compile_definitions(GyzeSnapshot PRIVATE
    ${GYZE_COMMON_DEFS}
    JucePlugin_Name="GYZE"
    GYZE_IS_FX=0
    GYZE_IS_AU_MIDIFX=0
    GYZE_SNAPSHOT_BUILD=1
    JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(GyzeSnapshot PRIVATE
    gyze_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
endif()


