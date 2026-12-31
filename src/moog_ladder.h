#pragma once

#include <algorithm>
#include <array>
#include <cmath>

struct LadderCoefficients {
    double A = 0.0;
    double B = 0.0;
    double C = 0.0;
    double D = 0.0;
    double E = 0.0;
};

struct MoogLadder {
    MoogLadder() {
        setCoefficients(makeLoPass24());
        setCriticalFrequency(1000.0);
    }

    explicit MoogLadder(double sampleRate) : Fs(std::max(1.0, sampleRate)) {
        setCoefficients(makeLoPass24());
        setCriticalFrequency(1000.0);
    }

    void prepare(double sampleRate) {
        Fs = std::max(1.0, sampleRate);
        reset();
        setCriticalFrequency(criticalFrequency);
    }

    void reset() {
        for (auto& component : components)
            component.reset();
        pathE = 0.0;
    }

    double process(double input, double drive = 0.0) {
        const auto [A, B, C, D, E] = currentCoefficients;
        const double amount = std::clamp(drive, 0.0, 1.0);
        const double drivenInput = input * (1.0 + amount);
        const auto feed = 4.0 * currentResonance *
            (pathE - std::tanh(drivenInput * 0.5));
        const auto pathA = drivenInput - feed;
        const auto pathB = components[0].process(pathA);
        const auto pathC = components[1].process(pathB);
        const auto pathD = components[2].process(pathC);
        pathE = components[3].process(pathD);
        const double output = (pathA * A) + (pathB * B) + (pathC * C) +
            (pathD * D) + (pathE * E);
        return output / (1.0 + 0.5 * amount);
    }

    void setCoefficients(const LadderCoefficients& coefficients) noexcept {
        currentCoefficients = coefficients;
    }

    void setCriticalFrequency(double frequency) {
        calculateOmega(frequency);
        for (auto& component : components)
            component.calculateG(omega);
    }

    void setResonance(double resonance) {
        res = std::clamp(resonance, 0.0, 1.0);
        currentResonance = res * (1.0029 + (0.0526 * omega) -
            (0.0926 * std::pow(omega, 2.0)) + (0.0218 * std::pow(omega, 3.0)));
    }

    static LadderCoefficients makeLoPass12() noexcept {
        return {0.0, 0.0, 1.0, 0.0, 0.0};
    }

    static LadderCoefficients makeLoPass24() noexcept {
        return {0.0, 0.0, 0.0, 0.0, 1.0};
    }

    static LadderCoefficients makeBandPass12() noexcept {
        return {0.0, 2.0, -2.0, 0.0, 0.0};
    }

    static LadderCoefficients makeBandPass24() noexcept {
        return {0.0, 0.0, 4.0, -8.0, 4.0};
    }

    static LadderCoefficients makeHiPass12() noexcept {
        return {1.0, -2.0, 1.0, 0.0, 0.0};
    }

    static LadderCoefficients makeHiPass24() noexcept {
        return {1.0, -4.0, 6.0, -4.0, 1.0};
    }

private:
    struct MoogComponent {
        double process(double input) {
            return feedback(feedforward(input));
        }

        void calculateG(double value) noexcept {
            g = (0.9892 * value) - (0.4342 * std::pow(value, 2.0)) +
                (0.1381 * std::pow(value, 3.0)) - (0.0202 * std::pow(value, 4.0));
        }

        void reset() noexcept {
            y1 = 0.0;
            x1 = 0.0;
        }

    private:
        double feedforward(double input) noexcept {
            const auto zero = a * input + b * x1;
            x1 = input;
            return zero;
        }

        double feedback(double input) noexcept {
            y1 = g * (input - y1) + y1;
            if (std::abs(y1) < 1.0e-20)
                y1 = 0.0;
            return y1;
        }

        double a = 1.0 / 1.3;
        double b = 0.3 / 1.3;
        double y1 = 0.0;
        double x1 = 0.0;
        double g = 0.0;
    };

    void calculateOmega(double frequency) {
        criticalFrequency = std::clamp(frequency, 0.0, 0.45 * Fs);
        omega = 2.0 * Pi * criticalFrequency / Fs;
        setResonance(res);
    }

    static constexpr double Pi = 3.14159265358979323846;
    LadderCoefficients currentCoefficients{};
    std::array<MoogComponent, 4> components{};
    double Fs = 44100.0;
    double omega = 0.0;
    double criticalFrequency = 1000.0;
    double currentResonance = 0.0;
    double res = 0.0;
    double pathE = 0.0;
};
