#include "filter_engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace {

using namespace bandido;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

bool near(double a, double b, double tolerance = 0.000001) {
    return std::abs(a - b) <= tolerance;
}

void check_coefficients(const LadderCoefficients& c, double a, double b, double c_value,
    double d, double e, const char* message) {
    require(near(c.A, a) && near(c.B, b) && near(c.C, c_value) && near(c.D, d) && near(c.E, e),
        message);
}

void test_coefficient_modes() {
    check_coefficients(FilterEngine::coefficients_for(0.0, true), 0, 0, 0, 0, 1,
        "LP24 endpoint");
    check_coefficients(FilterEngine::coefficients_for(1.0, true), 0, 0, 4, -8, 4,
        "BP24 endpoint");
    check_coefficients(FilterEngine::coefficients_for(2.0, true), 1, -4, 6, -4, 1,
        "HP24 endpoint");
    check_coefficients(FilterEngine::coefficients_for(0.0, false), 0, 0, 1, 0, 0,
        "LP12 endpoint");
    check_coefficients(FilterEngine::coefficients_for(1.0, false), 0, 2, -2, 0, 0,
        "BP12 endpoint");
    check_coefficients(FilterEngine::coefficients_for(2.0, false), 1, -2, 1, 0, 0,
        "HP12 endpoint");
    check_coefficients(FilterEngine::coefficients_for(0.5, true), 0, 0, 2, -4, 2.5,
        "LP-BP midpoint");
    check_coefficients(FilterEngine::coefficients_for(1.5, true), 0.5, -2, 5, -6, 2.5,
        "BP-HP midpoint");
    const auto left = FilterEngine::coefficients_for(0.999999, true);
    const auto right = FilterEngine::coefficients_for(1.000001, true);
    require(near(left.A, right.A, 0.00001) && near(left.B, right.B, 0.00001) &&
        near(left.C, right.C, 0.00001) && near(left.D, right.D, 0.00001) &&
        near(left.E, right.E, 0.00001), "morph is continuous at BP");
}

void test_settings_and_silence() {
    FilterEngine engine;
    engine.prepare(48000.0);
    FilterSettings settings;
    settings.cutoff = 100000.0;
    settings.resonance = 2.0;
    settings.drive = -1.0;
    settings.morph = 3.0;
    settings.high_slope = false;
    engine.set_settings(settings);
    require(near(engine.settings().cutoff, 20000.0) && near(engine.settings().resonance, 1.0) &&
        near(engine.settings().drive, 0.0) && near(engine.settings().morph, 2.0) &&
        !engine.settings().high_slope, "settings are clamped");

    settings.cutoff = std::numeric_limits<double>::quiet_NaN();
    settings.resonance = std::numeric_limits<double>::infinity();
    settings.drive = std::numeric_limits<double>::quiet_NaN();
    settings.morph = std::numeric_limits<double>::infinity();
    engine.set_settings(settings);
    require(std::isfinite(engine.settings().cutoff) && std::isfinite(engine.settings().resonance) &&
        std::isfinite(engine.settings().drive) && std::isfinite(engine.settings().morph),
        "non-finite settings have finite fallbacks");

    for (int mode = 0; mode <= 4; ++mode) {
        settings.cutoff = 1000.0;
        settings.resonance = 0.8;
        settings.drive = 1.0;
        settings.morph = mode * 0.5;
        engine.set_settings(settings);
        std::vector<float> left(128, 0.0f);
        std::vector<float> right(128, 0.0f);
        engine.process(left.data(), right.data(), left.size());
        require(std::all_of(left.begin(), left.end(), [](float value) {
            return value == 0.0f && std::isfinite(value);
        }), "silent left channel remains silent and finite");
        require(std::all_of(right.begin(), right.end(), [](float value) {
            return value == 0.0f && std::isfinite(value);
        }), "silent right channel remains silent and finite");
    }
}

std::vector<float> impulse_response(double morph, double drive) {
    FilterEngine engine;
    engine.prepare(48000.0);
    FilterSettings settings;
    settings.cutoff = 1200.0;
    settings.resonance = 0.2;
    settings.drive = drive;
    settings.morph = morph;
    engine.set_settings(settings);
    std::vector<float> output(96, 0.0f);
    output[0] = 0.8f;
    engine.process(output.data(), static_cast<float*>(nullptr), output.size());
    return output;
}

void test_response_drive_and_reset() {
    const auto lp = impulse_response(0.0, 0.0);
    const auto bp = impulse_response(1.0, 0.0);
    const auto hp = impulse_response(2.0, 0.0);
    const auto driven = impulse_response(0.0, 1.0);
    require(lp != hp && lp != bp && bp != hp, "filter modes produce different responses");
    require(lp != driven, "drive changes the response");
    require(std::all_of(driven.begin(), driven.end(), [](float value) {
        return std::isfinite(value);
    }), "driven response remains finite");

    FilterEngine engine;
    engine.prepare(48000.0);
    std::vector<float> left(16, 0.0f);
    std::vector<float> right(16, 0.0f);
    left[0] = 1.0f;
    engine.process(left.data(), right.data(), left.size());
    require(std::any_of(left.begin(), left.end(), [](float value) { return value != 0.0f; }) &&
        std::all_of(right.begin(), right.end(), [](float value) { return value == 0.0f; }),
        "left filter state does not leak into right channel");
    engine.reset();
    std::fill(left.begin(), left.end(), 0.0f);
    right[0] = 1.0f;
    engine.process(left.data(), right.data(), left.size());
    require(std::all_of(left.begin(), left.end(), [](float value) { return value == 0.0f; }) &&
        std::any_of(right.begin(), right.end(), [](float value) { return value != 0.0f; }),
        "reset clears state and right channel is independent");

    left[0] = std::numeric_limits<float>::quiet_NaN();
    right[0] = std::numeric_limits<float>::infinity();
    engine.process(left.data(), right.data(), 1);
    require(std::isfinite(left[0]) && std::isfinite(right[0]),
        "non-finite audio input is sanitized");

    std::vector<double> double_output(8, 0.0);
    double_output[0] = 1.0;
    engine.reset();
    engine.process(double_output.data(), static_cast<double*>(nullptr), double_output.size());
    require(std::any_of(double_output.begin(), double_output.end(), [](double value) {
        return value != 0.0 && std::isfinite(value);
    }), "double processing works");
}

}

int main() {
    test_coefficient_modes();
    test_settings_and_silence();
    test_response_drive_and_reset();
    std::cout << "All Bandido filter tests passed\n";
    return 0;
}
