# The DAW plugin: one JUCE plugin target per effect, exported as VST3 + AU
# natively and CLAP via clap-juce-extensions. A thin adapter — links acfx_core +
# acfx_host (the same boundary the workbench uses) and adds only JUCE plugin glue.
# The SAME sources build a plugin for ANY effect that satisfies acfx::Effect — the
# concrete effect type/header are injected by the acfx_add_effect_plugin factory
# via compile definitions (ACFX_EFFECT_TYPE / ACFX_EFFECT_HEADER). Each effect
# needs a UNIQUE PLUGIN_CODE, CLAP_ID, and PRODUCT_NAME (JUCE requires unique
# codes). Built under the `desktop` preset. Add a new effect's plugin with one
# more factory call below.

set(_acfx_plugin_sources
  ${CMAKE_CURRENT_SOURCE_DIR}/plugin-processor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/plugin-parameters.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/plugin-state.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/plugin-editor.cpp
)

# SVF — preserve the existing target name, product, code, and CLAP id exactly.
acfx_add_effect_plugin(
  NAME acfx_plugin
  EFFECT_TYPE acfx::SvfEffect
  EFFECT_HEADER effects/svf/svf-effect.h
  PRODUCT "acfx SVF"
  PLUGIN_CODE Asvf
  CLAP_ID org.acfx.svf
  CLAP_FEATURES audio-effect filter
  SOURCES ${_acfx_plugin_sources}
)

# Modulated delay — new plugin for the second effect (unique code + CLAP id).
acfx_add_effect_plugin(
  NAME acfx_plugin_delay
  EFFECT_TYPE acfx::ModulatedDelayEffect<>
  EFFECT_HEADER effects/modulated-delay/modulated-delay-effect.h
  PRODUCT "acfx Modulated Delay"
  PLUGIN_CODE Amdl
  CLAP_ID org.acfx.modulated-delay
  CLAP_FEATURES audio-effect delay
  SOURCES ${_acfx_plugin_sources}
)

# A-type encoder (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
# Task 9). No "Dolby" in the product (record docs/superpowers/specs/2026-12-08-a-type-encoder-acfx-design.md
# §3). It opens its own panel (plugin panel plan
# docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md); every parameter is also
# reachable through the host's own parameter list.
acfx_add_effect_plugin(
  NAME acfx_plugin_a_type_encoder
  EFFECT_TYPE acfx::ATypeEncoderEffect
  EFFECT_HEADER effects/a-type-encoder/a-type-encoder-effect.h
  EDITOR_TYPE acfx::plugin::ATypeEncoderEditor
  EDITOR_HEADER a-type-encoder/a-type-encoder-editor.h
  PRODUCT "acfx A-Type Encoder"
  PLUGIN_CODE Aate
  CLAP_ID org.acfx.a-type-encoder
  CLAP_FEATURES audio-effect
  VST3_CATEGORIES Fx Dynamics
  SOURCES ${_acfx_plugin_sources}
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/a-type-encoder-editor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/meter-display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/panel-look-and-feel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/panel-painters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/lit-button.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/band-lamp-look.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/level-match.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/panel-knob.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/level-meter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/ref-meter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/advanced-section.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/panel-face.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/panel-footer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/build-label.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/build-identifier.cpp
)
# The build identifier the advanced drawer shows (design docs/a-type-encoder/panel-visual-design.md
# §17): the git short commit, "+dirty", and the date and time, stamped at every build (the header
# changes only when the tree's state does; only build-identifier.cpp includes it). No git: the
# build fails.
set(ACFX_PLUGIN_BUILD_STAMP "${CMAKE_CURRENT_BINARY_DIR}/generated/plugin-build-stamp.h")
add_custom_target(acfx_plugin_build_stamp
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}" "-DOUTPUT=${ACFX_PLUGIN_BUILD_STAMP}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/plugin-build-stamp.cmake"
  BYPRODUCTS "${ACFX_PLUGIN_BUILD_STAMP}"
  COMMENT "Stamping the A-type plugin's build identifier")
add_dependencies(acfx_plugin_a_type_encoder acfx_plugin_build_stamp)
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/build-identifier.cpp
  PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/generated")
# The A-type panel's font (design docs/a-type-encoder/panel-visual-design.md §3): Barlow Semi
# Condensed Regular, Medium and SemiBold, SIL Open Font License 1.1 (OFL.txt beside the faces;
# THIRD-PARTY-LICENSES.md), embedded as binary data in this plugin only.
set(_a_type_font_dir ${CMAKE_CURRENT_SOURCE_DIR}/a-type-encoder/fonts/barlow-semi-condensed)
juce_add_binary_data(acfx_a_type_encoder_panel_fonts
  HEADER_NAME a-type-encoder-panel-fonts.h
  NAMESPACE acfx_panel_fonts
  SOURCES
    ${_a_type_font_dir}/BarlowSemiCondensed-Regular.ttf
    ${_a_type_font_dir}/BarlowSemiCondensed-Medium.ttf
    ${_a_type_font_dir}/BarlowSemiCondensed-SemiBold.ttf
)
target_link_libraries(acfx_plugin_a_type_encoder PRIVATE acfx_a_type_encoder_panel_fonts)
acfx_map_checkout_paths(acfx_a_type_encoder_panel_fonts)
# The measured flags and the build identity (design
# docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5): -O3
# -ffp-contract=fast on the shared-code target, the one target that compiles the effect (the VST3
# and CLAP wrapper targets compile only their wrappers and link it, without the effect's
# definitions: acfx_add_effect_plugin keeps them out of JUCE's re-export). One call per target.
# No link-time optimisation (juce_recommended_lto_flags is not linked): it reads "unmeasured".
acfx_use_a_type_encoder_measured_flags(acfx_plugin_a_type_encoder)

# Live harmonic readout (T031, US5, FR-014/FR-016): every plugin target includes
# plugin-editor.{h,cpp}, which reaches host/analysis/live-readout.h (the shared
# engine) and core/primitives/analysis/capture-probe.h (the RT probe). acfx_core
# is already linked by acfx_add_effect_plugin above; acfx_analysis is the one
# addition this feature needs (mirrors adapters/workbench/CMakeLists.txt exactly).
target_link_libraries(acfx_plugin PRIVATE acfx_analysis)
target_link_libraries(acfx_plugin_delay PRIVATE acfx_analysis)
target_link_libraries(acfx_plugin_a_type_encoder PRIVATE acfx_analysis)

# clap-juce-extensions' static library is linked into every .clap: no checkout path in it either
# (cmake/acfx-checkout-paths.cmake; ctest plugin_modules_hold_no_checkout_path).
acfx_map_checkout_paths(clap_juce_extensions)
