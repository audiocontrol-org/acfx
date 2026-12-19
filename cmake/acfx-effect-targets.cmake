# ============================================================================
# THE acfx COMMANDMENTS (repeated by design): commit & push early/often; ZERO git
# hooks ever; descriptive names, never numeric/ordinal prefixes (datestamps OK).
# ============================================================================
#
# Reusable desktop effect-target factory.
#
# Operator directive: "we are going to make many effects." Each effect that
# satisfies the acfx::Effect contract gets its own desktop targets (a JUCE
# standalone workbench + a VST3/AU/CLAP plugin) from a few lines of CMake — the
# SAME shared adapter sources are recompiled per effect with the concrete effect
# type/header injected via compile definitions:
#
#   ACFX_EFFECT_TYPE   -> a fully-qualified C++ type (e.g. acfx::SvfEffect),
#                         consumed as `using AppEffect = ACFX_EFFECT_TYPE;`.
#   ACFX_EFFECT_HEADER -> a quoted include path, consumed as
#                         `#include ACFX_EFFECT_HEADER`. The value must reach the
#                         preprocessor WITH its quotes, so the quotes are escaped
#                         in the compile definition below.
#
# Two functions, one per adapter, so each adapter subdirectory owns and compiles
# its own sources in its own scope (idiomatic CMake):
#
#   acfx_add_effect_workbench(NAME <target> EFFECT_TYPE <type> EFFECT_HEADER <path>
#                             PRODUCT <"Display Name"> SOURCES <src>...)
#   acfx_add_effect_plugin(NAME <target> EFFECT_TYPE <type> EFFECT_HEADER <path>
#                          PRODUCT <"Display Name"> PLUGIN_CODE <4char>
#                          CLAP_ID <reverse.dns> CLAP_FEATURES <feat>... SOURCES <src>...
#                          [VST3_CATEGORIES <category>...]
#                          [EDITOR_TYPE <type> EDITOR_HEADER <path>])
#
# The plugin's editor is chosen the same way: EDITOR_TYPE / EDITOR_HEADER are injected as
# ACFX_EDITOR_TYPE / ACFX_EDITOR_HEADER (a path relative to adapters/plugin), consumed by
# PluginProcessor::createEditor(); without them, the harmonic readout
# (acfx::plugin::PluginEditor, plugin-editor.h).
#
# The plugin's shared-code target <NAME> compiles the adapter sources and the effect; the format
# targets <NAME>_VST3 and <NAME>_CLAP compile only their wrappers and link it. JUCE re-exports
# the shared code's compile definitions to them (_juce_configure_plugin_targets); the effect's
# own (ACFX_EFFECT_TYPE, ACFX_EFFECT_HEADER, the editor's ACFX_EDITOR_TYPE and ACFX_EDITOR_HEADER,
# and the A-type encoder's ACFX_A_TYPE_ENCODER_MEASURED_FLAGS) are kept out of that re-export:
# they describe the shared code's own compile, not its users' (Task 9 review I2).

# Idempotent: a build that enables more than one adapter surface (e.g. desktop +
# daisy) includes this file from each branch; the guard defines the functions once.
include_guard(GLOBAL)

# Inject the effect type + header onto a target as compile definitions. The header
# path is double-quoted so `#include ACFX_EFFECT_HEADER` sees a quoted string; the
# type is passed bare so it expands to a C++ type.
function(_acfx_inject_effect target effect_type effect_header)
  target_compile_definitions(${target} PRIVATE
    "ACFX_EFFECT_TYPE=${effect_type}"
    "ACFX_EFFECT_HEADER=\"${effect_header}\""
  )
endfunction()

# Inject the plugin's editor type + header the same way (ACFX_EDITOR_TYPE, consumed as
# `new ACFX_EDITOR_TYPE(processor)`; ACFX_EDITOR_HEADER, a quoted include path relative to
# adapters/plugin, consumed as `#include ACFX_EDITOR_HEADER`).
function(_acfx_inject_editor target editor_type editor_header)
  target_compile_definitions(${target} PRIVATE
    "ACFX_EDITOR_TYPE=${editor_type}"
    "ACFX_EDITOR_HEADER=\"${editor_header}\""
  )
endfunction()

# Create a standalone JUCE workbench app for one effect.
function(acfx_add_effect_workbench)
  set(options "")
  set(oneValue NAME EFFECT_TYPE EFFECT_HEADER PRODUCT)
  set(multiValue SOURCES)
  cmake_parse_arguments(ARG "${options}" "${oneValue}" "${multiValue}" ${ARGN})

  juce_add_gui_app(${ARG_NAME}
    PRODUCT_NAME "${ARG_PRODUCT}"
    COMPANY_NAME "acfx"
    # Live input is a core workbench use (filter the live device input). On macOS an
    # app that opens an audio input MUST declare NSMicrophoneUsageDescription or the
    # OS silently denies/zeros the input (TCC). Enabling this adds that Info.plist
    # key so macOS prompts for — and can grant — audio-input access.
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "${ARG_PRODUCT} needs audio-input access to filter your live input device."
  )

  target_sources(${ARG_NAME} PRIVATE ${ARG_SOURCES})
  target_compile_features(${ARG_NAME} PRIVATE cxx_std_20)

  target_compile_definitions(${ARG_NAME} PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    "JUCE_APPLICATION_NAME_STRING=\"${ARG_PRODUCT}\""
  )
  _acfx_inject_effect(${ARG_NAME} "${ARG_EFFECT_TYPE}" "${ARG_EFFECT_HEADER}")

  target_link_libraries(${ARG_NAME} PRIVATE
    acfx_core
    acfx_host
    juce::juce_audio_utils      # pulls audio_basics/devices/formats/processors + gui
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
  )
endfunction()

# Create a JUCE plugin (VST3 + AU-on-Apple + CLAP) for one effect.
function(acfx_add_effect_plugin)
  set(options "")
  set(oneValue NAME EFFECT_TYPE EFFECT_HEADER EDITOR_TYPE EDITOR_HEADER PRODUCT PLUGIN_CODE CLAP_ID)
  set(multiValue SOURCES CLAP_FEATURES VST3_CATEGORIES)
  cmake_parse_arguments(ARG "${options}" "${oneValue}" "${multiValue}" ${ARGN})
  # The editor: the harmonic readout unless the plugin names its own (both or neither).
  if(DEFINED ARG_EDITOR_TYPE AND NOT DEFINED ARG_EDITOR_HEADER
     OR DEFINED ARG_EDITOR_HEADER AND NOT DEFINED ARG_EDITOR_TYPE)
    message(FATAL_ERROR "acfx_add_effect_plugin(${ARG_NAME}): EDITOR_TYPE and EDITOR_HEADER go together")
  endif()
  if(NOT DEFINED ARG_EDITOR_TYPE)
    set(ARG_EDITOR_TYPE acfx::plugin::PluginEditor)
    set(ARG_EDITOR_HEADER plugin-editor.h)
  endif()
  set(_vst3_categories "")
  if(ARG_VST3_CATEGORIES)
    set(_vst3_categories VST3_CATEGORIES ${ARG_VST3_CATEGORIES})
  endif()

  # AU is Apple-only; request it only on Apple so the desktop preset stays buildable
  # on Linux/Windows (VST3 + CLAP there, VST3 + AU + CLAP on macOS).
  set(_formats VST3)
  if(APPLE)
    list(APPEND _formats AU)
  endif()

  juce_add_plugin(${ARG_NAME}
    PRODUCT_NAME "${ARG_PRODUCT}"
    COMPANY_NAME "acfx"
    PLUGIN_MANUFACTURER_CODE Acfx
    PLUGIN_CODE ${ARG_PLUGIN_CODE}
    FORMATS ${_formats}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    ${_vst3_categories}
  )

  target_sources(${ARG_NAME} PRIVATE ${ARG_SOURCES})
  target_compile_features(${ARG_NAME} PRIVATE cxx_std_20)

  target_compile_definitions(${ARG_NAME} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
  )
  _acfx_inject_effect(${ARG_NAME} "${ARG_EFFECT_TYPE}" "${ARG_EFFECT_HEADER}")
  _acfx_inject_editor(${ARG_NAME} "${ARG_EDITOR_TYPE}" "${ARG_EDITOR_HEADER}")

  target_link_libraries(${ARG_NAME} PRIVATE
    acfx_core
    acfx_host
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
  )

  # Add the CLAP format to the same target (research.md decision 7).
  clap_juce_extensions_plugin(TARGET ${ARG_NAME}
    CLAP_ID "${ARG_CLAP_ID}"
    CLAP_FEATURES ${ARG_CLAP_FEATURES}
  )

  # The effect's own definitions stay with the shared code (see the header above). JUCE
  # re-exports them through one generator expression, a filter over the shared code's
  # COMPILE_DEFINITIONS that already drops its own JucePlugin_Build_* and JUCE_SHARED_CODE; the
  # effect's are added to what it drops. Read and rewritten as one string: the other entries are
  # generator expressions holding ';' themselves.
  get_target_property(_interface_definitions ${ARG_NAME} INTERFACE_COMPILE_DEFINITIONS)
  set(_juce_filter ",EXCLUDE,JucePlugin_Build_|JUCE_SHARED_CODE>")
  string(FIND "${_interface_definitions}" "${_juce_filter}" _at)
  if(_at EQUAL -1)
    message(FATAL_ERROR "acfx_add_effect_plugin(${ARG_NAME}): JUCE's re-export of the shared code's compile "
                        "definitions was not found; the effect's definitions would reach the format wrappers")
  endif()
  string(REPLACE "${_juce_filter}"
    ",EXCLUDE,JucePlugin_Build_|JUCE_SHARED_CODE|^ACFX_EFFECT_TYPE=|^ACFX_EFFECT_HEADER=|^ACFX_EDITOR_TYPE=|^ACFX_EDITOR_HEADER=|^ACFX_A_TYPE_ENCODER_MEASURED_FLAGS>"
    _interface_definitions "${_interface_definitions}")
  set_property(TARGET ${ARG_NAME} PROPERTY INTERFACE_COMPILE_DEFINITIONS "${_interface_definitions}")

  # No checkout path in the shipped binaries (cmake/acfx-checkout-paths.cmake).
  acfx_map_checkout_paths(${ARG_NAME} ${ARG_NAME}_VST3 ${ARG_NAME}_AU ${ARG_NAME}_CLAP)
endfunction()

# ============================================================================
# Embedded effect-target factory (U7b).
#
# Same per-effect injection pattern as the desktop functions above, applied to
# the MCU adapters: each effect that satisfies acfx::Effect gets its own firmware
# executable from the SAME shared adapter source (daisy-main.cpp / teensy-main.cpp)
# recompiled with the concrete effect type/header injected via ACFX_EFFECT_TYPE /
# ACFX_EFFECT_HEADER.
#
# One-time platform setup (libDaisy add_subdirectory, the teensy_platform static
# lib, fetch guards) stays in the adapter CMakeLists and runs ONCE; these factory
# functions add ONLY the per-effect executable + its link/linker-script glue.
#
#   acfx_add_effect_daisy(NAME <target> EFFECT_TYPE <type> EFFECT_HEADER <path>
#                         SOURCE <daisy-main.cpp> LINKER_SCRIPT <lds>)
#   acfx_add_effect_teensy(NAME <target> EFFECT_TYPE <type> EFFECT_HEADER <path>
#                          SOURCE <teensy-main.cpp> LINKER_SCRIPT <lds>)
#   acfx_add_effect_nucleo(NAME <target> EFFECT_TYPE <type> EFFECT_HEADER <path>
#                          SOURCE <nucleo-main.cpp> LINKER_SCRIPT <lds>
#                          LINK_LIBRARIES <lib>...)
# ============================================================================

# Create a Daisy (STM32H750) firmware executable for one effect. Assumes the
# `daisy` static library already exists (added once by the adapter CMakeLists).
function(acfx_add_effect_daisy)
  set(options "")
  set(oneValue NAME EFFECT_TYPE EFFECT_HEADER SOURCE LINKER_SCRIPT)
  set(multiValue "")
  cmake_parse_arguments(ARG "${options}" "${oneValue}" "${multiValue}" ${ARGN})

  add_executable(${ARG_NAME} ${ARG_SOURCE})
  target_compile_features(${ARG_NAME} PRIVATE cxx_std_20)
  target_link_libraries(${ARG_NAME} PRIVATE acfx_core daisy)
  _acfx_inject_effect(${ARG_NAME} "${ARG_EFFECT_TYPE}" "${ARG_EFFECT_HEADER}")

  target_link_options(${ARG_NAME} PRIVATE
    -T "${ARG_LINKER_SCRIPT}"
    -Wl,-Map=${ARG_NAME}.map,--cref
    -Wl,--gc-sections
  )
  set_target_properties(${ARG_NAME} PROPERTIES SUFFIX ".elf")
endfunction()

# Create a NUCLEO-F446RE (STM32F446RE) firmware executable for one effect. Unlike
# libDaisy/teensy_platform, the nucleo adapter has no single pre-existing platform
# library to link implicitly: the adapter CMakeLists assembles acfx_nucleo_support,
# TinyUSB, and cmsis_device_f4 itself, so LINK_LIBRARIES lets the caller pass
# whichever of those a given firmware image needs. CPU/FPU/ABI flags and
# -ffunction-sections/-fdata-sections come from cmake/toolchains/nucleo-f446.cmake
# and are NOT duplicated here.
function(acfx_add_effect_nucleo)
  set(options "")
  set(oneValue NAME EFFECT_TYPE EFFECT_HEADER SOURCE LINKER_SCRIPT)
  set(multiValue LINK_LIBRARIES)
  cmake_parse_arguments(ARG "${options}" "${oneValue}" "${multiValue}" ${ARGN})

  add_executable(${ARG_NAME} ${ARG_SOURCE})
  target_compile_features(${ARG_NAME} PRIVATE cxx_std_20)
  target_link_libraries(${ARG_NAME} PRIVATE acfx_core ${ARG_LINK_LIBRARIES})
  _acfx_inject_effect(${ARG_NAME} "${ARG_EFFECT_TYPE}" "${ARG_EFFECT_HEADER}")

  target_link_options(${ARG_NAME} PRIVATE
    -T "${ARG_LINKER_SCRIPT}"
    -Wl,-Map=${ARG_NAME}.map,--cref
    -Wl,--gc-sections
  )
  set_target_properties(${ARG_NAME} PROPERTIES SUFFIX ".elf")
endfunction()

# Create a Teensy 4.x (IMXRT1062) firmware executable for one effect. Assumes the
# `teensy_platform` static library already exists (added once by the adapter
# CMakeLists). C++ standard is left at the highest the Teensy toolchain provides;
# on C++17 the Effect concept degrades to a duck-typed template unchanged.
function(acfx_add_effect_teensy)
  set(options "")
  set(oneValue NAME EFFECT_TYPE EFFECT_HEADER SOURCE LINKER_SCRIPT)
  set(multiValue "")
  cmake_parse_arguments(ARG "${options}" "${oneValue}" "${multiValue}" ${ARGN})

  add_executable(${ARG_NAME} ${ARG_SOURCE})
  target_link_libraries(${ARG_NAME} PRIVATE acfx_core teensy_platform)
  _acfx_inject_effect(${ARG_NAME} "${ARG_EFFECT_TYPE}" "${ARG_EFFECT_HEADER}")

  target_link_options(${ARG_NAME} PRIVATE
    -T "${ARG_LINKER_SCRIPT}"
    -Wl,-Map=${ARG_NAME}.map,--cref
    -Wl,--gc-sections
  )
  set_target_properties(${ARG_NAME} PROPERTIES SUFFIX ".elf")
endfunction()
