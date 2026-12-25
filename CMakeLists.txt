cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
# The Hub and every JUCE target ship together. Core builds need no Rust toolchain.
set(hub_manifest "${CMAKE_CURRENT_SOURCE_DIR}/hub/src-tauri/Cargo.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${hub_manifest}")
file(STRINGS "${hub_manifest}" version_line REGEX "^version *= *" LIMIT_COUNT 1)
if(NOT version_line MATCHES [[^version *= *"([0-9]+[.][0-9]+[.][0-9]+)"$]])
  message(FATAL_ERROR "Expected a numeric suite version in ${hub_manifest}")
endif()
# tools/publish-plugin.sh sets this to update a plug-in between Hub releases
set(CHAINEDUP_VERSION "${CMAKE_MATCH_1}")
if(CHAINEDUP_PLUGIN_VERSION)
  set(CHAINEDUP_VERSION "${CHAINEDUP_PLUGIN_VERSION}")
endif()
project(ChainedUpAudioPlugins VERSION ${CHAINEDUP_VERSION} LANGUAGES C CXX)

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

add_compile_definitions(CHAINEDUP_ENABLE_LICENSING=$<BOOL:${CHAINEDUP_ENABLE_LICENSING}>)

set(CHAINEDUP_SHARED_DIR      "${CMAKE_CURRENT_SOURCE_DIR}/shared")
set(CHAINEDUP_SHARED_DSP_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/shared/dsp")
set(CHAINEDUP_SHARED_TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared/testing")

# ---------------------------------------------------------------- Velvet core + tests + CLI
set(VELVET_CORE_SOURCES
  shared/dsp/Fft.cpp
  plugins/velvet/core/Suppressor.cpp)

function(velvet_core_library name)
  add_library(${name} STATIC ${VELVET_CORE_SOURCES})
  target_include_directories(${name} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/velvet/core
    ${CHAINEDUP_SHARED_DSP_DIR})
  set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_definitions(${name} PUBLIC _USE_MATH_DEFINES)
  endif()
  if(APPLE)
    target_link_libraries(${name} PUBLIC "-framework Accelerate")
  endif()
endfunction()

velvet_core_library(velvet_core)

if(CHAINEDUP_BUILD_TESTS)
  enable_testing()
  set(VELVET_TEST_SOURCES
    shared/testing/main.cpp
    plugins/velvet/tests/test_fft.cpp
    plugins/velvet/tests/test_suppressor.cpp)
  find_program(VELVET_JSC jsc PATHS
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers)

  function(velvet_test_exe name core)
    add_executable(${name} ${VELVET_TEST_SOURCES})
    target_include_directories(${name} PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
    target_link_libraries(${name} PRIVATE ${core})
    target_compile_definitions(${name} PRIVATE VELVET_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(VELVET_JSC)
      target_compile_definitions(${name} PRIVATE VELVET_JSC="${VELVET_JSC}")
    endif()
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  velvet_test_exe(velvet_tests velvet_core)
  if(APPLE)
    # Also test the portable FFT backend that Windows builds use.
    velvet_core_library(velvet_core_portable)
    target_compile_definitions(velvet_core_portable PUBLIC VELVET_FFT_PORTABLE=1)
    velvet_test_exe(velvet_tests_portable velvet_core_portable)
  endif()

  add_executable(velvet-render plugins/velvet/tools/velvet-render.cpp)
  target_link_libraries(velvet-render PRIVATE velvet_core)
endif()

# ---------------------------------------------------------------- Recoil core + tests
add_library(recoil_core STATIC
  plugins/recoil/core/Ducker.cpp
  plugins/recoil/core/CurveShape.cpp
  plugins/recoil/core/PhaseAlign.cpp)
target_include_directories(recoil_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/recoil/core)
set_target_properties(recoil_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(recoil_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(recoil_tests shared/testing/main.cpp plugins/recoil/tests/test_ducker.cpp)
  target_include_directories(recoil_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(recoil_tests PRIVATE recoil_core)
  add_test(NAME recoil_tests COMMAND recoil_tests)
endif()

# ---------------------------------------------------------------- Weld core + tests
add_library(weld_core STATIC plugins/weld/core/WeldEngine.cpp)
target_include_directories(weld_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/weld/core ${CMAKE_CURRENT_SOURCE_DIR}/shared/dsp)
set_target_properties(weld_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(weld_core PUBLIC _USE_MATH_DEFINES)
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(weld_tests shared/testing/main.cpp plugins/weld/tests/test_weld.cpp)
  target_include_directories(weld_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(weld_tests PRIVATE weld_core)
  add_test(NAME weld_tests COMMAND weld_tests)
endif()

# ---------------------------------------------------------------- Inhale core + tests
add_library(inhale_core STATIC
  plugins/inhale/core/RiserRender.cpp
  plugins/inhale/core/InhaleEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(inhale_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/inhale/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(inhale_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(inhale_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_definitions(inhale_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(inhale_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(inhale_tests shared/testing/main.cpp plugins/inhale/tests/test_inhale.cpp)
  target_include_directories(inhale_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(inhale_tests PRIVATE inhale_core)
  add_test(NAME inhale_tests COMMAND inhale_tests)
endif()

# ---------------------------------------------------------------- Bite core + tests
add_library(bite_core STATIC
  plugins/bite/core/TransientEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(bite_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/bite/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(bite_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(bite_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(bite_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(bite_tests shared/testing/main.cpp plugins/bite/tests/test_bite.cpp)
  target_include_directories(bite_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(bite_tests PRIVATE bite_core)
  add_test(NAME bite_tests COMMAND bite_tests)
endif()

# ---------------------------------------------------------------- Cadence core + tests (no JUCE)
add_library(cadence_core STATIC
  plugins/cadence/core/VocalAnalyzer.cpp
  plugins/cadence/core/VocalStretcher.cpp
  plugins/cadence/core/CadenceEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(cadence_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/cadence/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(cadence_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(cadence_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(cadence_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(cadence_tests shared/testing/main.cpp plugins/cadence/tests/test_cadence.cpp)
  target_include_directories(cadence_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(cadence_tests PRIVATE cadence_core)
  add_test(NAME cadence_tests COMMAND cadence_tests)
endif()

# ---------------------------------------------------------------- Stash core + tests (no JUCE)
add_library(stash_core STATIC
  plugins/stash/core/AudioHeaderProbe.cpp
  plugins/stash/core/SampleClassifier.cpp
  plugins/stash/core/LibraryIndex.cpp
  plugins/stash/core/LibraryScanner.cpp
  plugins/stash/core/LibraryExporter.cpp
  plugins/stash/core/AuditionEngine.cpp
  shared/dsp/Fft.cpp)
target_include_directories(stash_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/stash/core
  ${CHAINEDUP_SHARED_DSP_DIR})
set_target_properties(stash_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(stash_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_definitions(stash_core PUBLIC _USE_MATH_DEFINES)
endif()
if(APPLE)
  target_link_libraries(stash_core PUBLIC "-framework Accelerate")
endif()
if(CHAINEDUP_BUILD_TESTS)
  add_executable(stash_tests shared/testing/main.cpp plugins/stash/tests/test_stash.cpp)
  target_include_directories(stash_tests PRIVATE ${CHAINEDUP_SHARED_TEST_DIR})
  target_link_libraries(stash_tests PRIVATE stash_core)
  add_test(NAME stash_tests COMMAND stash_tests)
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
    hub/public/assets/brand/velvet.svg
    hub/public/assets/brand/bite.svg
    hub/public/assets/brand/recoil.svg
    hub/public/assets/brand/inhale.svg
    hub/public/assets/brand/cadence.svg
    hub/public/assets/brand/stash.svg
    hub/public/assets/brand/weld.svg)
  set_target_properties(cua_v6_data PROPERTIES POSITION_INDEPENDENT_CODE ON)
  set(editor_sources shared/ChainedUpTheme.cpp ${CHAINEDUP_MAC_SOURCES}
                     shared/ChainedUpPresets.cpp shared/ChainedUpV6.cpp)

  # PLUGIN_CODE never changes: hosts use it to find the plug-in in saved projects.
  # Build each effect, its snapshot tool and any session tests from the same sources.
  function(cua_effect target code category)
    cmake_parse_arguments(FX "MIDI;FOCUS;STATE_TESTS" "PREFIX" "EXTRA_SOURCES;DEFS;LIBS;INCLUDES" ${ARGN})
    if(FX_UNPARSED_ARGUMENTS OR FX_KEYWORDS_MISSING_VALUES)
      message(FATAL_ERROR "Invalid build arguments for ${target}: ${FX_UNPARSED_ARGUMENTS} ${FX_KEYWORDS_MISSING_VALUES}")
    endif()
    string(TOLOWER "${target}" id)
    if(NOT FX_PREFIX)
      set(FX_PREFIX ${target})
    endif()
    set(au_type kAudioUnitType_Effect)
    if(FX_MIDI)
      set(au_type kAudioUnitType_MusicEffect)
    endif()
    juce_add_plugin(${target}
      PRODUCT_NAME "${target}"
      PLUGIN_NAME "${id}"
      DESCRIPTION "${id}"
      COMPANY_NAME "Chained Up Audio"
      ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/${id}.png"
      BUNDLE_ID "com.chainedupaudio.${id}"
      PLUGIN_MANUFACTURER_CODE Chup
      PLUGIN_CODE ${code}
      FORMATS ${CHAINEDUP_FORMATS}
      IS_SYNTH FALSE
      NEEDS_MIDI_INPUT ${FX_MIDI}
      NEEDS_MIDI_OUTPUT FALSE
      IS_MIDI_EFFECT FALSE
      EDITOR_WANTS_KEYBOARD_FOCUS ${FX_FOCUS}
      VST3_CATEGORIES Fx ${category}
      AU_MAIN_TYPE ${au_type}
      COPY_PLUGIN_AFTER_BUILD ${CHAINEDUP_INSTALL_PLUGINS})

    set(sources plugins/${id}/plugin/${FX_PREFIX}Processor.cpp
                plugins/${id}/plugin/${FX_PREFIX}Editor.cpp
                ${FX_EXTRA_SOURCES} ${editor_sources})
    set(includes ${FX_INCLUDES} ${CHAINEDUP_SHARED_DIR})
    set(defs JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 ${FX_DEFS})
    set(libs ${id}_core juce::juce_audio_utils ${FX_LIBS} cua_v6_data)
    target_sources(${target} PRIVATE ${sources})
    target_include_directories(${target} PRIVATE ${includes})
    target_compile_definitions(${target} PUBLIC ${defs} JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${target} PRIVATE ${libs}
      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

    set(tool_defs ${defs} JucePlugin_Name="${id}" JUCE_MODAL_LOOPS_PERMITTED=1)
    juce_add_console_app(${target}Snapshot PRODUCT_NAME "${id}-snapshot")
    target_sources(${target}Snapshot PRIVATE plugins/${id}/tools/${id}-snapshot.cpp ${sources})
    target_include_directories(${target}Snapshot PRIVATE ${includes})
    target_compile_definitions(${target}Snapshot PRIVATE ${tool_defs})
    target_link_libraries(${target}Snapshot PRIVATE ${libs} juce::juce_recommended_config_flags)

    if(CHAINEDUP_BUILD_TESTS AND FX_STATE_TESTS)
      juce_add_console_app(${target}StateTests PRODUCT_NAME "${id}_state_tests")
      target_sources(${target}StateTests PRIVATE plugins/${id}/tests/test_state.cpp shared/testing/main.cpp ${sources})
      target_include_directories(${target}StateTests PRIVATE ${includes} ${CHAINEDUP_SHARED_TEST_DIR})
      target_compile_definitions(${target}StateTests PRIVATE ${tool_defs})
      target_link_libraries(${target}StateTests PRIVATE ${libs} juce::juce_recommended_config_flags)
      add_test(NAME ${id}_state_tests COMMAND ${target}StateTests)
    endif()
  endfunction()

  cua_effect(Velvet Umbr EQ STATE_TESTS PREFIX Plugin EXTRA_SOURCES plugins/velvet/plugin/SpectrumDisplay.cpp)
  target_compile_definitions(Velvet PUBLIC JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(VelvetSnapshot PRIVATE juce::juce_opengl) # --fps experiment only
  cua_effect(Recoil Tzit Dynamics LIBS juce::juce_dsp)
  cua_effect(Weld Fzon Dynamics LIBS juce::juce_dsp)
  cua_effect(Inhale Iplz Reverb MIDI DEFS JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  if(CHAINEDUP_BUILD_TESTS)
    add_test(NAME inhale_state COMMAND InhaleSnapshot --test-state)
  endif()
  cua_effect(Bite Sbzt Dynamics STATE_TESTS EXTRA_SOURCES plugins/bite/plugin/BiteDisplay.cpp)
  cua_effect(Cadence Crnz "Pitch Shift" STATE_TESTS INCLUDES plugins/cadence/plugin)
  target_compile_definitions(Cadence PUBLIC JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_compile_definitions(CadenceSnapshot PRIVATE CADENCE_SNAPSHOT_BUILD=1)
  cua_effect(Stash Vltz Tools FOCUS INCLUDES plugins/stash/plugin
    DEFS JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_compile_definitions(StashSnapshot PRIVATE STASH_SNAPSHOT_BUILD=1)

endif()
