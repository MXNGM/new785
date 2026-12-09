# Engine modules. Each module is its own library; target_link_libraries
# mirrors the layer diagram in .claude/skills/tengine/SKILL.md, and each module
# exposes only its own include/te/<module>/ directory, so a module cannot
# include headers of a layer it does not link against.

function(te_add_module name)
    cmake_parse_arguments(ARG "" "" "SOURCES;DEPS" ${ARGN})
    if(ARG_SOURCES)
        add_library(te_${name} STATIC ${ARG_SOURCES})
        target_include_directories(te_${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/${name}/include)
        target_link_libraries(te_${name} PUBLIC ${ARG_DEPS})
        te_set_compile_options(te_${name})
        set_target_properties(te_${name} PROPERTIES FOLDER "engine")
    else()
        add_library(te_${name} INTERFACE)
        target_include_directories(te_${name} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/${name}/include)
        target_link_libraries(te_${name} INTERFACE ${ARG_DEPS})
    endif()
    add_library(te::${name} ALIAS te_${name})
endfunction()

te_add_module(core
    SOURCES
        core/src/log.cpp
        core/src/assert.cpp
        core/src/clock.cpp
        core/src/arena.cpp
    DEPS glm::glm Tracy::TracyClient)

te_add_module(platform
    SOURCES
        platform/src/window.cpp
        platform/src/input.cpp
        platform/src/action_map.cpp
    DEPS te::core)
target_link_libraries(te_platform PRIVATE glfw)
target_compile_definitions(te_platform PRIVATE GLFW_INCLUDE_NONE)

# Command queue and simulation framework (no rendering knowledge allowed).
te_add_module(sim
    DEPS te::core)

# OpenGL backend of the RHI. The ONLY place where gl* calls are allowed.
te_add_module(rhi_gl
    SOURCES
        rhi_gl/src/gl_device.cpp
    DEPS te::core)
target_link_libraries(te_rhi_gl PRIVATE glad)

# Developer UI (Dear ImGui) glue: platform input + renderer backend.
te_add_module(debugui
    SOURCES
        debugui/src/debug_ui.cpp
    DEPS te::core te::platform imgui)
target_link_libraries(te_debugui PRIVATE glfw)
target_compile_definitions(te_debugui PRIVATE GLFW_INCLUDE_NONE)
