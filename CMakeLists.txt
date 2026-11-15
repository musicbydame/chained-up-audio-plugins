cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(QuellEQ VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(QUELL_BUILD_PLUGIN  "Build the JUCE plug-in (VST3/AU)" ON)
option(QUELL_BUILD_TESTS   "Build the core tests" ON)
option(QUELL_INSTALL_PLUGIN "Copy the plug-in to the user plug-in folders after building" ON)

# ---------------------------------------------------------------- core (no JUCE)
set(QUELL_CORE_SOURCES core/Fft.cpp core/Suppressor.cpp core/DynamicEq.cpp)

function(quell_core_library name)
  add_library(${name} STATIC ${QUELL_CORE_SOURCES})
  target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
  set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_definitions(${name} PUBLIC _USE_MATH_DEFINES)
  endif()
  if(APPLE)
    target_link_libraries(${name} PUBLIC "-framework Accelerate")
  endif()
endfunction()

quell_core_library(quell_core)

# ---------------------------------------------------------------- tests and tools
if(QUELL_BUILD_TESTS)
  enable_testing()
  set(QUELL_TEST_SOURCES tests/main.cpp tests/test_fft.cpp tests/test_suppressor.cpp tests/test_dynamic_eq.cpp)
  find_program(QUELL_JSC jsc PATHS
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers
    /System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers)

  function(quell_test_exe name core)
    add_executable(${name} ${QUELL_TEST_SOURCES})
    target_link_libraries(${name} PRIVATE ${core})
    target_compile_definitions(${name} PRIVATE QUELL_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(QUELL_JSC)
      target_compile_definitions(${name} PRIVATE QUELL_JSC="${QUELL_JSC}")
    endif()
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  quell_test_exe(quell_tests quell_core)
  if(APPLE)
    # Also test the portable FFT backend that Windows builds use.
    quell_core_library(quell_core_portable)
    target_compile_definitions(quell_core_portable PUBLIC QUELL_FFT_PORTABLE=1)
    quell_test_exe(quell_tests_portable quell_core_portable)
  endif()

  add_executable(quell-render tools/quell-render.cpp)
  target_link_libraries(quell-render PRIVATE quell_core)
endif()

# ---------------------------------------------------------------- plug-in
if(QUELL_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)

  set(QUELL_FORMATS VST3)
  if(APPLE)
    list(APPEND QUELL_FORMATS AU)
  endif()

  juce_add_plugin(QuellEQ
    PRODUCT_NAME "Quell EQ"
    COMPANY_NAME "Quell"
    BUNDLE_ID "com.quell.quelleq"
    PLUGIN_MANUFACTURER_CODE Qell
    PLUGIN_CODE Qleq
    FORMATS ${QUELL_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${QUELL_INSTALL_PLUGIN})

  target_sources(QuellEQ PRIVATE
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp
    plugin/SpectrumDisplay.cpp
    plugin/LookAndFeel.cpp)

  target_compile_definitions(QuellEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

  target_link_libraries(QuellEQ
    PRIVATE
      quell_core
      juce::juce_audio_utils
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # Renders the editor to a PNG after running audio through the processor (UI checks, docs).
  juce_add_console_app(QuellSnapshot PRODUCT_NAME "quell-snapshot")
  target_sources(QuellSnapshot PRIVATE
    tools/quell-snapshot.cpp
    plugin/PluginProcessor.cpp
    plugin/PluginEditor.cpp
    plugin/SpectrumDisplay.cpp
    plugin/LookAndFeel.cpp)
  target_compile_definitions(QuellSnapshot PRIVATE
    JucePlugin_Name="Quell EQ"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  target_link_libraries(QuellSnapshot PRIVATE
    quell_core
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
endif()
