#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bandido {

constexpr std::uint32_t tempo_division_count = 12;
constexpr std::uint32_t tempo_division_ui_count = 11;
constexpr double tempo_division_beats[tempo_division_count] = {
    4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 8.0, 12.0, 16.0, 32.0, 64.0, 128.0
};
constexpr const char* tempo_division_names[tempo_division_count] = {
    "1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
    "2/1", "3/1", "4/1", "8/1", "16/1", "32/1"
};
constexpr std::uint32_t tempo_division_ui_order[tempo_division_ui_count] = {
    11, 10, 9, 8, 6, 0, 1, 2, 3, 4, 5
};

inline double tempo_division_hz(std::uint32_t division, double tempo) noexcept {
    division = std::min(division, tempo_division_count - 1);
    const double bpm = std::isfinite(tempo) && tempo > 0.0 ? tempo : 120.0;
    return bpm / 60.0 / tempo_division_beats[division];
}

inline double swing_rate_multiplier(std::uint64_t interval, double swing) noexcept {
    if (!std::isfinite(swing))
        return 1.0;
    swing = std::clamp(swing, 0.0, 1.0);
    const double offset = 0.5 * swing;
    return interval % 2 == 0 ? 1.0 / (1.0 + offset) : 1.0 / (1.0 - offset);
}

}
