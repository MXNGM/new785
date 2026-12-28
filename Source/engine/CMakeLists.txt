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
        core/src/paths.cpp
        core/src/binary_io.cpp
    DEPS glm::glm Tracy::TracyClient)

te_add_module(platform
    SOURCES
        platform/src/window.cpp
        platform/src/input.cpp
        platform/src/action_map.cpp
        platform/src/sysinfo.cpp
    DEPS te::core)
target_link_libraries(te_platform PRIVATE glfw)
target_compile_definitions(te_platform PRIVATE GLFW_INCLUDE_NONE)

# Command queue and simulation framework (no rendering knowledge allowed).
te_add_module(sim
    DEPS te::core)

# Track geometry and topology (splines, nodes, switches). Pure simulation, no rendering.
te_add_module(rail
    SOURCES
        rail/src/curve.cpp
        rail/src/track_network.cpp
        rail/src/curve_builders.cpp
        rail/src/track_io.cpp
        rail/src/station_layout.cpp
    DEPS te::core)

# Train dynamics: consists, couplers, forces (pure simulation, no rendering).
te_add_module(dyn
    SOURCES
        dyn/src/air_brake.cpp
        dyn/src/cab_keys.cpp
        dyn/src/diesel_electric.cpp
        dyn/src/vehicle_def.cpp
        dyn/src/chain.cpp
        dyn/src/train.cpp
        dyn/src/train_system.cpp
        dyn/src/vehicle_io.cpp
        dyn/src/fiz_import.cpp
    DEPS te::rail)

# World data: tile file format (and later terrain, scenery, connectors, streaming).
te_add_module(world
    SOURCES
        world/src/tile_file.cpp
        world/src/station_file.cpp
        world/src/mods.cpp
        world/src/scenario_file.cpp
        world/src/scenery.cpp
        world/src/connector.cpp
        world/src/world_file.cpp
    DEPS te::rail)

# Render hardware interface (API-agnostic, Vulkan-shaped).
te_add_module(rhi
    SOURCES
        rhi/src/types.cpp
    DEPS te::core)

# OpenGL backend of the RHI. The ONLY place where gl* calls are allowed.
te_add_module(rhi_gl
    SOURCES
        rhi_gl/src/gl_device.cpp
    DEPS te::rhi)
target_link_libraries(te_rhi_gl PRIVATE glad)

# Asset formats -> CPU data (meshes, DDS textures, glTF). No GPU knowledge.
te_add_module(assets
    SOURCES
        assets/src/mesh_data.cpp
        assets/src/dds.cpp
        assets/src/gltf.cpp
        assets/src/model785.cpp
        assets/src/e3d_import.cpp
        assets/src/ps1.cpp
    DEPS te::rhi)
target_link_libraries(te_assets PRIVATE cgltf)

# Audio playback (miniaudio): sounds with volume, pitch and 3D position. Reads no simulation state.
te_add_module(audio
    SOURCES
        audio/src/audio.cpp
    DEPS te::core)
target_link_libraries(te_audio PRIVATE miniaudio)

# Renderer: passes, camera, instancing, debug draw. Talks only to te::rhi.
te_add_module(render
    SOURCES
        render/src/camera.cpp
        render/src/renderer.cpp
    DEPS te::rhi te::assets)

# Offline texture cooker: PNG/JPG/TGA -> DDS (BC1/BC3/BC4/BC5) with mips.
# OSM -> station generator (M5.6): Overpass JSON (gzip), GeoJSON, port of tools/station_gen.py. No rendering.
te_add_module(osm
    SOURCES
        osm/src/gzip.cpp
        osm/src/nmt.cpp
        osm/src/osm_json.cpp
        osm/src/pbf.cpp
        osm/src/station_generator.cpp
        osm/src/station_merge.cpp
    DEPS te::world)
target_link_libraries(te_osm PRIVATE stb)

add_executable(stationgen ${PROJECT_SOURCE_DIR}/../Tools/stationgen/main.cpp)
target_link_libraries(stationgen PRIVATE te::osm)
te_set_compile_options(stationgen)
set_target_properties(stationgen PROPERTIES FOLDER "tools")

add_executable(texcook ${PROJECT_SOURCE_DIR}/../Tools/texcook/main.cpp)
target_link_libraries(texcook PRIVATE te::assets stb)
te_set_compile_options(texcook)
set_target_properties(texcook PROPERTIES FOLDER "tools")

# Developer UI (Dear ImGui) glue: platform input + renderer backend.
te_add_module(debugui
    SOURCES
        debugui/src/debug_ui.cpp
    DEPS te::core te::platform imgui)
target_link_libraries(te_debugui PRIVATE glfw)
target_compile_definitions(te_debugui PRIVATE GLFW_INCLUDE_NONE)
