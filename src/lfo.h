#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bandido {

enum class LfoShape : std::uint32_t {
    sine = 0,
    triangle = 1,
    saw = 2,
    square = 3
};

enum class LfoDirection : std::uint32_t {
    negative = 0,
    centered = 1,
    positive = 2
};

struct LfoSettings {
    bool enabled = false;
    LfoShape shape = LfoShape::sine;
    double speed_hz = 0.25;
    double strength = 0.5;
    double phase = 0.0;
    LfoDirection direction = LfoDirection::positive;
    bool tempo_sync = false;
    std::uint32_t tempo_division = 3;
    bool phase_reset = true;
};

class Lfo {
public:
    void set_settings(const LfoSettings& settings) noexcept {
        settings_ = sanitize(settings);
        if (!settings_.enabled)
            phase_ = 0.0;
    }

    const LfoSettings& settings() const noexcept {
        return settings_;
    }

    void reset_phase() noexcept {
        phase_ = 0.0;
    }

    double phase() const noexcept {
        return phase_;
    }

    double advance(std::uint32_t frames, double sample_rate, double tempo) noexcept {
        if (!settings_.enabled)
            return 0.0;
        const double result = modulation();
        const double frequency = current_frequency(tempo);
        phase_ += static_cast<double>(frames) / sample_rate * frequency;
        phase_ -= std::floor(phase_);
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
        result.tempo_division = std::min(settings.tempo_division, 8u);
        result.shape = LfoShape::sine;
        switch (settings.shape) {
            case LfoShape::sine:
            case LfoShape::triangle:
            case LfoShape::saw:
            case LfoShape::square:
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
        static constexpr double beats[] = {4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 8.0, 12.0, 16.0};
        const double bpm = std::isfinite(tempo) && tempo > 0.0 ? tempo : 120.0;
        return bpm / 60.0 / beats[settings_.tempo_division];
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
};

}
