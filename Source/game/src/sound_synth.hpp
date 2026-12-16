#pragma once

// Engine and generator sounds made from the component's design data (cylinders, cycle, rpm, aspiration;
// generator rated rpm), for components whose `sounds` is "generated". Written as an ordinary sound pack
// (sounds.txt + sounds/*.wav) so the game, the depot and the editor load them like any other pack.

#include "te/dyn/engine_def.hpp"

#include <filesystem>
#include <string>

namespace game {

inline constexpr const char* kGeneratedSounds = "generated";

// Pack folder for a component with sounds = generated: created or refreshed when the design changed.
// Returns an empty path when it cannot be written.
[[nodiscard]] std::filesystem::path generatedSoundPack(const std::filesystem::path& enginesDir, const te::dyn::EngineDef& def,
                                                       te::dyn::ComponentKind kind);

} // namespace game
