#pragma once

#include "moog_ladder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace bandido {

struct FilterSettings {
    double cutoff = 1000.0;
    double resonance = 0.1;
    double drive = 0.0;
    double morph = 0.0;
    bool high_slope = true;
};

class FilterEngine {
public:
    void prepare(double sample_rate) noexcept {
        sample_rate_ = std::clamp(std::isfinite(sample_rate) ? sample_rate : 48000.0,
            1.0, 384000.0);
        for (auto& filter : filters_)
            filter.prepare(sample_rate_);
        apply_settings();
    }

    void reset() noexcept {
        for (auto& filter : filters_)
            filter.reset();
    }

    void set_settings(const FilterSettings& settings) noexcept {
        settings_ = sanitize(settings);
        apply_settings();
    }

    const FilterSettings& settings() const noexcept {
        return settings_;
    }

    template <typename T>
    void process(T* left, T* right, std::size_t frames) noexcept {
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (left != nullptr) {
                const double input = std::isfinite(static_cast<double>(left[frame]))
                    ? static_cast<double>(left[frame]) : 0.0;
                left[frame] = static_cast<T>(filters_[0].process(input, settings_.drive));
            }
            if (right != nullptr) {
                const double input = std::isfinite(static_cast<double>(right[frame]))
                    ? static_cast<double>(right[frame]) : 0.0;
                right[frame] = static_cast<T>(filters_[1].process(input, settings_.drive));
            }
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
        result.morph = std::isfinite(settings.morph)
            ? std::clamp(settings.morph, 0.0, 2.0) : 0.0;
        return result;
    }

    void apply_settings() noexcept {
        const auto coefficients = coefficients_for(settings_.morph, settings_.high_slope);
        for (auto& filter : filters_) {
            filter.setCriticalFrequency(settings_.cutoff);
            filter.setResonance(settings_.resonance);
            filter.setCoefficients(coefficients);
        }
    }

    std::array<MoogLadder, 2> filters_{};
    FilterSettings settings_{};
    double sample_rate_ = 48000.0;
};

}
