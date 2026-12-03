cmake_minimum_required(VERSION 3.16)
project(grwave VERSION 0.1.0 LANGUAGES CXX)

# Single build entry for native and Emscripten builds.
#   WASM:  emcmake cmake -G Ninja -S . -B build-wasm -DGRWAVE_BUILD_TESTS=OFF && cmake --build build-wasm
#   Tests: emcmake cmake -G Ninja -S . -B build-test -DGRWAVE_BUILD_TESTS=ON && cmake --build build-test
#          ctest --test-dir build-test --output-on-failure
option(GRWAVE_BUILD_TESTS "Build core unit tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(GRWAVE_CORE_SOURCES
  core/src/grwave.cpp
  core/src/analysis/fft.cpp
  core/src/analysis/bands.cpp
  core/src/analysis/levels.cpp
  core/src/analysis/scope.cpp
  core/src/dynamics/ballistics.cpp
  core/src/dynamics/afterimage.cpp
  core/src/dynamics/activation.cpp
  core/src/render/drawlist.cpp
  core/src/render/text_format.cpp
  core/src/render/shapes.cpp
  core/src/render/pixel_font.cpp
  core/src/render/glyph.cpp
  core/src/costumes/archetypes.cpp
  core/src/costumes/contest.cpp
  core/src/costumes/glyphs_c01.cpp
  core/src/costumes/glyphs_c02.cpp
  core/src/costumes/glyphs_c03.cpp
  core/src/costumes/glyphs_c04.cpp
  core/src/costumes/forms_spectrum.cpp
  core/src/costumes/forms_dial.cpp
  core/src/costumes/forms_rail.cpp
  core/src/costumes/forms_field.cpp
  core/src/analysis/features.cpp
  core/src/analysis/tempo.cpp
  core/src/analysis/songmap.cpp
  core/src/analysis/songmap_frames.cpp
  core/src/analysis/songmap_rhythm.cpp
  core/src/analysis/songmap_bars.cpp
  core/src/analysis/songmap_sections.cpp
  core/src/layouts/stage.cpp
  core/src/layouts/face.cpp
  core/src/costumes/forms_wing.cpp
  core/src/costumes/forms_bay.cpp
  core/src/show/director.cpp
)
# Scenes: one file per scene plus the registry (weak placeholders keep the link green while
# scene files land). CONFIGURE_DEPENDS re-globs when a scene file is added.
file(GLOB GRWAVE_SCENE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/core/src/scenes/*.cpp)
list(APPEND GRWAVE_CORE_SOURCES ${GRWAVE_SCENE_SOURCES})

# Object library so every exported symbol reaches the WASM link without whole-archive tricks.
add_library(grwave_core OBJECT ${GRWAVE_CORE_SOURCES})
target_include_directories(grwave_core
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/core/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core/src)

if(MSVC)
  target_compile_options(grwave_core PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(grwave_core PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti)
endif()

if(EMSCRIPTEN)
  add_subdirectory(platform/wasm)
endif()

if(GRWAVE_BUILD_TESTS)
  enable_testing()
  # Every core/tests/test_*.cpp joins the runner (scene owners add their own test files).
  file(GLOB GRWAVE_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/core/tests/test_*.cpp)
  add_executable(grwave_tests ${GRWAVE_TEST_SOURCES})
  target_link_libraries(grwave_tests PRIVATE grwave_core)
  target_include_directories(grwave_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core/src)
  if(MSVC)
    target_compile_options(grwave_tests PRIVATE /W4 /utf-8)
  else()
    target_compile_options(grwave_tests PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  if(EMSCRIPTEN)
    # Tests run under Node through CMAKE_CROSSCOMPILING_EMULATOR (set by the Emscripten toolchain).
    target_link_options(grwave_tests PRIVATE -sENVIRONMENT=node -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1)
  endif()

  set(GRWAVE_TEST_NAMES
    fft_impulse_is_flat
    fft_sine_lands_in_its_bin
    sine_1khz_peaks_in_band_containing_1khz
    silence_gives_all_bands_zero
    noise_fills_every_band_without_duplicates
    levels_measure_full_scale_sine
    band_releases_below_005_within_1s_after_sine_stops
    paused_meters_come_to_rest
    frame_rate_independent_60_vs_144
    peak_holds_then_falls_with_gravity
    reset_clears_peaks_and_state
    frame_does_not_allocate
    drawlist_valid_across_viewports_and_states
    telemetry_text_content
    drawlist_overflow_truncates_and_counts
    drawlist_sanitizes_nan
    utf8_clipping_never_splits_codepoints
    title_truncated_on_utf8_boundary
    activation_hysteresis_and_dwell
    activation_steady_noise_has_no_transitions_after_settling
    activation_possessed_is_event_only_with_cooldown_and_bounded_share
    activation_reduced_motion_never_possessed_and_never_flashes
    activation_flashes_at_most_three_per_second
    activation_pause_releases_to_dormant_within_5s_without_flash
    activation_reset_snaps_to_dormant_and_clears_cooldown
    activation_is_frame_rate_independent_and_nan_safe
    contest_director_rotates_on_phrase_boundary_or_after_grace
    contest_mode_does_not_change_activation
    archetype_data_is_well_formed
    bar_top_equals_band_value_in_every_form_and_state
    cap_sits_on_the_peak_value
    draw_list_fits_capacity_in_possessed_wipe_at_2560x1440
    glyph_trace_scan_and_matrix_modes
    pixel_font_and_shapes_basics
    features_on_synthetic_signals
    features_onset_beats_and_flux
    director_boot_cut_timing_and_signal_lost
    scene_registry_and_abi
    activation_relative_terms_orchestral_and_brickwalled
    every_scene_fits_capacity_in_possessed_wipe_at_2560x1440_and_390x844
    features2c_left_only_leaves_the_right_channel_at_floor
    features2c_low_hit_rises_within_30ms_of_a_kick_and_is_frame_rate_independent
    features2c_pause_decays_to_rest_and_takes_no_hits
    features2c_seek_clears_envelopes_and_tempo_small_moves_do_not
    features2c_stop_clears_everything
    features2c_clip_latch_holds_one_second_per_channel
    features2c_tail_and_peak_tick
    features2c_loudness_xy_gain_and_phrase_lift
    features2c_lu_short_is_cleared_on_reset_and_ignores_a_stale_window
    activation_warm_up_blocks_possessed_and_caps_the_drive
    activation_drop_after_a_breakdown_can_possess_a_brickwalled_master
    stable_lock_dwells_switches_on_margin_and_smooths
    tempo_click_trains_128_and_88_lock_and_phase
    tempo_downbeat_follows_the_accented_beat
    tempo_silence_noise_and_pause_do_not_lock_or_drift
    tempo_coasts_through_a_breakdown_and_stays_in_phase
    songmap_pod_helpers_bar_section_and_climax_lookup
    songmap_builder_state_machine_with_the_stub
    songmap_abi_round_trip_and_survives_reset
    songmap_analysis_tempo_beat_phase_and_chroma
    songmap_analysis_chunk_invariance_and_no_allocation
    songmap_analysis_robust_z_floors_and_rate_trend
    songmap_sections_riser_drop_and_flat_track
    songmap_sections_two_climaxes_and_crescendo
    songmap_sections_one_peak_guarantee_and_accelerando
    songmap_sections_ceiling_determinism_and_chunk_invariance
    activation_v2_plan_states_anticipation_and_countdown
    activation_v2_possessed_flash_hold_and_seek
    activation_v2_without_a_usable_map_equals_the_live_machine
    activation_v2_reduced_motion_pause_reset_and_flash_rate
    activation_v2_frame_rate_independent_nan_safe_and_fast
  )
  foreach(t IN LISTS GRWAVE_TEST_NAMES)
    add_test(NAME ${t} COMMAND grwave_tests ${t})
  endforeach()
  # Offline analysis driver (node grwave_songmap_cli.js file.f32 rate), for the song map stage comparison.
  add_executable(grwave_songmap_cli core/tools/songmap_cli.cpp)
  target_link_libraries(grwave_songmap_cli PRIVATE grwave_core)
  target_include_directories(grwave_songmap_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core/src)
  if(EMSCRIPTEN)
    target_link_options(grwave_songmap_cli PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
  endif()
  # The whole runner once more, so tests not named above (per-scene files) also gate ctest.
  add_test(NAME all_core_tests COMMAND grwave_tests)
endif()
