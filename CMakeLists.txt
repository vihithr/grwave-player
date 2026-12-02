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
  core/src/render/drawlist.cpp
  core/src/render/text_format.cpp
  core/src/layouts/console.cpp
)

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
  add_executable(grwave_tests
    core/tests/test_main.cpp
    core/tests/test_analysis.cpp
    core/tests/test_dynamics.cpp
    core/tests/test_drawlist.cpp
  )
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
    console_text_content
    drawlist_overflow_truncates_and_counts
    drawlist_sanitizes_nan
    utf8_clipping_never_splits_codepoints
    title_truncated_on_utf8_boundary
  )
  foreach(t IN LISTS GRWAVE_TEST_NAMES)
    add_test(NAME ${t} COMMAND grwave_tests ${t})
  endforeach()
endif()
