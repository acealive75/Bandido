#pragma once

#include "tempo_divisions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bandido {

constexpr std::size_t sequencer_step_count = 8;

struct SequencerSettings {
    bool enabled = false;
    double speed_hz = 0.25;
    bool tempo_sync = false;
    std::uint32_t tempo_division = 3;
    bool phase_reset = true;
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
        const double result = settings_.steps[position_];
        const double frequency = settings_.tempo_sync
            ? tempo_division_hz(settings_.tempo_division, tempo)
            : settings_.speed_hz;
        progress_ += static_cast<double>(frames) / sample_rate * frequency;
        const double whole_steps = std::floor(progress_);
        if (whole_steps > 0.0) {
            const auto count = static_cast<std::uint64_t>(whole_steps);
            position_ = static_cast<int>((static_cast<std::uint64_t>(position_) + count) %
                sequencer_step_count);
            progress_ -= whole_steps;
        }
        return result;
    }

private:
    static SequencerSettings sanitize(const SequencerSettings& settings) noexcept {
        SequencerSettings result = settings;
        result.speed_hz = std::isfinite(settings.speed_hz)
            ? std::clamp(settings.speed_hz, 0.01, 20.0) : 0.25;
        result.tempo_division = std::min(settings.tempo_division, tempo_division_count - 1);
        for (std::size_t index = 0; index < sequencer_step_count; ++index) {
            result.steps[index] = std::isfinite(settings.steps[index])
                ? std::clamp(settings.steps[index], 0.0, 1.0) : 0.0;
        }
        return result;
    }

    SequencerSettings settings_{};
    int position_ = 0;
    double progress_ = 0.0;
};

}
