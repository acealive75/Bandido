#pragma once

#include "tempo_divisions.h"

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
    morph_lfo_phase_reset = 32,
    cutoff_seq_step_1 = 33,
    cutoff_seq_step_2 = 34,
    cutoff_seq_step_3 = 35,
    cutoff_seq_step_4 = 36,
    cutoff_seq_step_5 = 37,
    cutoff_seq_step_6 = 38,
    cutoff_seq_step_7 = 39,
    cutoff_seq_step_8 = 40,
    resonance_seq_step_1 = 41,
    resonance_seq_step_2 = 42,
    resonance_seq_step_3 = 43,
    resonance_seq_step_4 = 44,
    resonance_seq_step_5 = 45,
    resonance_seq_step_6 = 46,
    resonance_seq_step_7 = 47,
    resonance_seq_step_8 = 48,
    morph_seq_step_1 = 49,
    morph_seq_step_2 = 50,
    morph_seq_step_3 = 51,
    morph_seq_step_4 = 52,
    morph_seq_step_5 = 53,
    morph_seq_step_6 = 54,
    morph_seq_step_7 = 55,
    morph_seq_step_8 = 56,
    cutoff_seq_glide = 57,
    resonance_seq_glide = 58,
    morph_seq_glide = 59,
    cutoff_swing = 60,
    resonance_swing = 61,
    morph_swing = 62,
    output_volume = 63,
    input_volume = 64,
    drive_mode = 65
};

constexpr std::uint32_t param_count = 65;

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

constexpr int sequencer_group(ParamId id) noexcept {
    const auto value = static_cast<std::uint32_t>(id);
    return value >= 33 && value <= 56 ? static_cast<int>((value - 33) / 8) : -1;
}

constexpr int sequencer_step(ParamId id) noexcept {
    return sequencer_group(id) >= 0 ? static_cast<int>((static_cast<std::uint32_t>(id) - 33) % 8) : -1;
}

constexpr int sequencer_glide_group(ParamId id) noexcept {
    const auto value = static_cast<std::uint32_t>(id);
    return value >= 57 && value <= 59 ? static_cast<int>(value - 57) : -1;
}

constexpr int swing_group(ParamId id) noexcept {
    const auto value = static_cast<std::uint32_t>(id);
    return value >= 60 && value <= 62 ? static_cast<int>(value - 60) : -1;
}

constexpr bool is_volume_param(ParamId id) noexcept {
    return id == ParamId::input_volume || id == ParamId::output_volume;
}

constexpr bool is_stepped_param(ParamId id) noexcept {
    if (id == ParamId::slope || id == ParamId::drive_mode || sequencer_glide_group(id) >= 0)
        return true;
    const int slot = lfo_slot(id);
    return slot == 0 || slot == 1 || slot == 5 || slot == 6 || slot == 7 || slot == 8;
}

constexpr double param_min(ParamId id) noexcept {
    if (id == ParamId::cutoff)
        return 20.0;
    if (is_volume_param(id))
        return -60.0;
    return lfo_slot(id) == 2 ? 0.01 : 0.0;
}

constexpr double param_max(ParamId id) noexcept {
    if (id == ParamId::cutoff)
        return 20000.0;
    if (id == ParamId::morph)
        return 2.0;
    if (is_volume_param(id))
        return 12.0;
    if (id == ParamId::drive_mode)
        return 2.0;
    if (sequencer_glide_group(id) >= 0)
        return 3.0;
    switch (lfo_slot(id)) {
        case 0: return 2.0;
        case 1: return 6.0;
        case 2: return 20.0;
        case 5: return 2.0;
        case 7: return static_cast<double>(tempo_division_count - 1);
        default: return 1.0;
    }
}

constexpr double param_default(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return 1000.0;
        case ParamId::resonance: return 0.1;
        case ParamId::slope: return 1.0;
        case ParamId::input_volume:
        case ParamId::output_volume: return 0.0;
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
    {"Cutoff Mode", "Cutoff LFO Shape", "Cutoff LFO Speed", "Cutoff LFO Strength",
        "Cutoff LFO Phase", "Cutoff LFO Direction", "Cutoff LFO Tempo Sync",
        "Cutoff LFO Division", "Cutoff LFO Phase Reset"},
    {"Res Mode", "Res LFO Shape", "Res LFO Speed", "Res LFO Strength",
        "Res LFO Phase", "Res LFO Direction", "Res LFO Tempo Sync",
        "Res LFO Division", "Res LFO Phase Reset"},
    {"Morph Mode", "Morph LFO Shape", "Morph LFO Speed", "Morph LFO Strength",
        "Morph LFO Phase", "Morph LFO Direction", "Morph LFO Tempo Sync",
        "Morph LFO Division", "Morph LFO Phase Reset"}
};

constexpr const char* lfo_param_modules[3] = {
    "Cutoff LFO/SEQ", "Resonance LFO/SEQ", "Morph LFO/SEQ"
};
constexpr const char* sequencer_param_names[3][8] = {
    {"Cutoff SEQ Step 1", "Cutoff SEQ Step 2", "Cutoff SEQ Step 3", "Cutoff SEQ Step 4",
        "Cutoff SEQ Step 5", "Cutoff SEQ Step 6", "Cutoff SEQ Step 7", "Cutoff SEQ Step 8"},
    {"Res SEQ Step 1", "Res SEQ Step 2", "Res SEQ Step 3", "Res SEQ Step 4",
        "Res SEQ Step 5", "Res SEQ Step 6", "Res SEQ Step 7", "Res SEQ Step 8"},
    {"Morph SEQ Step 1", "Morph SEQ Step 2", "Morph SEQ Step 3", "Morph SEQ Step 4",
        "Morph SEQ Step 5", "Morph SEQ Step 6", "Morph SEQ Step 7", "Morph SEQ Step 8"}
};
constexpr const char* sequencer_param_modules[3] = {"Cutoff SEQ", "Resonance SEQ", "Morph SEQ"};
constexpr const char* sequencer_glide_names[3] = {
    "Cutoff SEQ Glide", "Res SEQ Glide", "Morph SEQ Glide"
};
constexpr const char* swing_param_names[3] = {"Cutoff Swing", "Res Swing", "Morph Swing"};

constexpr const char* param_name(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return "Cutoff";
        case ParamId::resonance: return "Resonance";
        case ParamId::drive: return "Drive";
        case ParamId::slope: return "Slope";
        case ParamId::morph: return "Filter Morph";
        case ParamId::output_volume: return "Volume Out";
        case ParamId::input_volume: return "Input Gain";
        case ParamId::drive_mode: return "Drive Mode";
        default: break;
    }
    const int group = lfo_group(id);
    if (group >= 0)
        return lfo_param_names[group][lfo_slot(id)];
    const int seq_group = sequencer_group(id);
    if (seq_group >= 0)
        return sequencer_param_names[seq_group][sequencer_step(id)];
    const int glide_group = sequencer_glide_group(id);
    if (glide_group >= 0)
        return sequencer_glide_names[glide_group];
    const int swing = swing_group(id);
    return swing >= 0 ? swing_param_names[swing] : "";
}

constexpr const char* param_module(ParamId id) noexcept {
    const int group = lfo_group(id);
    if (group >= 0)
        return lfo_param_modules[group];
    const int seq_group = sequencer_group(id);
    if (seq_group >= 0)
        return sequencer_param_modules[seq_group];
    const int glide_group = sequencer_glide_group(id);
    if (glide_group >= 0)
        return sequencer_param_modules[glide_group];
    const int swing = swing_group(id);
    if (swing >= 0)
        return lfo_param_modules[swing];
    if (id == ParamId::drive_mode)
        return "Drive";
    if (id == ParamId::input_volume)
        return "Input";
    if (id == ParamId::output_volume)
        return "Output";
    return id == ParamId::morph || id == ParamId::slope ? "Filter" : "Moog";
}

inline double coerce_param(ParamId id, double value) noexcept {
    if (!std::isfinite(value))
        return param_default(id);
    value = std::clamp(value, param_min(id), param_max(id));
    return is_stepped_param(id) ? std::round(value) : value;
}

}
