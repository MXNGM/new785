add_executable(game785
    src/main.cpp
    src/app.cpp
    src/demo_sim.cpp
    src/demo_track.cpp
    src/launcher.cpp
    src/track_visuals.cpp
    src/scenery_visuals.cpp
    src/platform_visuals.cpp
    src/tree_models.cpp
    src/prop_visuals.cpp
    src/vegetation.cpp
    src/track_editor.cpp)
target_include_directories(game785 PRIVATE src)
target_link_libraries(game785 PRIVATE te::core te::platform te::sim te::rail te::dyn te::world te::rhi_gl te::render te::debugui stb)
te_set_compile_options(game785)
te_copy_asan_runtime(game785)
set_target_properties(game785 PROPERTIES
    OUTPUT_NAME "785"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
