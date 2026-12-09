add_executable(game785
    src/main.cpp
    src/app.cpp
    src/demo_sim.cpp)
target_include_directories(game785 PRIVATE src)
target_link_libraries(game785 PRIVATE te::core te::platform te::sim te::rhi_gl te::debugui)
te_set_compile_options(game785)
te_copy_asan_runtime(game785)
set_target_properties(game785 PROPERTIES
    OUTPUT_NAME "785"
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
