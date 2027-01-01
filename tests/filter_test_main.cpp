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
    settings.drive_mode = static_cast<DriveMode>(99);
    settings.input_volume_db = -120.0;
    settings.output_volume_db = -120.0;
    settings.morph = 3.0;
    settings.high_slope = false;
    engine.set_settings(settings);
    require(near(engine.settings().cutoff, 20000.0) && near(engine.settings().resonance, 1.0) &&
        near(engine.settings().drive, 0.0) && near(engine.settings().input_volume_db, -60.0) &&
        near(engine.settings().output_volume_db, -60.0) &&
        near(engine.settings().morph, 2.0) && !engine.settings().high_slope,
        "settings are clamped");
    require(engine.settings().drive_mode == DriveMode::vintage_overdrive,
        "invalid drive mode falls back to filter drive");

    settings.cutoff = std::numeric_limits<double>::quiet_NaN();
    settings.resonance = std::numeric_limits<double>::infinity();
    settings.drive = std::numeric_limits<double>::quiet_NaN();
    settings.input_volume_db = std::numeric_limits<double>::quiet_NaN();
    settings.output_volume_db = std::numeric_limits<double>::quiet_NaN();
    settings.morph = std::numeric_limits<double>::infinity();
    engine.set_settings(settings);
    require(std::isfinite(engine.settings().cutoff) && std::isfinite(engine.settings().resonance) &&
        std::isfinite(engine.settings().drive) &&
        near(engine.settings().input_volume_db, 0.0) &&
        near(engine.settings().output_volume_db, 0.0) && std::isfinite(engine.settings().morph),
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

std::vector<float> impulse_response(double morph, double drive, double output_volume_db = 0.0,
    double input_volume_db = 0.0, double resonance = 0.2,
    DriveMode drive_mode = DriveMode::soft_clip) {
    FilterEngine engine;
    engine.prepare(48000.0);
    FilterSettings settings;
    settings.cutoff = 1200.0;
    settings.resonance = resonance;
    settings.drive = drive;
    settings.drive_mode = drive_mode;
    settings.input_volume_db = input_volume_db;
    settings.output_volume_db = output_volume_db;
    settings.morph = morph;
    engine.set_settings(settings);
    std::vector<float> output(96, 0.0f);
    output[0] = 0.8f;
    engine.process(output.data(), static_cast<float*>(nullptr), output.size());
    return output;
}

void test_drive_saturation() {
    for (const double input : {-1.0, -0.1, 0.0, 0.1, 1.0}) {
        require(near(soft_clip_drive(input, 0.0), input),
            "zero drive is an exact bypass");
    }
    const double quiet = soft_clip_drive(0.1, 1.0);
    const double loud = soft_clip_drive(1.0, 1.0);
    require(quiet > 0.17 && quiet < 0.20,
        "full drive clearly lifts low-level material");
    require(loud > 0.39 && loud < 0.41,
        "full drive produces strong soft clipping");
    require(soft_clip_drive(1.0, 1.0) - soft_clip_drive(0.5, 1.0) < 0.05,
        "full drive strongly compresses peak differences");
    require(std::abs(soft_clip_drive(1.0, 0.5) - 1.0) > 0.2,
        "mid drive is already clearly audible");
    require(near(soft_clip_drive(-0.1, 1.0), -quiet),
        "drive saturation is symmetric");
    require(near(soft_clip_drive(0.25, 2.0), soft_clip_drive(0.25, 1.0)),
        "drive amount is clamped");
    require(soft_clip_drive(std::numeric_limits<double>::infinity(), 1.0) == 0.0,
        "non-finite drive input is sanitized");
    require(impulse_response(0.0, 0.0, 0.0, 0.0, 0.0) !=
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0),
        "drive changes the sound even without resonance");
}

void test_drive_modes() {
    for (const DriveMode mode : {DriveMode::vintage_overdrive, DriveMode::tape_saturation}) {
        require(near(apply_drive(0.75, 0.0, mode), 0.75),
            "every drive mode has an exact zero-drive bypass");
    }
    const double vintage_positive = vintage_overdrive(1.0, 1.0);
    const double vintage_negative = vintage_overdrive(-1.0, 1.0);
    require(vintage_positive > 0.0 && vintage_negative < 0.0 &&
        std::abs(vintage_positive + vintage_negative) > 0.05,
        "vintage overdrive uses asymmetric saturation");
    require(near(vintage_overdrive(0.0, 1.0), 0.0),
        "vintage bias does not create DC at silence");
    require(!near(vintage_overdrive(0.25, 0.8), soft_clip_drive(0.25, 0.8)) &&
        !near(tape_saturation(0.25, 0.8), soft_clip_drive(0.25, 0.8)),
        "vintage and tape have distinct drive curves");
    require(impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::soft_clip) !=
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::vintage_overdrive) &&
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::soft_clip) !=
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::tape_saturation) &&
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::vintage_overdrive) !=
        impulse_response(0.0, 1.0, 0.0, 0.0, 0.0, DriveMode::tape_saturation),
        "all three drive modes sound different without resonance");

    const auto high_frequency_rms = [](DriveMode mode) {
        FilterEngine engine;
        engine.prepare(48000.0);
        FilterSettings settings;
        settings.cutoff = 20000.0;
        settings.resonance = 0.0;
        settings.drive = 1.0;
        settings.drive_mode = mode;
        engine.set_settings(settings);
        std::vector<float> samples(512);
        for (std::size_t index = 0; index < samples.size(); ++index) {
            samples[index] = static_cast<float>(0.5 *
                std::sin(6.283185307179586 * 10000.0 * index / 48000.0));
        }
        engine.process(samples.data(), static_cast<float*>(nullptr), samples.size());
        double energy = 0.0;
        for (std::size_t index = 256; index < samples.size(); ++index)
            energy += samples[index] * samples[index];
        return std::sqrt(energy / 256.0);
    };
    require(high_frequency_rms(DriveMode::tape_saturation) <
        high_frequency_rms(DriveMode::soft_clip),
        "tape saturation darkens high-frequency material");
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

    const auto attenuated = impulse_response(0.0, 0.0, -6.0);
    const auto boosted = impulse_response(0.0, 0.0, 12.0);
    const double attenuation = std::pow(10.0, -6.0 / 20.0);
    const double boost = std::pow(10.0, 12.0 / 20.0);
    for (std::size_t index = 0; index < lp.size(); ++index) {
        require(near(attenuated[index], lp[index] * attenuation) &&
            near(boosted[index], lp[index] * boost),
            "output volume applies post-filter gain in dB");
    }
    const auto linear_lp = impulse_response(0.0, 0.0, 0.0, 0.0, 0.0);
    const auto input_attenuated = impulse_response(0.0, 0.0, 0.0, -6.0, 0.0);
    for (std::size_t index = 0; index < lp.size(); ++index) {
        require(near(input_attenuated[index], linear_lp[index] * attenuation),
            "input volume applies exact pre-filter gain in the linear case");
    }
    require(impulse_response(0.0, 1.0, 0.0, -6.0) !=
        impulse_response(0.0, 1.0, -6.0, 0.0),
        "input gain precedes drive while output gain follows it");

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

void test_lfo_waveforms_directions_and_tempo() {
    Lfo lfo;
    require(lfo.advance(32, 1000.0, 120.0) == 0.0 && lfo.phase() == 0.0,
        "disabled LFO is silent and does not advance");

    LfoSettings settings;
    settings.enabled = true;
    settings.speed_hz = 1.0;
    settings.strength = 1.0;
    settings.direction = LfoDirection::centered;
    lfo.set_settings(settings);
    require(near(lfo.advance(250, 1000.0, 120.0), 0.0) && near(lfo.phase(), 0.25),
        "LFO returns current phase before advancing");
    require(near(lfo.advance(0, 1000.0, 120.0), 1.0),
        "sine reaches positive maximum at quarter phase");

    settings.phase = 0.0;
    settings.direction = LfoDirection::positive;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), 0.5),
        "positive direction maps bipolar wave to zero through one");
    settings.direction = LfoDirection::negative;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), -0.5),
        "negative direction maps bipolar wave to minus one through zero");

    settings.direction = LfoDirection::centered;
    settings.phase = 0.25;
    settings.shape = LfoShape::triangle;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), 0.0), "triangle shape is correct");
    settings.phase = 0.5;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), 1.0), "triangle peaks at half phase");
    settings.shape = LfoShape::saw;
    settings.phase = 0.25;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), -0.5), "saw shape is correct");
    settings.shape = LfoShape::square;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), -1.0), "square first half is negative");
    settings.phase = 0.5;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), 1.0), "square second half is positive");

    settings.shape = LfoShape::reverse_saw;
    settings.phase = 0.25;
    lfo.set_settings(settings);
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), 0.5), "ramp falls from positive to negative");

    settings.shape = LfoShape::random;
    settings.phase = 0.0;
    lfo.set_stream(42);
    lfo.set_settings(settings);
    lfo.reset_phase();
    const double first_random = lfo.advance(0, 1000.0, 120.0);
    require(first_random >= -1.0 && first_random <= 1.0, "random stays in bipolar range");
    lfo.advance(1000, 1000.0, 120.0);
    const double second_random = lfo.advance(0, 1000.0, 120.0);
    require(!near(first_random, second_random), "random changes between cycles");
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), first_random),
        "random reset reproduces the first value");
    lfo.advance(1000, 1000.0, 120.0);
    require(near(lfo.advance(0, 1000.0, 120.0), second_random),
        "random reset reproduces the sequence");
    lfo.set_stream(43);
    lfo.reset_phase();
    require(!near(lfo.advance(0, 1000.0, 120.0), first_random),
        "random streams are independent");

    settings.shape = LfoShape::smooth_random;
    lfo.set_stream(42);
    lfo.set_settings(settings);
    lfo.reset_phase();
    const double first_smooth = lfo.advance(0, 1000.0, 120.0);
    require(std::abs(first_smooth) <= 0.3, "smooth random starts within thirty percent");
    lfo.advance(980, 1000.0, 120.0);
    lfo.advance(20, 1000.0, 120.0);
    const double second_smooth = lfo.advance(0, 1000.0, 120.0);
    require(std::abs(second_smooth) <= 0.3 &&
        std::abs(second_smooth - first_smooth) <= 0.1500001,
        "smooth random uses bounded targets and gentle glide");
    lfo.reset_phase();
    require(near(lfo.advance(0, 1000.0, 120.0), first_smooth),
        "smooth random reset is reproducible");

    settings.shape = LfoShape::sine;
    settings.phase = 0.0;
    settings.tempo_sync = true;
    settings.tempo_division = 3;
    lfo.set_settings(settings);
    lfo.reset_phase();
    lfo.advance(125, 1000.0, 120.0);
    require(near(lfo.phase(), 0.5), "1/8 tempo sync runs at 4 Hz at 120 BPM");

    const double long_division_phases[6] = {
        0.03125, 0.02083333333333333, 0.015625, 0.0078125, 0.00390625, 0.001953125
    };
    for (std::uint32_t index = 0; index < 6; ++index) {
        settings.tempo_division = 6 + index;
        lfo.set_settings(settings);
        lfo.reset_phase();
        lfo.advance(125, 1000.0, 120.0);
        require(near(lfo.phase(), long_division_phases[index]),
            "long tempo divisions use their defined beat lengths");
    }
    settings.tempo_division = 99;
    lfo.set_settings(settings);
    require(lfo.settings().tempo_division == 11, "tempo division clamps to 32/1");
    require(tempo_division_ui_count == 11 && tempo_division_ui_order[0] == 11,
        "32/1 is the longest selectable division");
    for (std::uint32_t index = 0; index < tempo_division_ui_count; ++index)
        require(tempo_division_ui_order[index] != 7, "3/1 is excluded from the selection ring");
}

void test_swing_timing() {
    Lfo lfo;
    LfoSettings settings;
    settings.enabled = true;
    settings.tempo_sync = true;
    settings.tempo_division = 2;
    lfo.set_settings(settings);
    lfo.reset_phase();
    lfo.advance(250, 1000.0, 120.0);
    require(near(lfo.phase(), 0.5), "zero swing keeps equal LFO intervals");

    settings.swing = 1.0;
    lfo.set_settings(settings);
    lfo.reset_phase();
    lfo.advance(250, 1000.0, 120.0);
    require(near(lfo.phase(), 1.0 / 3.0), "swing lengthens the first LFO interval");
    lfo.advance(500, 1000.0, 120.0);
    lfo.advance(125, 1000.0, 120.0);
    require(near(lfo.phase(), 0.5), "swing shortens the second LFO interval");

    Sequencer sequencer;
    SequencerSettings sequencer_settings;
    sequencer_settings.enabled = true;
    sequencer_settings.tempo_sync = true;
    sequencer_settings.tempo_division = 2;
    sequencer_settings.swing = 1.0;
    sequencer.set_settings(sequencer_settings);
    sequencer.reset_position();
    sequencer.advance(250, 1000.0, 120.0);
    require(near(sequencer.progress(), 1.0 / 3.0), "swing lengthens the first sequencer step");
    sequencer.advance(500, 1000.0, 120.0);
    sequencer.advance(125, 1000.0, 120.0);
    require(sequencer.position() == 1 && near(sequencer.progress(), 0.5),
        "swing shortens the second sequencer step");
}

void test_effective_modulation_and_seek_reset() {
    FilterEngine engine;
    engine.prepare(1000.0);
    FilterSettings base;
    base.cutoff = 100.0;
    base.resonance = 0.5;
    base.morph = 1.0;
    engine.set_settings(base);
    std::vector<float> left(64, 0.0f);
    std::vector<float> right(64, 0.0f);
    engine.process(left.data(), right.data(), left.size());
    require(near(engine.effective_settings().cutoff, 100.0) &&
        near(engine.effective_settings().resonance, 0.5) &&
        near(engine.effective_settings().morph, 1.0),
        "disabled LFOs leave effective settings at base values");

    LfoSettings cutoff_lfo;
    cutoff_lfo.enabled = true;
    cutoff_lfo.shape = LfoShape::square;
    cutoff_lfo.direction = LfoDirection::positive;
    cutoff_lfo.strength = 0.5;
    cutoff_lfo.phase = 0.5;
    engine.set_lfo_settings(0, cutoff_lfo);
    LfoSettings resonance_lfo = cutoff_lfo;
    resonance_lfo.strength = 0.25;
    engine.set_lfo_settings(1, resonance_lfo);
    LfoSettings morph_lfo = cutoff_lfo;
    engine.set_lfo_settings(2, morph_lfo);
    engine.process(left.data(), right.data(), 16);
    require(near(engine.effective_settings().cutoff, 400.0),
        "cutoff modulation uses two to the modulation times strength times four");
    require(near(engine.effective_settings().resonance, 0.75),
        "resonance modulation adds strength-scaled LFO value");
    require(near(engine.effective_settings().morph, 2.0),
        "morph modulation adds twice the strength-scaled LFO value");
    require(near(engine.settings().cutoff, 100.0) &&
        near(engine.settings().resonance, 0.5) && near(engine.settings().morph, 1.0),
        "modulation never changes base settings");
    require(engine.lfo_phase(0) > 0.0 && engine.lfo_phase(1) > 0.0 &&
        engine.lfo_phase(2) > 0.0, "all enabled engine LFOs advance during processing");

    cutoff_lfo.phase_reset = true;
    resonance_lfo.phase_reset = false;
    morph_lfo.phase_reset = false;
    engine.set_lfo_settings(0, cutoff_lfo);
    engine.set_lfo_settings(1, resonance_lfo);
    engine.set_lfo_settings(2, morph_lfo);
    const double resonance_phase = engine.lfo_phase(1);
    const double morph_phase = engine.lfo_phase(2);
    engine.reset_lfo_phases_on_seek();
    require(near(engine.lfo_phase(0), 0.0) && near(engine.lfo_phase(1), resonance_phase) &&
        near(engine.lfo_phase(2), morph_phase) && near(engine.lfo_settings(0).phase, 0.5),
        "seek resets only enabled phase pointers and preserves phase offsets");

    engine.reset();
    require(near(engine.lfo_phase(0), 0.0) && near(engine.lfo_phase(1), 0.0) &&
        near(engine.lfo_phase(2), 0.0), "full reset clears all three LFO phase pointers");
}

void test_sequencer_timing_and_modulation() {
    Sequencer sequencer;
    SequencerSettings settings;
    settings.enabled = true;
    settings.speed_hz = 2.0;
    for (std::size_t index = 0; index < sequencer_step_count; ++index)
        settings.steps[index] = static_cast<double>(index) / 7.0;
    sequencer.set_settings(settings);
    require(sequencer.position() == 0 && near(sequencer.advance(0, 1000.0, 120.0), 0.0),
        "sequencer starts at step one");
    sequencer.advance(500, 1000.0, 120.0);
    require(sequencer.position() == 1 &&
        near(sequencer.advance(0, 1000.0, 120.0), 1.0 / 7.0),
        "free speed advances one step");
    for (int index = 0; index < 7; ++index)
        sequencer.advance(500, 1000.0, 120.0);
    require(sequencer.position() == 0, "sequencer wraps after eight steps");

    settings.tempo_sync = true;
    settings.tempo_division = 3;
    sequencer.set_settings(settings);
    sequencer.reset_position();
    sequencer.advance(250, 1000.0, 120.0);
    require(sequencer.position() == 1, "1/8 sets the sequencer step length at 120 BPM");
    settings.tempo_division = 9;
    sequencer.set_settings(settings);
    sequencer.reset_position();
    sequencer.advance(1000, 1000.0, 120.0);
    require(sequencer.position() == 0 && near(sequencer.progress(), 0.0625),
        "8/1 uses 32 beats per sequencer step");
    settings.tempo_division = 10;
    sequencer.set_settings(settings);
    sequencer.reset_position();
    sequencer.advance(1000, 1000.0, 120.0);
    require(sequencer.position() == 0 && near(sequencer.progress(), 0.03125),
        "16/1 uses 64 beats per sequencer step");
    settings.tempo_division = 11;
    sequencer.set_settings(settings);
    sequencer.reset_position();
    sequencer.advance(1000, 1000.0, 120.0);
    require(sequencer.position() == 0 && near(sequencer.progress(), 0.015625),
        "32/1 uses 128 beats per sequencer step");
    settings.tempo_division = 99;
    sequencer.set_settings(settings);
    require(sequencer.settings().tempo_division == 11, "sequencer division clamps to 32/1");

    settings.tempo_sync = false;
    settings.speed_hz = 1.0;
    settings.steps.fill(0.0);
    settings.steps[1] = 1.0;
    const SequencerGlide glide_modes[3] = {
        SequencerGlide::slow, SequencerGlide::med, SequencerGlide::fast
    };
    const double glide_expected[3] = {0.05, 0.1, 0.25};
    for (std::size_t index = 0; index < 3; ++index) {
        settings.glide = glide_modes[index];
        sequencer.set_settings(settings);
        sequencer.reset_position();
        sequencer.advance(980, 1000.0, 120.0);
        sequencer.advance(20, 1000.0, 120.0);
        require(sequencer.position() == 1 &&
            near(sequencer.advance(0, 1000.0, 120.0), glide_expected[index]),
            "glide uses 400, 200 or 80 ms full-scale transitions");
    }
    settings.glide = SequencerGlide::off;
    sequencer.set_settings(settings);
    sequencer.reset_position();
    sequencer.advance(1000, 1000.0, 120.0);
    require(near(sequencer.advance(0, 1000.0, 120.0), 1.0),
        "glide off changes steps immediately");
    settings.glide = static_cast<SequencerGlide>(99);
    sequencer.set_settings(settings);
    require(sequencer.settings().glide == SequencerGlide::off,
        "invalid glide mode falls back to off");

    FilterEngine engine;
    engine.prepare(1000.0);
    FilterSettings base;
    base.cutoff = 100.0;
    base.resonance = 0.25;
    base.morph = 0.0;
    engine.set_settings(base);
    SequencerSettings engine_settings;
    engine_settings.enabled = true;
    engine_settings.speed_hz = 0.01;
    engine_settings.steps[0] = 0.5;
    for (std::size_t index = 0; index < 3; ++index)
        engine.set_sequencer_settings(index, engine_settings);
    std::vector<float> left(64, 0.0f);
    std::vector<float> right(64, 0.0f);
    engine.process(left.data(), right.data(), 16);
    require(near(engine.effective_settings().cutoff, 400.0) &&
        near(engine.effective_settings().resonance, 0.75) &&
        near(engine.effective_settings().morph, 1.0),
        "sequencer steps apply fixed full positive modulation");
    require(near(engine.settings().cutoff, 100.0) &&
        near(engine.settings().resonance, 0.25) && near(engine.settings().morph, 0.0),
        "sequencer modulation preserves base settings");

    engine_settings.speed_hz = 20.0;
    for (std::size_t index = 0; index < 3; ++index)
        engine.set_sequencer_settings(index, engine_settings);
    engine.process(left.data(), right.data(), 60);
    require(engine.sequencer_position(0) == 1 && engine.sequencer_position(1) == 1 &&
        engine.sequencer_position(2) == 1, "all sequencer positions advance during processing");
    engine.reset_lfo_phases_on_seek();
    require(engine.sequencer_position(0) == 0 && engine.sequencer_position(1) == 0 &&
        engine.sequencer_position(2) == 0, "seek resets sequencers to step one");

    engine_settings.phase_reset = false;
    for (std::size_t index = 0; index < 3; ++index)
        engine.set_sequencer_settings(index, engine_settings);
    engine.process(left.data(), right.data(), 60);
    engine.reset_lfo_phases_on_seek();
    require(engine.sequencer_position(0) == 1 && engine.sequencer_position(1) == 1 &&
        engine.sequencer_position(2) == 1, "sequencer seek reset can be disabled");
}

}

int main() {
    test_coefficient_modes();
    test_settings_and_silence();
    test_drive_saturation();
    test_drive_modes();
    test_response_drive_and_reset();
    test_lfo_waveforms_directions_and_tempo();
    test_swing_timing();
    test_effective_modulation_and_seek_reset();
    test_sequencer_timing_and_modulation();
    std::cout << "All Bandido filter tests passed\n";
    return 0;
}
