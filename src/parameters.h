#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bandido {

enum class ParamId : std::uint32_t {
    cutoff = 1,
    resonance = 2,
    drive = 3,
    slope = 4,
    morph = 5,
    cutoff_lfo_enabled = 6,
    cutoff_lfo_shape = 7,
    cutoff_lfo_speed = 8,
    cutoff_lfo_strength = 9,
    cutoff_lfo_phase = 10,
    cutoff_lfo_direction = 11,
    cutoff_lfo_tempo_sync = 12,
    cutoff_lfo_division = 13,
    cutoff_lfo_phase_reset = 14,
    resonance_lfo_enabled = 15,
    resonance_lfo_shape = 16,
    resonance_lfo_speed = 17,
    resonance_lfo_strength = 18,
    resonance_lfo_phase = 19,
    resonance_lfo_direction = 20,
    resonance_lfo_tempo_sync = 21,
    resonance_lfo_division = 22,
    resonance_lfo_phase_reset = 23,
    morph_lfo_enabled = 24,
    morph_lfo_shape = 25,
    morph_lfo_speed = 26,
    morph_lfo_strength = 27,
    morph_lfo_phase = 28,
    morph_lfo_direction = 29,
    morph_lfo_tempo_sync = 30,
    morph_lfo_division = 31,
    morph_lfo_phase_reset = 32
};

constexpr std::uint32_t param_count = 32;

constexpr int param_index(ParamId id) noexcept {
    const auto value = static_cast<std::uint32_t>(id);
    return value >= 1 && value <= param_count ? static_cast<int>(value - 1) : -1;
}

constexpr ParamId param_id_from_index(std::uint32_t index) noexcept {
    return index < param_count ? static_cast<ParamId>(index + 1) : ParamId::cutoff;
}

constexpr int lfo_group(ParamId id) noexcept {
    const auto value = static_cast<std::uint32_t>(id);
    if (value >= 6 && value <= 14)
        return 0;
    if (value >= 15 && value <= 23)
        return 1;
    if (value >= 24 && value <= 32)
        return 2;
    return -1;
}

constexpr int lfo_slot(ParamId id) noexcept {
    return lfo_group(id) >= 0 ? static_cast<int>((static_cast<std::uint32_t>(id) - 6) % 9) : -1;
}

constexpr bool is_stepped_param(ParamId id) noexcept {
    if (id == ParamId::slope)
        return true;
    const int slot = lfo_slot(id);
    return slot == 0 || slot == 1 || slot == 5 || slot == 6 || slot == 7 || slot == 8;
}

constexpr double param_min(ParamId id) noexcept {
    if (id == ParamId::cutoff)
        return 20.0;
    return lfo_slot(id) == 2 ? 0.01 : 0.0;
}

constexpr double param_max(ParamId id) noexcept {
    if (id == ParamId::cutoff)
        return 20000.0;
    if (id == ParamId::morph)
        return 2.0;
    switch (lfo_slot(id)) {
        case 1: return 3.0;
        case 2: return 20.0;
        case 5: return 2.0;
        case 7: return 5.0;
        default: return 1.0;
    }
}

constexpr double param_default(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return 1000.0;
        case ParamId::resonance: return 0.1;
        case ParamId::slope: return 1.0;
        default: break;
    }
    switch (lfo_slot(id)) {
        case 2: return 0.25;
        case 3: return 0.5;
        case 5: return 2.0;
        case 7: return 3.0;
        case 8: return 1.0;
        default: return 0.0;
    }
}

constexpr const char* lfo_param_names[3][9] = {
    {"Cutoff LFO Enable", "Cutoff LFO Shape", "Cutoff LFO Speed", "Cutoff LFO Strength",
        "Cutoff LFO Phase", "Cutoff LFO Direction", "Cutoff LFO Tempo Sync",
        "Cutoff LFO Division", "Cutoff LFO Phase Reset"},
    {"Res LFO Enable", "Res LFO Shape", "Res LFO Speed", "Res LFO Strength",
        "Res LFO Phase", "Res LFO Direction", "Res LFO Tempo Sync",
        "Res LFO Division", "Res LFO Phase Reset"},
    {"Morph LFO Enable", "Morph LFO Shape", "Morph LFO Speed", "Morph LFO Strength",
        "Morph LFO Phase", "Morph LFO Direction", "Morph LFO Tempo Sync",
        "Morph LFO Division", "Morph LFO Phase Reset"}
};

constexpr const char* lfo_param_modules[3] = {"Cutoff LFO", "Resonance LFO", "Morph LFO"};

constexpr const char* param_name(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return "Cutoff";
        case ParamId::resonance: return "Resonance";
        case ParamId::drive: return "Drive";
        case ParamId::slope: return "Slope";
        case ParamId::morph: return "Filter Morph";
        default: break;
    }
    const int group = lfo_group(id);
    return group >= 0 ? lfo_param_names[group][lfo_slot(id)] : "";
}

constexpr const char* param_module(ParamId id) noexcept {
    const int group = lfo_group(id);
    if (group >= 0)
        return lfo_param_modules[group];
    return id == ParamId::morph || id == ParamId::slope ? "Filter" : "Moog";
}

inline double coerce_param(ParamId id, double value) noexcept {
    if (!std::isfinite(value))
        return param_default(id);
    value = std::clamp(value, param_min(id), param_max(id));
    return is_stepped_param(id) ? std::round(value) : value;
}

}
