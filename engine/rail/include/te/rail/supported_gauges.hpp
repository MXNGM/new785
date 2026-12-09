#pragma once

#include "te/rail/curve_builders.hpp"
#include "te/rail/track_network.hpp"

#include <array>
#include <cmath>
#include <optional>

namespace te::rail {

inline constexpr std::array<double, 1> kSupportedGauges{kGauge1435};

[[nodiscard]] inline bool isSupportedGauge(double gauge) noexcept {
    for (const double g : kSupportedGauges) {
        if (std::abs(g - gauge) < 1e-4) return true;
    }
    return false;
}

[[nodiscard]] inline std::optional<double> firstUnsupportedGauge(const TrackNetwork& net) noexcept {
    for (const TrackSegment& s : net.segments()) {
        if (!isSupportedGauge(s.gauge)) return s.gauge;
    }
    return std::nullopt;
}

} // namespace te::rail
