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
    morph = 5
};

constexpr std::uint32_t param_count = 5;

constexpr int param_index(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return 0;
        case ParamId::resonance: return 1;
        case ParamId::drive: return 2;
        case ParamId::slope: return 3;
        case ParamId::morph: return 4;
    }
    return -1;
}

constexpr ParamId param_id_from_index(std::uint32_t index) noexcept {
    switch (index) {
        case 0: return ParamId::cutoff;
        case 1: return ParamId::resonance;
        case 2: return ParamId::drive;
        case 3: return ParamId::slope;
        case 4: return ParamId::morph;
        default: return ParamId::cutoff;
    }
}

constexpr double param_min(ParamId id) noexcept {
    return id == ParamId::cutoff ? 20.0 : 0.0;
}

constexpr double param_max(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return 20000.0;
        case ParamId::resonance:
        case ParamId::drive:
        case ParamId::slope:
            return 1.0;
        case ParamId::morph:
            return 2.0;
    }
    return 0.0;
}

constexpr double param_default(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return 1000.0;
        case ParamId::resonance: return 0.1;
        case ParamId::drive: return 0.0;
        case ParamId::slope: return 1.0;
        case ParamId::morph: return 0.0;
    }
    return 0.0;
}

constexpr const char* param_name(ParamId id) noexcept {
    switch (id) {
        case ParamId::cutoff: return "Cutoff";
        case ParamId::resonance: return "Resonance";
        case ParamId::drive: return "Drive";
        case ParamId::slope: return "Slope";
        case ParamId::morph: return "Filter Morph";
    }
    return "";
}

constexpr const char* param_module(ParamId id) noexcept {
    return id == ParamId::morph || id == ParamId::slope ? "Filter" : "Moog";
}

inline double coerce_param(ParamId id, double value) noexcept {
    if (!std::isfinite(value))
        return param_default(id);
    value = std::clamp(value, param_min(id), param_max(id));
    return id == ParamId::slope ? std::round(value) : value;
}

}
