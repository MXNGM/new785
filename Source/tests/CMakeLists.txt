add_executable(te_tests
    main.cpp
    core_tests.cpp
    sim_tests.cpp
    assets_tests.cpp
    rail_tests.cpp
    world_tests.cpp
    scenario_tests.cpp
    dyn_tests.cpp
    diesel_tests.cpp
    engine_tests.cpp
    editor_tests.cpp
    osm_tests.cpp
    ${PROJECT_SOURCE_DIR}/game/src/demo_sim.cpp
    ${PROJECT_SOURCE_DIR}/game/src/vegetation.cpp
    ${PROJECT_SOURCE_DIR}/game/src/demo_track.cpp)
target_include_directories(te_tests PRIVATE ${PROJECT_SOURCE_DIR}/game/src)
target_compile_definitions(te_tests PRIVATE TE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(te_tests PRIVATE te::core te::sim te::assets te::rail te::dyn te::world te::osm doctest::doctest)
te_set_compile_options(te_tests)
te_copy_asan_runtime(te_tests)
set_target_properties(te_tests PROPERTIES FOLDER "tests")
add_test(NAME te_tests COMMAND te_tests)
