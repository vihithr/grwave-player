# grwave_wasm: the C++ core as an ES6 module for the browser host -> grwave.js + grwave.wasm.
# Copied into web/wasm/ by scripts/build-wasm.ps1 / build-wasm.sh.

add_executable(grwave_wasm $<TARGET_OBJECTS:grwave_core>)
set_target_properties(grwave_wasm PROPERTIES OUTPUT_NAME grwave SUFFIX ".js")
target_compile_options(grwave_wasm PRIVATE -O3)

set(GRWAVE_EXPORTS
  _grwave_create _grwave_destroy _grwave_input_buffer
  _grwave_set_viewport _grwave_set_layout _grwave_set_param _grwave_set_track_info _grwave_reset
  _grwave_frame
  _grwave_drawlist_data _grwave_drawlist_length _grwave_strings_data _grwave_strings_length
  _grwave_bands _grwave_band_peaks _grwave_levels
  _grwave_set_archetype _grwave_activation _grwave_stage
  _grwave_set_scene _grwave_scene_count _grwave_scene_name _grwave_scene_code _grwave_show_state
  _grwave_overview_buffer _grwave_set_overview _grwave_playlist_buffer _grwave_set_playlist
  _grwave_playlist_page _grwave_playlist_show _grwave_hit_test _grwave_debug_features
  _grwave_songmap_begin _grwave_songmap_buffer _grwave_songmap_feed _grwave_songmap_step
  _grwave_songmap_clear _grwave_songmap_info _grwave_songmap_sections
  _malloc _free
)
list(JOIN GRWAVE_EXPORTS "," GRWAVE_EXPORTS_CSV)

target_link_options(grwave_wasm PRIVATE
  -O3
  --no-entry
  -sMODULARIZE=1
  -sEXPORT_ES6=1
  -sEXPORT_NAME=createGrwave
  -sALLOW_MEMORY_GROWTH=0
  -sINITIAL_MEMORY=16MB
  -sENVIRONMENT=web
  -sFILESYSTEM=0
  "-sEXPORTED_FUNCTIONS=${GRWAVE_EXPORTS_CSV}"
  "-sEXPORTED_RUNTIME_METHODS=HEAPF32,HEAPU8,UTF8ToString,stringToUTF8,lengthBytesUTF8"
)
