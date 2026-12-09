add_executable(te_tests
    main.cpp
    core_tests.cpp
    sim_tests.cpp
    assets_tests.cpp
    rail_tests.cpp
    world_tests.cpp
    dyn_tests.cpp
    diesel_tests.cpp)
target_link_libraries(te_tests PRIVATE te::core te::sim te::assets te::rail te::dyn te::world doctest::doctest)
te_set_compile_options(te_tests)
te_copy_asan_runtime(te_tests)
set_target_properties(te_tests PROPERTIES FOLDER "tests")
add_test(NAME te_tests COMMAND te_tests)
