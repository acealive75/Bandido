#pragma once

#include "lfo.h"
#include "moog_ladder.h"
#include "sequencer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bandido {

enum class DriveMode : std::uint8_t {
    vintage_overdrive = 0,
    tape_saturation = 1,
    soft_clip = 2
};

struct FilterSettings {
    double cutoff = 1000.0;
    double resonance = 0.1;
    double drive = 0.0;
    DriveMode drive_mode = DriveMode::vintage_overdrive;
    double input_volume_db = 0.0;
    double output_volume_db = 0.0;
    double morph = 0.0;
    bool high_slope = true;
};

inline double soft_clip_drive(double input, double amount) noexcept {
    if (!std::isfinite(input))
        return 0.0;
    if (!std::isfinite(amount) || amount <= 0.0)
        return input;
    amount = std::clamp(amount, 0.0, 1.0);
    const double gain = 1.0 + 4.0 * amount;
    const double wet = std::tanh(input * gain) * (1.0 + amount) / gain;
    return input + (wet - input) * amount;
}

inline double vintage_overdrive(double input, double amount) noexcept {
    if (!std::isfinite(input))
        return 0.0;
    if (!std::isfinite(amount) || amount <= 0.0)
        return input;
    amount = std::clamp(amount, 0.0, 1.0);
    const double gain = 1.0 + 5.0 * amount;
    const double bias = 0.18 * amount;
    const double wet = (std::tanh(input * gain + bias) - std::tanh(bias)) *
        (1.0 + 0.8 * amount) / gain;
    return input + (wet - input) * amount;
}

inline double tape_saturation(double input, double amount) noexcept {
    if (!std::isfinite(input))
        return 0.0;
    if (!std::isfinite(amount) || amount <= 0.0)
        return input;
    amount = std::clamp(amount, 0.0, 1.0);
    const double gain = 1.0 + 3.0 * amount;
    const double wet = std::tanh(input * gain) * (1.0 + 0.65 * amount) / gain;
    return input + (wet - input) * amount;
}

inline double apply_drive(double input, double amount, DriveMode mode) noexcept {
    switch (mode) {
        case DriveMode::vintage_overdrive: return vintage_overdrive(input, amount);
        case DriveMode::tape_saturation: return tape_saturation(input, amount);
        default: return soft_clip_drive(input, amount);
    }
}

class FilterEngine {
public:
    FilterEngine() noexcept {
        lfos_[0].set_stream(1);
        lfos_[1].set_stream(2);
        lfos_[2].set_stream(3);
    }

    void prepare(double sample_rate) noexcept {
        sample_rate_ = std::clamp(std::isfinite(sample_rate) ? sample_rate : 48000.0,
            1.0, 384000.0);
        for (auto& filter : filters_)
            filter.prepare(sample_rate_);
        for (auto& lfo : lfos_)
            lfo.reset_phase();
        for (auto& sequencer : sequencers_)
            sequencer.reset_position();
        tape_tone_.fill(0.0);
        apply_settings(settings_);
    }

    void reset() noexcept {
        for (auto& filter : filters_)
            filter.reset();
        for (auto& lfo : lfos_)
            lfo.reset_phase();
        for (auto& sequencer : sequencers_)
            sequencer.reset_position();
        tape_tone_.fill(0.0);
        apply_settings(settings_);
    }

    void set_settings(const FilterSettings& settings) noexcept {
        settings_ = sanitize(settings);
        apply_settings(settings_);
    }

    const FilterSettings& settings() const noexcept {
        return settings_;
    }

    const FilterSettings& effective_settings() const noexcept {
        return effective_settings_;
    }

    void set_lfo_settings(std::size_t index, const LfoSettings& settings) noexcept {
        if (index < lfos_.size())
            lfos_[index].set_settings(settings);
    }

    const LfoSettings& lfo_settings(std::size_t index) const noexcept {
        return lfos_[index < lfos_.size() ? index : 0].settings();
    }

    double lfo_phase(std::size_t index) const noexcept {
        return lfos_[index < lfos_.size() ? index : 0].phase();
    }

    void set_sequencer_settings(std::size_t index, const SequencerSettings& settings) noexcept {
        if (index < sequencers_.size())
            sequencers_[index].set_settings(settings);
    }

    const SequencerSettings& sequencer_settings(std::size_t index) const noexcept {
        return sequencers_[index < sequencers_.size() ? index : 0].settings();
    }

    int sequencer_position(std::size_t index) const noexcept {
        return index < sequencers_.size() ? sequencers_[index].position() : -1;
    }

    void reset_lfo_phases_on_seek() noexcept {
        for (auto& lfo : lfos_) {
            if (lfo.settings().phase_reset)
                lfo.reset_phase();
        }
        for (auto& sequencer : sequencers_) {
            if (sequencer.settings().phase_reset)
                sequencer.reset_position();
        }
    }

    void set_tempo(double tempo) noexcept {
        tempo_ = std::isfinite(tempo) && tempo > 0.0 ? std::clamp(tempo, 20.0, 300.0) : 120.0;
    }

    template <typename T>
    void process(T* left, T* right, std::size_t frames) noexcept {
        bool modulation_active = false;
        for (std::size_t index = 0; index < lfos_.size(); ++index) {
            modulation_active = modulation_active || lfos_[index].settings().enabled ||
                sequencers_[index].settings().enabled;
        }
        if (!modulation_active) {
            apply_settings(settings_);
            process_range(left, right, 0, frames);
            return;
        }
        std::size_t offset = 0;
        while (offset < frames) {
            const std::size_t count = std::min<std::size_t>(16, frames - offset);
            const auto chunk = static_cast<std::uint32_t>(count);
            const double cutoff_modulation =
                lfos_[0].advance(chunk, sample_rate_, tempo_) * lfos_[0].settings().strength +
                sequencers_[0].advance(chunk, sample_rate_, tempo_);
            const double resonance_modulation =
                lfos_[1].advance(chunk, sample_rate_, tempo_) * lfos_[1].settings().strength +
                sequencers_[1].advance(chunk, sample_rate_, tempo_);
            const double morph_modulation =
                lfos_[2].advance(chunk, sample_rate_, tempo_) * lfos_[2].settings().strength +
                sequencers_[2].advance(chunk, sample_rate_, tempo_);
            FilterSettings effective = settings_;
            effective.cutoff = settings_.cutoff * std::pow(2.0, cutoff_modulation * 4.0);
            effective.resonance = settings_.resonance + resonance_modulation;
            effective.morph = settings_.morph + morph_modulation * 2.0;
            apply_settings(effective);
            process_range(left, right, offset, count);
            offset += count;
        }
    }

    static LadderCoefficients coefficients_for(double morph, bool high_slope) noexcept {
        morph = std::isfinite(morph) ? std::clamp(morph, 0.0, 2.0) : 0.0;
        const auto lp = high_slope ? MoogLadder::makeLoPass24() : MoogLadder::makeLoPass12();
        const auto bp = high_slope ? MoogLadder::makeBandPass24() : MoogLadder::makeBandPass12();
        const auto hp = high_slope ? MoogLadder::makeHiPass24() : MoogLadder::makeHiPass12();
        if (morph <= 1.0)
            return mix(lp, bp, morph);
        return mix(bp, hp, morph - 1.0);
    }

private:
    static LadderCoefficients mix(const LadderCoefficients& a,
        const LadderCoefficients& b, double amount) noexcept {
        const double t = std::clamp(amount, 0.0, 1.0);
        return {
            a.A + (b.A - a.A) * t,
            a.B + (b.B - a.B) * t,
            a.C + (b.C - a.C) * t,
            a.D + (b.D - a.D) * t,
            a.E + (b.E - a.E) * t
        };
    }

    FilterSettings sanitize(const FilterSettings& settings) const noexcept {
        FilterSettings result = settings;
        const double max_cutoff = std::max(1.0,
            std::min(20000.0, 0.45 * sample_rate_));
        const double min_cutoff = std::min(20.0, max_cutoff);
        result.cutoff = std::clamp(std::isfinite(settings.cutoff)
            ? settings.cutoff : 1000.0, min_cutoff, max_cutoff);
        result.resonance = std::isfinite(settings.resonance)
            ? std::clamp(settings.resonance, 0.0, 1.0) : 0.1;
        result.drive = std::isfinite(settings.drive)
            ? std::clamp(settings.drive, 0.0, 1.0) : 0.0;
        if (result.drive_mode != DriveMode::vintage_overdrive &&
            result.drive_mode != DriveMode::tape_saturation &&
            result.drive_mode != DriveMode::soft_clip)
            result.drive_mode = DriveMode::vintage_overdrive;
        result.input_volume_db = std::isfinite(settings.input_volume_db)
            ? std::clamp(settings.input_volume_db, -60.0, 12.0) : 0.0;
        result.output_volume_db = std::isfinite(settings.output_volume_db)
            ? std::clamp(settings.output_volume_db, -60.0, 12.0) : 0.0;
        result.morph = std::isfinite(settings.morph)
            ? std::clamp(settings.morph, 0.0, 2.0) : 0.0;
        return result;
    }

    void apply_settings(const FilterSettings& settings) noexcept {
        effective_settings_ = sanitize(settings);
        input_gain_ = std::pow(10.0, effective_settings_.input_volume_db / 20.0);
        output_gain_ = std::pow(10.0, effective_settings_.output_volume_db / 20.0);
        const bool tape_active = effective_settings_.drive_mode == DriveMode::tape_saturation &&
            effective_settings_.drive > 0.0;
        if (!tape_active)
            tape_tone_.fill(0.0);
        const double tape_cutoff = std::min(20000.0 - 14000.0 * effective_settings_.drive,
            0.45 * sample_rate_);
        tape_tone_coefficient_ = 1.0 - std::exp(-6.283185307179586 * tape_cutoff / sample_rate_);
        const auto coefficients = coefficients_for(effective_settings_.morph,
            effective_settings_.high_slope);
        for (auto& filter : filters_) {
            filter.setCriticalFrequency(effective_settings_.cutoff);
            filter.setResonance(effective_settings_.resonance);
            filter.setCoefficients(coefficients);
        }
    }

    template <typename T>
    void process_range(T* left, T* right, std::size_t offset, std::size_t frames) noexcept {
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const std::size_t index = offset + frame;
            if (left != nullptr) {
                const double input = std::isfinite(static_cast<double>(left[index]))
                    ? static_cast<double>(left[index]) : 0.0;
                double driven = apply_drive(input * input_gain_, effective_settings_.drive,
                    effective_settings_.drive_mode);
                if (effective_settings_.drive_mode == DriveMode::tape_saturation &&
                    effective_settings_.drive > 0.0) {
                    tape_tone_[0] += tape_tone_coefficient_ * (driven - tape_tone_[0]);
                    driven = tape_tone_[0];
                }
                const double filtered = filters_[0].process(driven);
                left[index] = static_cast<T>(filtered * output_gain_);
            }
            if (right != nullptr) {
                const double input = std::isfinite(static_cast<double>(right[index]))
                    ? static_cast<double>(right[index]) : 0.0;
                double driven = apply_drive(input * input_gain_, effective_settings_.drive,
                    effective_settings_.drive_mode);
                if (effective_settings_.drive_mode == DriveMode::tape_saturation &&
                    effective_settings_.drive > 0.0) {
                    tape_tone_[1] += tape_tone_coefficient_ * (driven - tape_tone_[1]);
                    driven = tape_tone_[1];
                }
                const double filtered = filters_[1].process(driven);
                right[index] = static_cast<T>(filtered * output_gain_);
            }
        }
    }

    std::array<MoogLadder, 2> filters_{};
    std::array<Lfo, 3> lfos_{};
    std::array<Sequencer, 3> sequencers_{};
    FilterSettings settings_{};
    FilterSettings effective_settings_{};
    double input_gain_ = 1.0;
    double output_gain_ = 1.0;
    std::array<double, 2> tape_tone_{};
    double tape_tone_coefficient_ = 0.0;
    double sample_rate_ = 48000.0;
    double tempo_ = 120.0;
};

}
