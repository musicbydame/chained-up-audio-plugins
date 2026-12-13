cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
# The Hub and every JUCE target ship together. Core builds need no Rust toolchain.
set(hub_manifest "${CMAKE_CURRENT_SOURCE_DIR}/hub/src-tauri/Cargo.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${hub_manifest}")
file(STRINGS "${hub_manifest}" version_line REGEX "^version *= *" LIMIT_COUNT 1)
if(NOT version_line MATCHES [[^version *= *"([0-9]+[.][0-9]+[.][0-9]+)"$]])
  message(FATAL_ERROR "Expected a numeric suite version in ${hub_manifest}")
endif()
project(ChainedUpAudioPlugins VERSION ${CMAKE_MATCH_1} LANGUAGES C CXX)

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

  # Share the Hub's display names while keeping bundle and preset paths stable.
  set(names_file "${CMAKE_CURRENT_SOURCE_DIR}/hub/displayNames.json")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${names_file}")
  file(READ "${names_file}" display_names)

  # Build each effect, its snapshot tool and any session tests from the same sources.
  function(cua_effect target code category)
    cmake_parse_arguments(FX "MIDI;FOCUS;STATE_TESTS" "PREFIX" "EXTRA_SOURCES;DEFS;LIBS;INCLUDES" ${ARGN})
    if(FX_UNPARSED_ARGUMENTS OR FX_KEYWORDS_MISSING_VALUES)
      message(FATAL_ERROR "Invalid build arguments for ${target}: ${FX_UNPARSED_ARGUMENTS} ${FX_KEYWORDS_MISSING_VALUES}")
    endif()
    string(TOLOWER "${target}" id)
    string(TOUPPER "${target}" product)
    string(JSON display_name GET "${display_names}" "${id}")
    string(TOLOWER "${display_name}" display_name)
    if(NOT FX_PREFIX)
      set(FX_PREFIX ${target})
    endif()
    set(au_type kAudioUnitType_Effect)
    if(FX_MIDI)
      set(au_type kAudioUnitType_MusicEffect)
    endif()
    juce_add_plugin(${target}
      PRODUCT_NAME "${product}"
      PLUGIN_NAME "${display_name}"
      DESCRIPTION "${display_name}"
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

    set(tool_defs ${defs} JucePlugin_Name="${display_name}" JUCE_MODAL_LOOPS_PERMITTED=1)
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

  cua_effect(Umbra Umbr EQ STATE_TESTS PREFIX Plugin EXTRA_SOURCES plugins/umbra/plugin/SpectrumDisplay.cpp)
  target_compile_definitions(Umbra PUBLIC JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(UmbraSnapshot PRIVATE juce::juce_opengl) # --fps experiment only
  cua_effect(Tranzit Tzit Dynamics LIBS juce::juce_dsp)
  cua_effect(Fuzion Fzon Dynamics LIBS juce::juce_dsp)
  cua_effect(Implozion Iplz Reverb MIDI DEFS JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
  if(CHAINEDUP_BUILD_TESTS)
    add_test(NAME implozion_state COMMAND ImplozionSnapshot --test-state)
  endif()
  cua_effect(Starburzt Sbzt Dynamics EXTRA_SOURCES plugins/starburzt/plugin/StarburztDisplay.cpp)
  cua_effect(Chronoz Crnz "Pitch Shift" STATE_TESTS INCLUDES plugins/chronoz/plugin)
  target_compile_definitions(Chronoz PUBLIC JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_compile_definitions(ChronozSnapshot PRIVATE CHRONOZ_SNAPSHOT_BUILD=1)
  cua_effect(Vaultz Vltz Tools FOCUS INCLUDES plugins/vaultz/plugin
    DEFS JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_compile_definitions(VaultzSnapshot PRIVATE VAULTZ_SNAPSHOT_BUILD=1)

endif()
