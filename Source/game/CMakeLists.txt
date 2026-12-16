# Everything but main(): shared by the game (785) and the station editor (785editor, editor/main.cpp).
add_library(game785_common STATIC
    src/launch_options.cpp
    src/generator_panel.cpp
    src/app.cpp
    src/demo_sim.cpp
    src/demo_track.cpp
    src/launcher.cpp
    src/import_panel.cpp
    src/component_editor.cpp
    src/tool_launch.cpp
    src/track_visuals.cpp
    src/scenery_visuals.cpp
    src/platform_visuals.cpp
    src/tree_models.cpp
    src/prop_visuals.cpp
    src/vegetation.cpp
    src/loco_sound.cpp
    src/sound_synth.cpp
    src/ambient_sound.cpp
    src/tree_impostor.cpp
    src/track_editor.cpp
    src/ui_theme.cpp
    src/main_menu.cpp
    src/new_journey.cpp
    src/map_tiles.cpp
    src/world_creator.cpp
    src/world_stream.cpp
    src/map_loader.cpp)
target_include_directories(game785_common PUBLIC src)
target_link_libraries(game785_common PUBLIC te::osm te::core te::platform te::sim te::rail te::dyn te::world te::rhi_gl te::render te::debugui te::audio stb glad CURL::libcurl)
te_set_compile_options(game785_common)

add_executable(game785 src/main.cpp)
target_link_libraries(game785 PRIVATE game785_common)
te_set_compile_options(game785)
te_copy_asan_runtime(game785)
set_target_properties(game785 PROPERTIES
    OUTPUT_NAME "785"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

add_executable(editor785 ${PROJECT_SOURCE_DIR}/editor/main.cpp)
target_link_libraries(editor785 PRIVATE game785_common)
te_set_compile_options(editor785)
te_copy_asan_runtime(editor785)
set_target_properties(editor785 PROPERTIES
    OUTPUT_NAME "785editor"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
