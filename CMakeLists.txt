cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(ChainedUpAudioPlugins VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(CHAINEDUP_BUILD_PLUGINS   "Build the JUCE plug-ins (VST3/AU)" ON)
option(CHAINEDUP_BUILD_TESTS     "Build the core tests and CLI tools" ON)
option(CHAINEDUP_INSTALL_PLUGINS "Copy plug-ins to the user plug-in folders after building" ON)
option(CHAINEDUP_ENABLE_LICENSING "Enable offline license verification in plug-ins (Hub .cualic)" OFF)

# Legacy option aliases from when the repo was UMBRA-only.
if(DEFINED UMBRA_BUILD_PLUGIN)
  set(CHAINEDUP_BUILD_PLUGINS ${UMBRA_BUILD_PLUGIN})
endif()
if(DEFINED UMBRA_BUILD_TESTS)
  set(CHAINEDUP_BUILD_TESTS ${UMBRA_BUILD_TESTS})
endif()
if(DEFINED UMBRA_INSTALL_PLUGIN)
  set(CHAINEDUP_INSTALL_PLUGINS ${UMBRA_INSTALL_PLUGIN})
endif()

add_compile_definitions(CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)

# Per-plugin versions (kept in sync with hub/catalog.json)
set(CHAINEDUP_VERSION_UMBRA     "3.0.0")
set(CHAINEDUP_VERSION_TRANZIT   "3.0.0")
set(CHAINEDUP_VERSION_FUZION    "3.0.0")
set(CHAINEDUP_VERSION_ECLIPZE   "3.0.0")
set(CHAINEDUP_VERSION_QUAZAR    "3.0.0")
set(CHAINEDUP_VERSION_IMPLOZION "3.0.0")
set(CHAINEDUP_VERSION_PRYZM     "3.0.0")
set(CHAINEDUP_VERSION_STARBURZT "3.0.0")
set(CHAINEDUP_VERSION_SEIZMIC      "3.0.0")
set(CHAINEDUP_VERSION_SEIZMIC_FX   "3.0.0")
set(CHAINEDUP_VERSION_CHRONOZ      "3.0.0")
set(CHAINEDUP_VERSION_VAULTZ       "3.0.0")

set(CHAINEDUP_SHARED_DIR      "${CMAKE_CURRENT_SOURCE_DIR}/shared")
set(CHAINEDUP_SHARED_DSP_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/shared/dsp")
set(CHAINEDUP_SHARED_TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared/testing")

# ---------------------------------------------------------------- UMBRA core + tests + CLI
set(UMBRA_CORE_SOURCES
  shared/dsp/Fft.cpp
  plugins/umbra/core/Suppressor.cpp)

function(umbra_core_library name)
  add_library(${name} STATIC ${UMBRA_CORE_SOURCES})
  target_include_directories(${name} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/umbra/core
    ${CHAINEDUP_SHARED_DSP_DIR})
  set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_definitions(${name} PUBLIC _USE_MATH_DEFINES)
  endif()
  if(APPLE)
    target_link_libraries(${name} PUBLIC "-framework Accelerate")
  endif()
endfunction()

umbra_core_library(umbra_core)

if(CHAINEDUP_BUILD_TESTS)
  enable_testing()
  set(UMBRA_TEST_SOURCES
    shared/testing/main.cpp
    plugins/umbra/tests/test_fft.cpp
    plugins/umbra/tests/test_suppressor.cpp)
  find_program(UMBRA_JSC jsc PATHS
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers)

  function(umbra_test_exe name core)
    add_executable(${name} ${UMBRA_TEST_SOURCES})
    target_include_directories(${name} PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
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

  add_executable(umbra-render plugins/umbra/tools/umbra-render.cpp)
  target_link_libraries(umbra-render PRIVATE umbra_core)
endif()

# ---------------------------------------------------------------- TRANZIT core + tests
add_library(tranzit_core STATIC
  plugins/tranzit/core/Ducker.cpp
  plugins/tranzit/core/CurveShape.cpp)
target_include_directories(tranzit_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/tranzit/core)
set_target_properties(tranzit_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(tranzit_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(tranzit_tests shared/testing/main.cpp plugins/tranzit/tests/test_ducker.cpp)
  target_include_directories(tranzit_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(tranzit_tests PRIVATE tranzit_core)
  add_test(NAME tranzit_tests COMMAND tranzit_tests)
endif()

# ---------------------------------------------------------------- FUZION core + tests
add_library(fuzion_core STATIC plugins/fuzion/core/FuzionEngine.cpp)
target_include_directories(fuzion_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/fuzion/core ${CMAKE_CURRENT_SOURCE_DIR}/shared/dsp)
set_target_properties(fuzion_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(fuzion_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(fuzion_tests shared/testing/main.cpp plugins/fuzion/tests/test_fuzion.cpp)
  target_include_directories(fuzion_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(fuzion_tests PRIVATE fuzion_core)
  add_test(NAME fuzion_tests COMMAND fuzion_tests)
endif()

# ---------------------------------------------------------------- ECLIPZE core + tests
add_library(eclipze_core STATIC
  plugins/eclipze/core/Loudness.cpp
  plugins/eclipze/core/DeMaster.cpp
  plugins/eclipze/core/RefPlayer.cpp)
target_include_directories(eclipze_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/eclipze/core)
set_target_properties(eclipze_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(eclipze_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(eclipze_tests shared/testing/main.cpp plugins/eclipze/tests/test_eclipze.cpp)
  target_include_directories(eclipze_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(eclipze_tests PRIVATE eclipze_core)
  add_test(NAME eclipze_tests COMMAND eclipze_tests)
endif()

# ---------------------------------------------------------------- QUAZAR core + tests
add_library(quazar_core STATIC
  plugins/quazar/core/PitchTracker.cpp
  plugins/quazar/core/QuazarEngine.cpp
  plugins/quazar/core/BassFit.cpp
  shared/dsp/Fft.cpp)
target_include_directories(quazar_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/quazar/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(quazar_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(quazar_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(quazar_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(quazar_tests
    shared/testing/main.cpp
    plugins/quazar/tests/test_quazar.cpp
    plugins/quazar/tests/test_fit.cpp)
  target_include_directories(quazar_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(quazar_tests PRIVATE quazar_core)
  add_test(NAME quazar_tests COMMAND quazar_tests)
endif()

# ---------------------------------------------------------------- IMPLOZION core + tests
add_library(implozion_core STATIC
  plugins/implozion/core/RiserRender.cpp
  plugins/implozion/core/ImplozionEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(implozion_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/implozion/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(implozion_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(implozion_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_definitions(implozion_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(implozion_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(implozion_tests shared/testing/main.cpp plugins/implozion/tests/test_implozion.cpp)
  target_include_directories(implozion_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(implozion_tests PRIVATE implozion_core)
  add_test(NAME implozion_tests COMMAND implozion_tests)
endif()

# ---------------------------------------------------------------- PRYZM core + tests + CLI
add_library(pryzm_core STATIC
  plugins/pryzm/core/Theory.cpp
  plugins/pryzm/core/Analyzer.cpp
  plugins/pryzm/core/Generator.cpp
  plugins/pryzm/core/Player.cpp
  plugins/pryzm/core/Fit.cpp
  shared/dsp/Fft.cpp)
target_include_directories(pryzm_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/pryzm/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(pryzm_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(pryzm_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(pryzm_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(pryzm_tests shared/testing/main.cpp plugins/pryzm/tests/test_pryzm.cpp)
  target_include_directories(pryzm_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(pryzm_tests PRIVATE pryzm_core)
  add_test(NAME pryzm_tests COMMAND pryzm_tests)
  add_executable(pryzm-cli plugins/pryzm/tools/pryzm-cli.cpp)
  target_link_libraries(pryzm-cli PRIVATE pryzm_core)
endif()

# ---------------------------------------------------------------- STARBURZT core + tests
add_library(starburzt_core STATIC
  plugins/starburzt/core/TransientEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(starburzt_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/starburzt/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(starburzt_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(starburzt_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(starburzt_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(starburzt_tests shared/testing/main.cpp plugins/starburzt/tests/test_starburzt.cpp)
  target_include_directories(starburzt_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(starburzt_tests PRIVATE starburzt_core)
  add_test(NAME starburzt_tests COMMAND starburzt_tests)
endif()

# ---------------------------------------------------------------- SEIZMIC core + tests + CLI (no JUCE)
add_library(seizmic_core STATIC
  plugins/seizmic/core/BassTheory.cpp
  plugins/seizmic/core/Generator.cpp
  plugins/seizmic/core/BassSynth.cpp
  plugins/seizmic/core/MidiStream.cpp)
target_include_directories(seizmic_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/seizmic/core)
set_target_properties(seizmic_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(seizmic_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(seizmic_tests shared/testing/main.cpp plugins/seizmic/tests/test_seizmic.cpp)
  target_include_directories(seizmic_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(seizmic_tests PRIVATE seizmic_core)
  add_test(NAME seizmic_tests COMMAND seizmic_tests)

  add_executable(seizmic-cli plugins/seizmic/tools/seizmic-cli.cpp)
  target_link_libraries(seizmic-cli PRIVATE seizmic_core)
endif()

# ---------------------------------------------------------------- CHRONOZ core + tests (no JUCE)
add_library(chronoz_core STATIC
  plugins/chronoz/core/VocalAnalyzer.cpp
  plugins/chronoz/core/VocalStretcher.cpp
  plugins/chronoz/core/ChronozEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(chronoz_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/chronoz/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(chronoz_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(chronoz_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(chronoz_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(chronoz_tests shared/testing/main.cpp plugins/chronoz/tests/test_chronoz.cpp)
  target_include_directories(chronoz_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(chronoz_tests PRIVATE chronoz_core)
  add_test(NAME chronoz_tests COMMAND chronoz_tests)
endif()

# ---------------------------------------------------------------- VAULTZ core + tests (no JUCE)
add_library(vaultz_core STATIC
  plugins/vaultz/core/AudioHeaderProbe.cpp
  plugins/vaultz/core/SampleClassifier.cpp
  plugins/vaultz/core/LibraryIndex.cpp
  plugins/vaultz/core/LibraryScanner.cpp
  plugins/vaultz/core/LibraryExporter.cpp
  plugins/vaultz/core/AuditionEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(vaultz_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/vaultz/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(vaultz_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(vaultz_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_definitions(vaultz_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(vaultz_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(vaultz_tests shared/testing/main.cpp plugins/vaultz/tests/test_vaultz.cpp)
  target_include_directories(vaultz_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(vaultz_tests PRIVATE vaultz_core)
  add_test(NAME vaultz_tests COMMAND vaultz_tests)
endif()

# ---------------------------------------------------------------- JUCE plug-ins
if(CHAINEDUP_BUILD_PLUGINS)
  set(CHAINEDUP_MAC_SOURCES "")
  if(APPLE)
    set(CHAINEDUP_MAC_SOURCES shared/ChainedUpWindowMac.mm) # host title bar blending
  endif()
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)

  # Ed25519 signature checks for licence files (shared/ChainedUpLicense.h). Monocypher is
  # dual-licensed CC0 / BSD-2; pinned by hash so a changed download fails the build.
  if(CHAINEDUP_ENABLE_LICENSING)
    FetchContent_Declare(monocypher
      URL https://monocypher.org/download/monocypher-4.0.2.tar.gz
      URL_HASH SHA256=38d07179738c0c90677dba3ceb7a7b8496bcfea758ba1a53e803fed30ae0879c)
    FetchContent_MakeAvailable(monocypher)
    add_library(cua_monocypher STATIC
      ${monocypher_SOURCE_DIR}/src/monocypher.c
      ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c)
    target_include_directories(cua_monocypher PUBLIC
      ${monocypher_SOURCE_DIR}/src ${monocypher_SOURCE_DIR}/src/optional)
    set_target_properties(cua_monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)
    link_libraries(cua_monocypher) # every plug-in and tool declared below includes the licence check
  endif()

  if(CHAINEDUP_ENABLE_LICENSING)
    # Prints what a plug-in decides about this Mac's licence and self-tests the signature check.
    juce_add_console_app(LicenceCheck PRODUCT_NAME "licence-check")
    target_sources(LicenceCheck PRIVATE tools/licence-check.cpp)
    target_include_directories(LicenceCheck PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_compile_definitions(LicenceCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(LicenceCheck PRIVATE juce::juce_gui_basics juce::juce_recommended_config_flags)
  endif()

  set(CHAINEDUP_FORMATS VST3)
  if(APPLE)
    list(APPEND CHAINEDUP_FORMATS AU)
  endif()

  # ---------------------------------------------------------------- Studio V6 (shared/ChainedUpV6)
  # IBM Plex (SIL OFL, assets/fonts/plex) and the header marks, embedded for every V6 editor
  juce_add_binary_data(cua_v6_data HEADER_NAME CuaV6Data.h NAMESPACE CuaV6Data SOURCES
    assets/fonts/plex/IBMPlexSans-Regular.ttf assets/fonts/plex/IBMPlexSans-Medium.ttf
    assets/fonts/plex/IBMPlexSans-SemiBold.ttf assets/fonts/plex/IBMPlexMono-Regular.ttf
    assets/fonts/plex/IBMPlexMono-Medium.ttf
    assets/icons/v6/umbra-96.png
    assets/icons/v6/chronoz-96.png assets/icons/v6/eclipze-96.png assets/icons/v6/fuzion-96.png
    assets/icons/v6/implozion-96.png assets/icons/v6/pryzm-96.png assets/icons/v6/quazar-96.png
    assets/icons/v6/seizmic-96.png assets/icons/v6/starburzt-96.png assets/icons/v6/tranzit-96.png
    assets/icons/v6/vaultz-96.png)
  set_target_properties(cua_v6_data PROPERTIES POSITION_INDEPENDENT_CODE ON)
  set(CHAINEDUP_V6_SOURCES shared/ChainedUpV6.cpp shared/ChainedUpPresets.cpp)

  # ---------------------------------------------------------------- UMBRA plug-in
  juce_add_plugin(Umbra
    VERSION ${CHAINEDUP_VERSION_UMBRA}
    PRODUCT_NAME "UMBRA"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/umbra.png"
    BUNDLE_ID "com.chainedupaudio.umbra"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Umbr
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})

  set(UMBRA_UI_SOURCES
    plugins/umbra/plugin/PluginProcessor.cpp
    plugins/umbra/plugin/PluginEditor.cpp
    plugins/umbra/plugin/SpectrumDisplay.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp ${CHAINEDUP_V6_SOURCES})
  target_sources(Umbra PRIVATE ${UMBRA_UI_SOURCES})
  target_include_directories(Umbra PRIVATE ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(Umbra PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)
  target_link_libraries(Umbra
    PRIVATE
      umbra_core
      cua_v6_data
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(UmbraSnapshot PRODUCT_NAME "umbra-snapshot")
  target_sources(UmbraSnapshot PRIVATE plugins/umbra/tools/umbra-snapshot.cpp ${UMBRA_UI_SOURCES})
  target_include_directories(UmbraSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(UmbraSnapshot PRIVATE
    JucePlugin_Name="UMBRA"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  target_link_libraries(UmbraSnapshot PRIVATE
    umbra_core
    cua_v6_data
    juce::juce_audio_utils
    juce::juce_opengl # CUA_OPENGL=1: GPU-rendering experiment in --fps; the plug-in itself does not use it
    juce::juce_recommended_config_flags)

  if(CHAINEDUP_BUILD_TESTS)
    # the real processor: old sessions and V6 defaults
    juce_add_console_app(UmbraStateTests PRODUCT_NAME "umbra_state_tests")
    target_sources(UmbraStateTests PRIVATE plugins/umbra/tests/test_state.cpp shared/testing/main.cpp ${UMBRA_UI_SOURCES})
    target_include_directories(UmbraStateTests PRIVATE ${CHAINEDUP_SHARED_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/shared/testing)
    target_compile_definitions(UmbraStateTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="UMBRA" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(UmbraStateTests PRIVATE umbra_core cua_v6_data juce::juce_audio_utils juce::juce_recommended_config_flags)
    add_test(NAME umbra_state_tests COMMAND UmbraStateTests)
  endif()

  # ---------------------------------------------------------------- TRANZIT plug-in
  juce_add_plugin(Tranzit
    VERSION ${CHAINEDUP_VERSION_TRANZIT}
    PRODUCT_NAME "TRANZIT"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/tranzit.png"
    BUNDLE_ID "com.chainedupaudio.tranzit"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Tzit
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(TRANZIT_UI_SOURCES
    plugins/tranzit/plugin/TranzitProcessor.cpp
    plugins/tranzit/plugin/TranzitEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES})
  target_sources(Tranzit PRIVATE ${TRANZIT_UI_SOURCES})
  target_include_directories(Tranzit PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(TranzitSnapshot PRIVATE plugins/tranzit/tools/tranzit-snapshot.cpp ${TRANZIT_UI_SOURCES})
  target_include_directories(TranzitSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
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
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(FUZION_UI_SOURCES
    plugins/fuzion/plugin/FuzionProcessor.cpp
    plugins/fuzion/plugin/FuzionEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  target_sources(Fuzion PRIVATE ${FUZION_UI_SOURCES})
  target_include_directories(Fuzion PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(FuzionSnapshot PRIVATE plugins/fuzion/tools/fuzion-snapshot.cpp ${FUZION_UI_SOURCES})
  target_include_directories(FuzionSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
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
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(ECLIPZE_UI_SOURCES
    plugins/eclipze/plugin/EclipzeProcessor.cpp
    plugins/eclipze/plugin/EclipzeEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES})
  set(ECLIPZE_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
  target_sources(Eclipze PRIVATE ${ECLIPZE_UI_SOURCES})
  target_include_directories(Eclipze PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(EclipzeSnapshot PRIVATE plugins/eclipze/tools/eclipze-snapshot.cpp ${ECLIPZE_UI_SOURCES})
  target_include_directories(EclipzeSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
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
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(QUAZAR_UI_SOURCES
    plugins/quazar/plugin/QuazarProcessor.cpp
    plugins/quazar/plugin/QuazarEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES})
  target_sources(Quazar PRIVATE ${QUAZAR_UI_SOURCES})
  target_include_directories(Quazar PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(QuazarSnapshot PRIVATE plugins/quazar/tools/quazar-snapshot.cpp ${QUAZAR_UI_SOURCES})
  target_include_directories(QuazarSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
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
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(IMPLOZION_UI_SOURCES
    plugins/implozion/plugin/ImplozionProcessor.cpp
    plugins/implozion/plugin/ImplozionEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  # MP3 for dropped samples; no hidden MIDI CC parameters (it only reads notes)
  set(IMPLOZION_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  target_sources(Implozion PRIVATE ${IMPLOZION_UI_SOURCES})
  target_include_directories(Implozion PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(ImplozionSnapshot PRIVATE plugins/implozion/tools/implozion-snapshot.cpp ${IMPLOZION_UI_SOURCES})
  target_include_directories(ImplozionSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(ImplozionSnapshot PRIVATE ${IMPLOZION_DEFS} JucePlugin_Name="IMPLOZION" JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(ImplozionSnapshot PRIVATE
    implozion_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  if(CHAINEDUP_BUILD_TESTS)
    add_test(NAME implozion_state COMMAND ImplozionSnapshot --test-state)
  endif()

  # ---------------------------------------------------------------- PRYZM plug-in
  juce_add_plugin(Pryzm
    VERSION ${CHAINEDUP_VERSION_PRYZM}
    PRODUCT_NAME "PRYZM"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/pryzm.png"
    BUNDLE_ID "com.chainedupaudio.pryzm"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Pryz
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(PRYZM_UI_SOURCES
    plugins/pryzm/plugin/PryzmProcessor.cpp
    plugins/pryzm/plugin/PryzmEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  # MP3 for dropped vocals; no hidden MIDI CC parameters (it takes no MIDI)
  set(PRYZM_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  target_sources(Pryzm PRIVATE ${PRYZM_UI_SOURCES})
  target_include_directories(Pryzm PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(PryzmSnapshot PRIVATE plugins/pryzm/tools/pryzm-snapshot.cpp ${PRYZM_UI_SOURCES})
  target_include_directories(PryzmSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(PryzmSnapshot PRIVATE ${PRYZM_DEFS} JucePlugin_Name="PRYZM" JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(PryzmSnapshot PRIVATE
    pryzm_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  if(CHAINEDUP_BUILD_TESTS)
    # the real processor: session restore
    juce_add_console_app(PryzmStateTests PRODUCT_NAME "pryzm_state_tests")
    target_sources(PryzmStateTests PRIVATE plugins/pryzm/tests/test_state.cpp shared/testing/main.cpp ${PRYZM_UI_SOURCES})
    target_include_directories(PryzmStateTests PRIVATE ${CHAINEDUP_SHARED_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/shared/testing)
    target_compile_definitions(PryzmStateTests PRIVATE ${PRYZM_DEFS} JucePlugin_Name="PRYZM" JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(PryzmStateTests PRIVATE pryzm_core juce::juce_audio_utils juce::juce_recommended_config_flags)
    add_test(NAME pryzm_state_tests COMMAND PryzmStateTests)
  endif()

  # ---------------------------------------------------------------- STARBURZT plug-in
  juce_add_plugin(Starburzt
    VERSION ${CHAINEDUP_VERSION_STARBURZT}
    PRODUCT_NAME "STARBURZT"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/starburzt.png"
    BUNDLE_ID "com.chainedupaudio.starburzt"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Sbzt
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(STARBURZT_UI_SOURCES
    plugins/starburzt/plugin/StarburztProcessor.cpp
    plugins/starburzt/plugin/StarburztEditor.cpp
    plugins/starburzt/plugin/StarburztDisplay.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  target_sources(Starburzt PRIVATE ${STARBURZT_UI_SOURCES})
  target_include_directories(Starburzt PRIVATE ${CHAINEDUP_SHARED_DIR})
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
  target_sources(StarburztSnapshot PRIVATE plugins/starburzt/tools/starburzt-snapshot.cpp ${STARBURZT_UI_SOURCES})
  target_include_directories(StarburztSnapshot PRIVATE ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(StarburztSnapshot PRIVATE JucePlugin_Name="STARBURZT" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(StarburztSnapshot PRIVATE
    starburzt_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  # ---------------------------------------------------------------- SEIZMIC Main Instrument (VST3 + AU aumu)
  set(SEIZMIC_UI_SOURCES
    plugins/seizmic/plugin/SeizmicFavorites.cpp
    plugins/seizmic/plugin/SeizmicProcessor.cpp
    plugins/seizmic/plugin/SeizmicEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  set(SEIZMIC_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)

  juce_add_plugin(Seizmic
    VERSION ${CHAINEDUP_VERSION_SEIZMIC}
    PRODUCT_NAME "SEIZMIC"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/seizmic.png"
    BUNDLE_ID "com.chainedupaudio.seizmic"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Szmc
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  target_sources(Seizmic PRIVATE ${SEIZMIC_UI_SOURCES})
  target_include_directories(Seizmic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/seizmic/plugin ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(Seizmic PUBLIC ${SEIZMIC_COMMON_DEFS} SEIZMIC_IS_FX=0 SEIZMIC_IS_AU_MIDIFX=0)
  target_link_libraries(Seizmic
    PRIVATE
      seizmic_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # ---------------------------------------------------------------- SEIZMIC FX VST3 (Ableton Live / FL / Bitwig / Cubase / Reaper)
  # Ableton Live requires VST3 MIDI generators to declare IS_SYNTH TRUE, IS_MIDI_EFFECT FALSE,
  # and expose a dummy silent stereo output bus so it loads on a MIDI track and appears in Track MIDI From.
  juce_add_plugin(SeizmicFxVst3
    VERSION ${CHAINEDUP_VERSION_SEIZMIC_FX}
    PRODUCT_NAME "SEIZMIC FX"
    COMPANY_NAME "Chained Up Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/seizmic.png"
    BUNDLE_ID "com.chainedupaudio.seizmic.fx.vst3"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Szmx
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Tools
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  target_sources(SeizmicFxVst3 PRIVATE ${SEIZMIC_UI_SOURCES})
  target_include_directories(SeizmicFxVst3 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/seizmic/plugin ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(SeizmicFxVst3 PUBLIC ${SEIZMIC_COMMON_DEFS} SEIZMIC_IS_FX=1 SEIZMIC_IS_AU_MIDIFX=0)
  target_link_libraries(SeizmicFxVst3
    PRIVATE
      seizmic_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # ---------------------------------------------------------------- SEIZMIC FX AU (Logic Pro / MainStage MIDI FX aumi)
  if(APPLE)
    juce_add_plugin(SeizmicFxAu
      VERSION ${CHAINEDUP_VERSION_SEIZMIC_FX}
      PRODUCT_NAME "SEIZMIC FX"
      COMPANY_NAME "Chained Up Audio"
      ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/seizmic.png"
      BUNDLE_ID "com.chainedupaudio.seizmic.fx.au"
      PLUGIN_MANUFACTURER_CODE Chup
      PLUGIN_CODE Szmm
      FORMATS AU
      IS_SYNTH FALSE
      NEEDS_MIDI_INPUT TRUE
      NEEDS_MIDI_OUTPUT TRUE
      IS_MIDI_EFFECT TRUE
      EDITOR_WANTS_KEYBOARD_FOCUS FALSE
      AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
      COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
    target_sources(SeizmicFxAu PRIVATE ${SEIZMIC_UI_SOURCES})
    target_include_directories(SeizmicFxAu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/seizmic/plugin ${CHAINEDUP_SHARED_DIR})
    target_compile_definitions(SeizmicFxAu PUBLIC ${SEIZMIC_COMMON_DEFS} SEIZMIC_IS_FX=1 SEIZMIC_IS_AU_MIDIFX=1)
    target_link_libraries(SeizmicFxAu
      PRIVATE
        seizmic_core
        juce::juce_audio_utils
      PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
  endif()

  # ---------------------------------------------------------------- SEIZMIC Snapshot / Audit Tool
  juce_add_console_app(SeizmicSnapshot PRODUCT_NAME "seizmic-snapshot")
  target_sources(SeizmicSnapshot PRIVATE plugins/seizmic/tools/seizmic-snapshot.cpp ${SEIZMIC_UI_SOURCES})
  target_include_directories(SeizmicSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/seizmic/plugin ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(SeizmicSnapshot PRIVATE
    ${SEIZMIC_COMMON_DEFS}
    JucePlugin_Name="SEIZMIC"
    SEIZMIC_IS_FX=0
    SEIZMIC_IS_AU_MIDIFX=0
    SEIZMIC_SNAPSHOT_BUILD=1
    JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(SeizmicSnapshot PRIVATE
    seizmic_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  if(CHAINEDUP_BUILD_TESTS)
    add_test(NAME seizmic_midi_timing COMMAND SeizmicSnapshot --test-midi-timing)
  endif()

  # ---------------------------------------------------------------- CHRONOZ plug-in (VST3 + AU)
  juce_add_plugin(Chronoz
    VERSION ${CHAINEDUP_VERSION_CHRONOZ}
    PRODUCT_NAME "CHRONOZ"
    COMPANY_NAME "Chained Up Audio"
    BUNDLE_ID "com.chainedupaudio.chronoz"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Crnz
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Pitch\ Shift
    AU_MAIN_TYPE kAudioUnitType_Effect
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/chronoz.png"
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(CHRONOZ_UI_SOURCES
    plugins/chronoz/plugin/ChronozProcessor.cpp
    plugins/chronoz/plugin/ChronozEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
    shared/ChainedUpPresets.cpp)
  target_sources(Chronoz PRIVATE ${CHRONOZ_UI_SOURCES})
  target_include_directories(Chronoz PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/chronoz/plugin
    ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(Chronoz PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)
  target_link_libraries(Chronoz
    PRIVATE
      chronoz_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(ChronozSnapshot PRODUCT_NAME "chronoz-snapshot")
  target_sources(ChronozSnapshot PRIVATE plugins/chronoz/tools/chronoz-snapshot.cpp ${CHRONOZ_UI_SOURCES})
  target_include_directories(ChronozSnapshot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/chronoz/plugin
    ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(ChronozSnapshot PRIVATE
    JucePlugin_Name="CHRONOZ"
    CHRONOZ_SNAPSHOT_BUILD=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  target_link_libraries(ChronozSnapshot PRIVATE
    chronoz_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  if(CHAINEDUP_BUILD_TESTS)
    # the real processor: session restore
    juce_add_console_app(ChronozStateTests PRODUCT_NAME "chronoz_state_tests")
    target_sources(ChronozStateTests PRIVATE plugins/chronoz/tests/test_state.cpp shared/testing/main.cpp ${CHRONOZ_UI_SOURCES})
    target_include_directories(ChronozStateTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugins/chronoz/plugin ${CHAINEDUP_SHARED_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/shared/testing)
    target_compile_definitions(ChronozStateTests PRIVATE JucePlugin_Name="CHRONOZ" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(ChronozStateTests PRIVATE chronoz_core juce::juce_audio_utils juce::juce_recommended_config_flags)
    add_test(NAME chronoz_state_tests COMMAND ChronozStateTests)
  endif()

  # ---------------------------------------------------------------- VAULTZ plug-in (VST3 + AU)
  juce_add_plugin(Vaultz
    VERSION ${CHAINEDUP_VERSION_VAULTZ}
    PRODUCT_NAME "VAULTZ"
    COMPANY_NAME "Chained Up Audio"
    BUNDLE_ID "com.chainedupaudio.vaultz"
    PLUGIN_MANUFACTURER_CODE Chup
    PLUGIN_CODE Vltz
    FORMATS ${CHAINEDUP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/vaultz.png"
    COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})
  set(VAULTZ_UI_SOURCES
    plugins/vaultz/plugin/VaultzProcessor.cpp
    plugins/vaultz/plugin/VaultzEditor.cpp
    shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES})
  set(VAULTZ_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_sources(Vaultz PRIVATE ${VAULTZ_UI_SOURCES})
  target_include_directories(Vaultz PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/vaultz/plugin
    ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(Vaultz PUBLIC
    ${VAULTZ_COMMON_DEFS}
    JUCE_VST3_CAN_REPLACE_VST2=0
    CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)
  target_link_libraries(Vaultz
    PRIVATE
      vaultz_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  juce_add_console_app(VaultzSnapshot PRODUCT_NAME "vaultz-snapshot")
  target_sources(VaultzSnapshot PRIVATE plugins/vaultz/tools/vaultz-snapshot.cpp ${VAULTZ_UI_SOURCES})
  target_include_directories(VaultzSnapshot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/vaultz/plugin
    ${CHAINEDUP_SHARED_DIR})
  target_compile_definitions(VaultzSnapshot PRIVATE
    ${VAULTZ_COMMON_DEFS}
    JucePlugin_Name="VAULTZ"
    VAULTZ_SNAPSHOT_BUILD=1
    JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(VaultzSnapshot PRIVATE
    vaultz_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

  # Studio V6 for every plug-in: the shared components, fonts and header marks
  foreach(t Tranzit TranzitSnapshot Fuzion FuzionSnapshot Eclipze EclipzeSnapshot Quazar QuazarSnapshot
            Implozion ImplozionSnapshot Pryzm PryzmSnapshot Starburzt StarburztSnapshot Seizmic SeizmicFxVst3
            SeizmicSnapshot Chronoz ChronozSnapshot Vaultz VaultzSnapshot)
    target_sources(${t} PRIVATE ${CHAINEDUP_V6_SOURCES})
    target_link_libraries(${t} PRIVATE cua_v6_data)
  endforeach()
  if(TARGET SeizmicFxAu)
    target_sources(SeizmicFxAu PRIVATE ${CHAINEDUP_V6_SOURCES})
    target_link_libraries(SeizmicFxAu PRIVATE cua_v6_data)
  endif()
  foreach(t ChronozStateTests PryzmStateTests) # test builds only
    if(TARGET ${t})
      target_sources(${t} PRIVATE ${CHAINEDUP_V6_SOURCES})
      target_link_libraries(${t} PRIVATE cua_v6_data)
    endif()
  endforeach()
endif()
