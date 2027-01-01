#pragma once

#include "tempo_divisions.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bandido {

enum class LfoShape : std::uint32_t {
    sine = 0,
    triangle = 1,
    saw = 2,
    square = 3,
    reverse_saw = 4,
    random = 5,
    smooth_random = 6,
    saw_soft = 7,
    reverse_saw_soft = 8,
    square_soft = 9
};

enum class LfoDirection : std::uint32_t {
    negative = 0,
    centered = 1,
    positive = 2
};

constexpr double lfo_soft_edge = 0.12;

inline double smooth_step(double value) noexcept {
    value = std::clamp(value, 0.0, 1.0);
    return value * value * (3.0 - 2.0 * value);
}

inline double soft_saw_wave(double position) noexcept {
    position -= std::floor(position);
    const double linear_end = 1.0 - lfo_soft_edge;
    if (position < linear_end)
        return 2.0 * (position / linear_end) - 1.0;
    return 1.0 - 2.0 * smooth_step((position - linear_end) / lfo_soft_edge);
}

inline double soft_ramp_wave(double position) noexcept {
    return -soft_saw_wave(position);
}

inline double soft_square_wave(double position) noexcept {
    return -std::tanh(3.0 * std::sin(position * 6.28318530717958647692));
}

struct LfoSettings {
    bool enabled = false;
    LfoShape shape = LfoShape::sine;
    double speed_hz = 0.25;
    double strength = 0.5;
    double phase = 0.0;
    LfoDirection direction = LfoDirection::positive;
    bool tempo_sync = false;
    double swing = 0.0;
    std::uint32_t tempo_division = 3;
    bool phase_reset = true;
};

class Lfo {
public:
    Lfo() noexcept {
        random_value_ = random_for_cycle(0);
    }

    void set_stream(std::uint32_t stream) noexcept {
        stream_id_ = stream;
        random_value_ = random_for_cycle(cycle_);
        smooth_value_ = random_value_ * 0.3;
    }

    void set_settings(const LfoSettings& settings) noexcept {
        const LfoShape previous_shape = settings_.shape;
        settings_ = sanitize(settings);
        if (settings_.shape == LfoShape::smooth_random &&
            previous_shape != LfoShape::smooth_random)
            smooth_value_ = random_value_ * 0.3;
        if (!settings_.enabled)
            reset_phase();
    }

    const LfoSettings& settings() const noexcept {
        return settings_;
    }

    void reset_phase() noexcept {
        phase_ = 0.0;
        cycle_ = 0;
        random_value_ = random_for_cycle(0);
        smooth_value_ = random_value_ * 0.3;
    }

    double phase() const noexcept {
        return phase_;
    }

    double advance(std::uint32_t frames, double sample_rate, double tempo) noexcept {
        if (!settings_.enabled)
            return 0.0;
        const double result = modulation();
        double frequency = current_frequency(tempo);
        if (settings_.tempo_sync)
            frequency *= swing_rate_multiplier(cycle_, settings_.swing);
        const double advanced = phase_ + static_cast<double>(frames) / sample_rate * frequency;
        const double cycles = std::floor(advanced);
        phase_ = advanced - cycles;
        if (cycles > 0.0) {
            cycle_ += static_cast<std::uint64_t>(cycles);
            random_value_ = random_for_cycle(cycle_);
        }
        if (settings_.shape == LfoShape::smooth_random) {
            const double target = random_value_ * 0.3;
            const double maximum_delta = static_cast<double>(frames) / sample_rate * (0.6 / 0.08);
            const double difference = target - smooth_value_;
            if (std::abs(difference) <= maximum_delta)
                smooth_value_ = target;
            else
                smooth_value_ += std::copysign(maximum_delta, difference);
        }
        return result;
    }

private:
    static LfoSettings sanitize(const LfoSettings& settings) noexcept {
        LfoSettings result = settings;
        result.speed_hz = std::isfinite(settings.speed_hz)
            ? std::clamp(settings.speed_hz, 0.01, 20.0) : 0.25;
        result.strength = std::isfinite(settings.strength)
            ? std::clamp(settings.strength, 0.0, 1.0) : 0.5;
        result.phase = std::isfinite(settings.phase)
            ? std::clamp(settings.phase, 0.0, 1.0) : 0.0;
        result.tempo_division = std::min(settings.tempo_division, tempo_division_count - 1);
        result.swing = std::isfinite(settings.swing)
            ? std::clamp(settings.swing, 0.0, 1.0) : 0.0;
        result.shape = LfoShape::sine;
        switch (settings.shape) {
            case LfoShape::sine:
            case LfoShape::triangle:
            case LfoShape::saw:
            case LfoShape::square:
            case LfoShape::reverse_saw:
            case LfoShape::random:
            case LfoShape::smooth_random:
            case LfoShape::saw_soft:
            case LfoShape::reverse_saw_soft:
            case LfoShape::square_soft:
                result.shape = settings.shape;
                break;
        }
        result.direction = LfoDirection::positive;
        switch (settings.direction) {
            case LfoDirection::negative:
            case LfoDirection::centered:
            case LfoDirection::positive:
                result.direction = settings.direction;
                break;
        }
        return result;
    }

    double current_frequency(double tempo) const noexcept {
        if (!settings_.tempo_sync)
            return settings_.speed_hz;
        return tempo_division_hz(settings_.tempo_division, tempo);
    }

    double random_for_cycle(std::uint64_t cycle) const noexcept {
        std::uint64_t value = cycle + 0x9e3779b97f4a7c15ULL +
            (static_cast<std::uint64_t>(stream_id_) << 32);
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        value ^= value >> 31;
        return static_cast<double>(value >> 11) * (2.0 / 9007199254740992.0) - 1.0;
    }

    double modulation() const noexcept {
        double position = phase_ + settings_.phase;
        position -= std::floor(position);
        double wave = 0.0;
        switch (settings_.shape) {
            case LfoShape::sine:
                wave = std::sin(position * 6.28318530717958647692);
                break;
            case LfoShape::triangle:
                wave = position < 0.5 ? 4.0 * position - 1.0 : 3.0 - 4.0 * position;
                break;
            case LfoShape::saw:
                wave = 2.0 * position - 1.0;
                break;
            case LfoShape::square:
                wave = position < 0.5 ? -1.0 : 1.0;
                break;
            case LfoShape::reverse_saw:
                wave = 1.0 - 2.0 * position;
                break;
            case LfoShape::random:
                wave = random_value_;
                break;
            case LfoShape::smooth_random:
                wave = smooth_value_;
                break;
            case LfoShape::saw_soft:
                wave = soft_saw_wave(position);
                break;
            case LfoShape::reverse_saw_soft:
                wave = soft_ramp_wave(position);
                break;
            case LfoShape::square_soft:
                wave = soft_square_wave(position);
                break;
        }
        switch (settings_.direction) {
            case LfoDirection::negative:
                return (wave - 1.0) * 0.5;
            case LfoDirection::centered:
                return wave;
            case LfoDirection::positive:
                return (wave + 1.0) * 0.5;
        }
        return 0.0;
    }

    LfoSettings settings_{};
    double phase_ = 0.0;
    std::uint64_t cycle_ = 0;
    std::uint32_t stream_id_ = 0;
    double random_value_ = 0.0;
    double smooth_value_ = 0.0;
};

}
