#pragma once

#include "tempo_divisions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bandido {

constexpr std::size_t sequencer_step_count = 8;

enum class SequencerGlide : std::uint32_t {
    off = 0,
    slow = 1,
    med = 2,
    fast = 3
};

struct SequencerSettings {
    bool enabled = false;
    double speed_hz = 0.25;
    bool tempo_sync = false;
    double swing = 0.0;
    std::uint32_t tempo_division = 3;
    bool phase_reset = true;
    SequencerGlide glide = SequencerGlide::off;
    std::array<double, sequencer_step_count> steps{};
};

class Sequencer {
public:
    void set_settings(const SequencerSettings& settings) noexcept {
        const bool was_enabled = settings_.enabled;
        settings_ = sanitize(settings);
        if (!settings_.enabled || (!was_enabled && settings_.enabled))
            reset_position();
    }

    const SequencerSettings& settings() const noexcept {
        return settings_;
    }

    void reset_position() noexcept {
        position_ = 0;
        progress_ = 0.0;
        current_value_ = settings_.steps[0];
    }

    int position() const noexcept {
        return settings_.enabled ? position_ : -1;
    }

    double progress() const noexcept {
        return progress_;
    }

    double advance(std::uint32_t frames, double sample_rate, double tempo) noexcept {
        if (!settings_.enabled)
            return 0.0;
        if (frames == 0) {
            if (settings_.glide == SequencerGlide::off)
                current_value_ = settings_.steps[position_];
            return current_value_;
        }
        const double result = settings_.glide == SequencerGlide::off
            ? settings_.steps[position_] : current_value_;
        if (settings_.glide == SequencerGlide::off)
            current_value_ = result;
        double frequency = settings_.tempo_sync
            ? tempo_division_hz(settings_.tempo_division, tempo)
            : settings_.speed_hz;
        if (settings_.tempo_sync)
            frequency *= swing_rate_multiplier(static_cast<std::uint64_t>(position_), settings_.swing);
        progress_ += static_cast<double>(frames) / sample_rate * frequency;
        const double whole_steps = std::floor(progress_);
        if (whole_steps > 0.0) {
            const auto count = static_cast<std::uint64_t>(whole_steps);
            position_ = static_cast<int>((static_cast<std::uint64_t>(position_) + count) %
                sequencer_step_count);
            progress_ -= whole_steps;
        }
        if (settings_.glide != SequencerGlide::off) {
            const double target = settings_.steps[position_];
            const double maximum_delta = static_cast<double>(frames) /
                (sample_rate * glide_seconds(settings_.glide));
            const double difference = target - current_value_;
            if (std::abs(difference) <= maximum_delta)
                current_value_ = target;
            else
                current_value_ += std::copysign(maximum_delta, difference);
        }
        return result;
    }

private:
    static double glide_seconds(SequencerGlide glide) noexcept {
        switch (glide) {
            case SequencerGlide::slow: return 0.4;
            case SequencerGlide::med: return 0.2;
            case SequencerGlide::fast: return 0.08;
            case SequencerGlide::off: return 0.0;
        }
        return 0.0;
    }

    static SequencerSettings sanitize(const SequencerSettings& settings) noexcept {
        SequencerSettings result = settings;
        result.speed_hz = std::isfinite(settings.speed_hz)
            ? std::clamp(settings.speed_hz, 0.01, 20.0) : 0.25;
        result.tempo_division = std::min(settings.tempo_division, tempo_division_count - 1);
        result.swing = std::isfinite(settings.swing)
            ? std::clamp(settings.swing, 0.0, 1.0) : 0.0;
        result.glide = SequencerGlide::off;
        switch (settings.glide) {
            case SequencerGlide::off:
            case SequencerGlide::slow:
            case SequencerGlide::med:
            case SequencerGlide::fast:
                result.glide = settings.glide;
                break;
        }
        for (std::size_t index = 0; index < sequencer_step_count; ++index) {
            result.steps[index] = std::isfinite(settings.steps[index])
                ? std::clamp(settings.steps[index], 0.0, 1.0) : 0.0;
        }
        return result;
    }

    SequencerSettings settings_{};
    int position_ = 0;
    double progress_ = 0.0;
    double current_value_ = 0.0;
};

}
