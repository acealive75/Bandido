#include "plugin.h"

#include <clap/clap.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

extern "C" const clap_plugin_entry clap_entry;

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

struct HostContext {
    int callbacks = 0;
};

const void* CLAP_ABI host_get_extension(const clap_host*, const char*) {
    return nullptr;
}

void CLAP_ABI host_request_callback(const clap_host* host) {
    static_cast<HostContext*>(host->host_data)->callbacks++;
}

clap_host make_host(HostContext& context) {
    clap_host host{};
    host.clap_version = CLAP_VERSION_INIT;
    host.host_data = &context;
    host.name = "Bandido tests";
    host.vendor = "Bandido";
    host.url = "https://github.com/acealive75/Bandido";
    host.version = "1";
    host.get_extension = &host_get_extension;
    host.request_callback = &host_request_callback;
    return host;
}

struct MemoryStream {
    std::vector<std::uint8_t> data;
    std::size_t position = 0;
    std::size_t max_chunk = std::numeric_limits<std::size_t>::max();

    static std::int64_t CLAP_ABI write(const clap_ostream* stream, const void* buffer,
        std::uint64_t size) {
        auto& self = *static_cast<MemoryStream*>(stream->ctx);
        const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(size, self.max_chunk));
        const auto* bytes = static_cast<const std::uint8_t*>(buffer);
        self.data.insert(self.data.end(), bytes, bytes + count);
        return static_cast<std::int64_t>(count);
    }

    static std::int64_t CLAP_ABI read(const clap_istream* stream, void* buffer, std::uint64_t size) {
        auto& self = *static_cast<MemoryStream*>(stream->ctx);
        if (self.position >= self.data.size())
            return 0;
        const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(
            std::min<std::uint64_t>(size, self.max_chunk), self.data.size() - self.position));
        std::memcpy(buffer, self.data.data() + self.position, count);
        self.position += count;
        return static_cast<std::int64_t>(count);
    }

    clap_ostream output() {
        clap_ostream result{};
        result.ctx = this;
        result.write = &write;
        return result;
    }

    clap_istream input() {
        clap_istream result{};
        result.ctx = this;
        result.read = &read;
        return result;
    }
};

void append_u32(std::vector<std::uint8_t>& data, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        data.push_back(static_cast<std::uint8_t>(value >> shift));
}

void append_double(std::vector<std::uint8_t>& data, double value) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int shift = 0; shift < 64; shift += 8)
        data.push_back(static_cast<std::uint8_t>(bits >> shift));
}

std::vector<std::uint8_t> make_state_fixture(std::uint32_t version,
    const std::vector<double>& values) {
    std::vector<std::uint8_t> data{'B', 'D', 'F', '1'};
    append_u32(data, version);
    for (const double value : values)
        append_double(data, value);
    return data;
}

struct InputEvents {
    std::vector<const clap_event_header*> events;

    static std::uint32_t CLAP_ABI size(const clap_input_events* list) {
        return static_cast<std::uint32_t>(static_cast<const InputEvents*>(list->ctx)->events.size());
    }

    static const clap_event_header* CLAP_ABI get(const clap_input_events* list, std::uint32_t index) {
        return static_cast<const InputEvents*>(list->ctx)->events[index];
    }

    clap_input_events interface() {
        clap_input_events result{};
        result.ctx = this;
        result.size = &size;
        result.get = &get;
        return result;
    }
};

struct SentEvent {
    std::uint16_t type = 0;
    clap_id param_id = 0;
    double value = 0.0;
};

struct OutputEvents {
    std::vector<SentEvent> events;
    int failures_before_success = 0;

    static bool CLAP_ABI try_push(const clap_output_events* list, const clap_event_header* header) {
        auto& self = *static_cast<OutputEvents*>(list->ctx);
        if (self.failures_before_success > 0) {
            --self.failures_before_success;
            return false;
        }
        SentEvent sent;
        sent.type = header->type;
        if (header->type == CLAP_EVENT_PARAM_VALUE && header->size >= sizeof(clap_event_param_value)) {
            const auto& event = *reinterpret_cast<const clap_event_param_value*>(header);
            sent.param_id = event.param_id;
            sent.value = event.value;
        } else if ((header->type == CLAP_EVENT_PARAM_GESTURE_BEGIN ||
            header->type == CLAP_EVENT_PARAM_GESTURE_END) &&
            header->size >= sizeof(clap_event_param_gesture)) {
            sent.param_id = reinterpret_cast<const clap_event_param_gesture*>(header)->param_id;
        }
        self.events.push_back(sent);
        return true;
    }

    clap_output_events interface() {
        clap_output_events result{};
        result.ctx = this;
        result.try_push = &try_push;
        return result;
    }
};

struct AudioFixture {
    static constexpr std::uint32_t frames = 32;
    std::array<float, frames> input_left{};
    std::array<float, frames> input_right{};
    std::array<float, frames> output_left{};
    std::array<float, frames> output_right{};
    std::array<float*, 2> input_channels{input_left.data(), input_right.data()};
    std::array<float*, 2> output_channels{output_left.data(), output_right.data()};
    clap_audio_buffer input{};
    clap_audio_buffer output{};
    clap_process process_data{};

    AudioFixture() {
        input.data32 = input_channels.data();
        input.channel_count = 2;
        output.data32 = output_channels.data();
        output.channel_count = 2;
        process_data.frames_count = frames;
        process_data.audio_inputs = &input;
        process_data.audio_inputs_count = 1;
        process_data.audio_outputs = &output;
        process_data.audio_outputs_count = 1;
    }

    void clear() {
        input_left.fill(0.0f);
        input_right.fill(0.0f);
        output_left.fill(0.0f);
        output_right.fill(0.0f);
        input.channel_count = 2;
        process_data.in_events = nullptr;
        process_data.transport = nullptr;
    }
};

const clap_plugin_params* params_for(const clap_plugin* plugin) {
    return static_cast<const clap_plugin_params*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
}

const clap_plugin_state* state_for(const clap_plugin* plugin) {
    return static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
}

void test_factory_and_parameters() {
    require(clap_entry.init("test") && clap_entry.init("test"), "repeated entry init");
    const auto* factory = static_cast<const clap_plugin_factory*>(clap_entry.get_factory(CLAP_PLUGIN_FACTORY_ID));
    require(factory != nullptr && factory->get_plugin_count(factory) == 1, "factory count");
    const auto* descriptor = factory->get_plugin_descriptor(factory, 0);
    require(descriptor != nullptr && std::string(descriptor->id) == "com.bandido.moogautofilter",
        "descriptor id");
    require(std::string(descriptor->name) == "Bandido - Vintage Auto Filter", "descriptor name");
    require(std::string(descriptor->vendor) == "Andreas Kleinwächter", "descriptor vendor");
    require(editor_base_width == 1040 && editor_base_height == 720, "editor base size");

    HostContext context;
    clap_host host = make_host(context);
    const clap_plugin* plugin = factory->create_plugin(factory, &host, descriptor->id);
    require(plugin != nullptr && plugin->init(plugin), "create and init");
    const auto* params = params_for(plugin);
    require(params != nullptr && params->count(plugin) == 65 && param_count == 65,
        "parameter count");
    clap_param_info info{};
    require(params->get_info(plugin, 0, &info) && info.id == 1 && info.min_value == 20.0 &&
        info.max_value == 20000.0 && info.default_value == 1000.0, "cutoff info");
    require(params->get_info(plugin, 3, &info) && info.id == 4 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) != 0, "slope info");
    require(params->get_info(plugin, 4, &info) && info.id == 5 && info.max_value == 2.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "continuous morph info");
    require(params->get_info(plugin, 23, &info) && info.id == 24 &&
        std::string(info.name) == "Morph Mode" &&
        std::string(info.module) == "Morph LFO/SEQ" && info.default_value == 0.0 &&
        info.max_value == 2.0 && (info.flags & CLAP_PARAM_IS_STEPPED) != 0,
        "morph LFO mode info");
    require(params->get_info(plugin, 24, &info) && info.id == 25 &&
        info.max_value == 6.0 && (info.flags & CLAP_PARAM_IS_STEPPED) != 0,
        "seven waveform shapes are available");
    require(params->get_info(plugin, 30, &info) && info.id == 31 &&
        info.min_value == 0.0 && info.max_value == 11.0 && info.default_value == 3.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) != 0, "morph LFO division info");
    require(params->get_info(plugin, 31, &info) && info.id == 32 &&
        info.default_value == 1.0 && (info.flags & CLAP_PARAM_IS_STEPPED) != 0,
        "morph LFO phase reset info");
    require(params->get_info(plugin, 32, &info) && info.id == 33 &&
        std::string(info.name) == "Cutoff SEQ Step 1" &&
        std::string(info.module) == "Cutoff SEQ" && info.min_value == 0.0 &&
        info.max_value == 1.0 && info.default_value == 0.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "cutoff sequencer step info");
    require(params->get_info(plugin, 55, &info) && info.id == 56 &&
        std::string(info.name) == "Morph SEQ Step 8" &&
        std::string(info.module) == "Morph SEQ", "morph sequencer step info");
    require(params->get_info(plugin, 56, &info) && info.id == 57 &&
        std::string(info.name) == "Cutoff SEQ Glide" &&
        std::string(info.module) == "Cutoff SEQ" && info.max_value == 3.0 &&
        info.default_value == 0.0 && (info.flags & CLAP_PARAM_IS_STEPPED) != 0,
        "cutoff sequencer glide info");
    require(params->get_info(plugin, 58, &info) && info.id == 59 &&
        std::string(info.name) == "Morph SEQ Glide", "morph sequencer glide info");
    require(params->get_info(plugin, 59, &info) && info.id == 60 &&
        std::string(info.name) == "Cutoff Swing" &&
        std::string(info.module) == "Cutoff LFO/SEQ" && info.min_value == 0.0 &&
        info.max_value == 1.0 && info.default_value == 0.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "cutoff swing info");
    require(params->get_info(plugin, 62, &info) && info.id == 63 &&
        std::string(info.name) == "Volume Out" && std::string(info.module) == "Output" &&
        info.min_value == -60.0 && info.max_value == 12.0 && info.default_value == 0.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "output volume info");
    require(params->get_info(plugin, 63, &info) && info.id == 64 &&
        std::string(info.name) == "Input Gain" && std::string(info.module) == "Input" &&
        info.min_value == -60.0 && info.max_value == 12.0 && info.default_value == 0.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "input volume info");
    require(params->get_info(plugin, 64, &info) && info.id == 65 &&
        std::string(info.name) == "Drive Mode" && std::string(info.module) == "Drive" &&
        info.min_value == 0.0 && info.max_value == 2.0 && info.default_value == 0.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) != 0, "drive mode info");
    for (std::uint32_t index = 0; index < param_count; ++index) {
        require(params->get_info(plugin, index, &info) && info.id == index + 1 &&
            info.name[0] != '\0' && info.module[0] != '\0' &&
            info.min_value <= info.default_value && info.default_value <= info.max_value,
            "complete parameter metadata");
    }

    char text[64]{};
    require(params->value_to_text(plugin, 1, 1000.0, text, sizeof(text)) &&
        std::string(text) == "1.00 kHz", "cutoff text");
    require(params->value_to_text(plugin, 2, 0.744, text, sizeof(text)) &&
        std::string(text) == "74 %", "resonance text");
    require(params->value_to_text(plugin, 4, 1.0, text, sizeof(text)) &&
        std::string(text) == "24 dB", "slope text");
    require(params->value_to_text(plugin, 63, -6.0, text, sizeof(text)) &&
        std::string(text) == "-6.0 dB", "output volume text");
    require(params->value_to_text(plugin, 64, -3.0, text, sizeof(text)) &&
        std::string(text) == "-3.0 dB", "input volume text");
    require(params->value_to_text(plugin, 65, 0.0, text, sizeof(text)) &&
        std::string(text) == "Filter Drive", "filter drive mode text");
    require(params->value_to_text(plugin, 65, 1.0, text, sizeof(text)) &&
        std::string(text) == "Hot Tape", "tape mode text");
    require(params->value_to_text(plugin, 65, 2.0, text, sizeof(text)) &&
        std::string(text) == "Analogue Clip", "soft clip mode text");
    require(params->value_to_text(plugin, 5, 0.5, text, sizeof(text)) &&
        std::string(text) == "LP-BP 50 %", "morph midpoint text");
    require(params->value_to_text(plugin, 5, 1.5, text, sizeof(text)) &&
        std::string(text) == "BP-HP 50 %", "second morph midpoint text");
    require(params->value_to_text(plugin, 24, 1.0, text, sizeof(text)) &&
        std::string(text) == "Ein", "morph LFO toggle text");
    require(params->value_to_text(plugin, 24, 2.0, text, sizeof(text)) &&
        std::string(text) == "SEQ", "morph sequencer mode text");
    require(params->value_to_text(plugin, 57, 0.0, text, sizeof(text)) &&
        std::string(text) == "Off", "glide off text");
    require(params->value_to_text(plugin, 57, 1.0, text, sizeof(text)) &&
        std::string(text) == "Slow", "glide slow text");
    require(params->value_to_text(plugin, 57, 2.0, text, sizeof(text)) &&
        std::string(text) == "Med", "glide med text");
    require(params->value_to_text(plugin, 57, 3.0, text, sizeof(text)) &&
        std::string(text) == "Fast", "glide fast text");
    require(params->value_to_text(plugin, 60, 0.0, text, sizeof(text)) &&
        std::string(text) == "Off", "swing off text");
    require(params->value_to_text(plugin, 60, 0.2, text, sizeof(text)) &&
        std::string(text) == "55 %", "swing 55 text");
    require(params->value_to_text(plugin, 60, 0.4, text, sizeof(text)) &&
        std::string(text) == "60 %", "swing 60 text");
    require(params->value_to_text(plugin, 60, 0.68, text, sizeof(text)) &&
        std::string(text) == "67 %", "swing 67 text");
    require(params->value_to_text(plugin, 60, 1.0, text, sizeof(text)) &&
        std::string(text) == "75 %", "swing 75 text");
    require(params->value_to_text(plugin, 25, 3.0, text, sizeof(text)) &&
        std::string(text) == "Square", "morph LFO shape text");
    require(params->value_to_text(plugin, 25, 4.0, text, sizeof(text)) &&
        std::string(text) == "Ramp", "ramp shape text");
    require(params->value_to_text(plugin, 25, 5.0, text, sizeof(text)) &&
        std::string(text) == "Random", "random shape text");
    require(params->value_to_text(plugin, 25, 6.0, text, sizeof(text)) &&
        std::string(text) == "Smooth Random", "smooth random shape text");
    require(params->value_to_text(plugin, 26, 0.5, text, sizeof(text)) &&
        std::string(text) == "0.500 Hz", "morph LFO speed text");
    require(params->value_to_text(plugin, 28, 0.25, text, sizeof(text)) &&
        std::string(text) == "90 °", "morph LFO phase text");
    require(params->value_to_text(plugin, 29, 1.0, text, sizeof(text)) &&
        std::string(text) == "Centered", "morph LFO direction text");
    require(params->value_to_text(plugin, 31, 4.0, text, sizeof(text)) &&
        std::string(text) == "1/16", "morph LFO division text");
    const char* long_division_names[6] = {"2/1", "3/1", "4/1", "8/1", "16/1", "32/1"};
    for (std::uint32_t index = 0; index < 6; ++index) {
        require(params->value_to_text(plugin, 31, 6.0 + index, text, sizeof(text)) &&
            std::string(text) == long_division_names[index], "long LFO division text");
    }

    double value = 0.0;
    require(params->text_to_value(plugin, 1, "1.00 kHz", &value) && near(value, 1000.0),
        "cutoff parse");
    require(params->text_to_value(plugin, 2, "74 %", &value) && near(value, 0.74),
        "percentage parse");
    require(params->text_to_value(plugin, 4, "24 dB", &value) && near(value, 1.0),
        "slope parse");
    require(params->text_to_value(plugin, 63, "-6.0 dB", &value) && near(value, -6.0),
        "output volume parse");
    require(params->text_to_value(plugin, 64, "-3.0 dB", &value) && near(value, -3.0),
        "input volume parse");
    require(params->text_to_value(plugin, 65, "Filter Drive", &value) && near(value, 0.0),
        "filter drive mode parse");
    require(params->text_to_value(plugin, 65, "Hot Tape", &value) && near(value, 1.0),
        "tape mode parse");
    require(params->text_to_value(plugin, 65, "Analogue Clip", &value) && near(value, 2.0),
        "soft clip mode parse");
    require(params->text_to_value(plugin, 5, "LP-BP 50 %", &value) && near(value, 0.5),
        "morph parse");
    require(params->text_to_value(plugin, 5, "HP", &value) && near(value, 2.0),
        "HP parse");
    require(params->text_to_value(plugin, 24, "On", &value) && near(value, 1.0),
        "morph LFO toggle parse");
    require(params->text_to_value(plugin, 24, "SEQ", &value) && near(value, 2.0),
        "morph sequencer mode parse");
    require(params->text_to_value(plugin, 57, "Fast", &value) && near(value, 3.0),
        "glide fast parse");
    require(params->text_to_value(plugin, 60, "Off", &value) && near(value, 0.0),
        "swing off parse");
    require(params->text_to_value(plugin, 60, "67 %", &value) && near(value, 0.68),
        "swing musical percentage parse");
    require(params->text_to_value(plugin, 25, "Square", &value) && near(value, 3.0),
        "morph LFO shape parse");
    require(params->text_to_value(plugin, 25, "Ramp", &value) && near(value, 4.0),
        "ramp shape parse");
    require(params->text_to_value(plugin, 25, "Random", &value) && near(value, 5.0),
        "random shape parse");
    require(params->text_to_value(plugin, 25, "Smooth Random", &value) && near(value, 6.0),
        "smooth random shape parse");
    require(params->text_to_value(plugin, 29, "Centered", &value) && near(value, 1.0),
        "morph LFO direction parse");
    require(params->text_to_value(plugin, 31, "1/16", &value) && near(value, 4.0),
        "morph LFO division parse");
    for (std::uint32_t index = 0; index < 6; ++index) {
        require(params->text_to_value(plugin, 31, long_division_names[index], &value) &&
            near(value, 6.0 + index), "long LFO division parse");
    }
    require(!params->text_to_value(plugin, 1, "not frequency", &value), "invalid parse");

    const auto* audio = static_cast<const clap_plugin_audio_ports*>(
        plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
    require(audio != nullptr && audio->count(plugin, true) == 1 && audio->count(plugin, false) == 1,
        "stereo audio port count");
    clap_audio_port_info audio_info{};
    require(audio->get(plugin, 0, true, &audio_info) && audio_info.channel_count == 2 &&
        audio_info.port_type && std::string(audio_info.port_type) == CLAP_PORT_STEREO,
        "stereo input info");
    require(audio->get(plugin, 0, false, &audio_info) && audio_info.channel_count == 2,
        "stereo output info");
    plugin->destroy(plugin);
    clap_entry.deinit();
}

void test_state_roundtrip() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin source(&host);
    require(source.init(), "state source init");
    source.set_parameter_from_gui(ParamId::cutoff, 2345.0);
    source.set_parameter_from_gui(ParamId::resonance, 0.66);
    source.set_parameter_from_gui(ParamId::drive, 0.33);
    source.set_parameter_from_gui(ParamId::drive_mode, 1.0);
    source.set_parameter_from_gui(ParamId::input_volume, -3.0);
    source.set_parameter_from_gui(ParamId::output_volume, -6.0);
    source.set_parameter_from_gui(ParamId::slope, 0.0);
    source.set_parameter_from_gui(ParamId::morph, 1.25);
    source.set_parameter_from_gui(ParamId::morph_lfo_enabled, 1.0);
    source.set_parameter_from_gui(ParamId::morph_lfo_shape, 3.0);
    source.set_parameter_from_gui(ParamId::morph_lfo_speed, 2.5);
    source.set_parameter_from_gui(ParamId::morph_lfo_strength, 0.7);
    source.set_parameter_from_gui(ParamId::morph_lfo_phase, 0.25);
    source.set_parameter_from_gui(ParamId::morph_lfo_direction, 1.0);
    source.set_parameter_from_gui(ParamId::morph_lfo_tempo_sync, 1.0);
    source.set_parameter_from_gui(ParamId::morph_lfo_division, 11.0);
    source.set_parameter_from_gui(ParamId::morph_lfo_phase_reset, 0.0);
    source.set_parameter_from_gui(ParamId::cutoff_lfo_enabled, 2.0);
    for (std::uint32_t step = 0; step < 8; ++step) {
        source.set_parameter_from_gui(static_cast<ParamId>(33 + step), step / 7.0);
    }
    source.set_parameter_from_gui(ParamId::cutoff_seq_glide, 3.0);
    source.set_parameter_from_gui(ParamId::cutoff_swing, 0.68);
    source.set_parameter_from_gui(ParamId::cutoff_lfo_shape, 6.0);
    const clap_plugin* interface = source.plugin_interface();
    const auto* state = state_for(interface);
    require(state != nullptr, "state extension");
    MemoryStream saved;
    saved.max_chunk = 3;
    auto output = saved.output();
    require(state->save(interface, &output) && saved.data.size() == 528, "state partial writes");

    Plugin restored(&host);
    require(restored.init(), "state restored init");
    MemoryStream loaded = saved;
    loaded.max_chunk = 2;
    auto input = loaded.input();
    require(state_for(restored.plugin_interface())->load(restored.plugin_interface(), &input),
        "state partial reads");
    require(near(restored.parameter_value(ParamId::cutoff), 2345.0) &&
        near(restored.parameter_value(ParamId::resonance), 0.66) &&
        near(restored.parameter_value(ParamId::drive), 0.33) &&
        near(restored.parameter_value(ParamId::drive_mode), 1.0) &&
        near(restored.parameter_value(ParamId::input_volume), -3.0) &&
        near(restored.parameter_value(ParamId::output_volume), -6.0) &&
        near(restored.parameter_value(ParamId::slope), 0.0) &&
        near(restored.parameter_value(ParamId::morph), 1.25), "state values restored");
    for (std::uint32_t index = 0; index < param_count; ++index) {
        const ParamId id = param_id_from_index(index);
        require(near(restored.parameter_value(id), source.parameter_value(id)),
            "all current state values restored");
    }
    require(near(restored.parameter_value(ParamId::morph_lfo_speed), 2.5) &&
        near(restored.parameter_value(ParamId::morph_lfo_strength), 0.7) &&
        near(restored.parameter_value(ParamId::morph_lfo_phase), 0.25) &&
        near(restored.parameter_value(ParamId::morph_lfo_division), 11.0) &&
        near(restored.parameter_value(ParamId::morph_lfo_phase_reset), 0.0),
        "morph LFO state restored");
    require(near(restored.parameter_value(ParamId::cutoff_lfo_enabled), 2.0) &&
        near(restored.parameter_value(ParamId::cutoff_seq_glide), 3.0) &&
        near(restored.parameter_value(ParamId::cutoff_swing), 0.68) &&
        near(restored.parameter_value(ParamId::cutoff_lfo_shape), 6.0),
        "sequencer mode, glide, swing and smooth random restored");
    for (std::uint32_t step = 0; step < 8; ++step) {
        require(near(restored.parameter_value(static_cast<ParamId>(33 + step)), step / 7.0),
            "sequencer steps restored");
    }

    auto invalid_data = saved;
    invalid_data.data[4] = 99;
    invalid_data.position = 0;
    auto invalid_input = invalid_data.input();
    Plugin invalid(&host);
    require(invalid.init() && !state_for(invalid.plugin_interface())->load(
        invalid.plugin_interface(), &invalid_input), "unknown state version rejected");
}

void test_state_backward_compatibility() {
    const std::vector<double> base_values{2345.0, 0.66, 0.33, 0.0, 1.25};
    constexpr std::size_t value_counts[] = {0, 5, 23, 32, 56, 59, 62, 63, 64};
    for (const std::uint32_t version : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u}) {
        const std::size_t value_count = value_counts[version];
        std::vector<double> values(value_count, 0.0);
        for (std::size_t index = 0; index < value_count; ++index) {
            values[index] = index < base_values.size() ? base_values[index] :
                param_default(param_id_from_index(static_cast<std::uint32_t>(index)));
        }
        if (version >= 7)
            values[62] = -6.0;
        if (version >= 8)
            values[63] = -3.0;
        HostContext context;
        clap_host host = make_host(context);
        Plugin plugin(&host);
        require(plugin.init(), "backward compatibility init");
        MemoryStream stream;
        stream.data = make_state_fixture(version, values);
        stream.max_chunk = 3;
        auto input = stream.input();
        require(state_for(plugin.plugin_interface())->load(plugin.plugin_interface(), &input),
            "old state version accepted");
        for (std::uint32_t index = 0; index < param_count; ++index) {
            const ParamId id = param_id_from_index(index);
            double expected = index < base_values.size() ? base_values[index] : param_default(id);
            if (version >= 7 && index == 62)
                expected = -6.0;
            if (version >= 8 && index == 63)
                expected = -3.0;
            require(near(plugin.parameter_value(id), expected),
                "old state values and new defaults are correct");
        }
    }
}

void test_processing() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "processing init");
    const clap_plugin* interface = plugin.plugin_interface();
    require(interface->activate(interface, 48000.0, 1, 64), "activate");
    require(interface->start_processing(interface), "start processing");
    AudioFixture audio;
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "stereo process");
    require(std::any_of(audio.output_left.begin(), audio.output_left.end(),
        [](float value) { return value != 0.0f && std::isfinite(value); }) &&
        std::all_of(audio.output_right.begin(), audio.output_right.end(),
        [](float value) { return value == 0.0f; }), "stereo channels remain independent");

    require(near(plugin.input_level(), 1.0) && plugin.output_level() > 0.0,
        "input and output meters publish audio peaks");
    const auto unity_output = audio.output_left;
    const double unity_input_meter = plugin.input_level();
    const double unity_output_meter = plugin.output_level();
    audio.clear();
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "meter decay process");
    require(plugin.input_level() > 0.0 && plugin.input_level() < unity_input_meter,
        "input meter decays after the peak");

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::output_volume, -6.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "output volume process");
    const double attenuation = std::pow(10.0, -6.0 / 20.0);
    for (std::size_t index = 0; index < audio.output_left.size(); ++index) {
        require(near(audio.output_left[index], unity_output[index] * attenuation),
            "plug-in applies output volume after filtering");
    }
    require(near(plugin.input_level(), unity_input_meter) &&
        near(plugin.output_level(), unity_output_meter * attenuation, 0.00001),
        "output meter follows post-filter volume");
    plugin.set_parameter_from_gui(ParamId::output_volume, 0.0);

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::input_volume, -6.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "input volume process");
    require(audio.output_left != unity_output &&
        std::all_of(audio.output_left.begin(), audio.output_left.end(), [](float value) {
            return std::isfinite(value);
        }), "plug-in applies input volume before the nonlinear filter");
    require(near(plugin.input_level(), unity_input_meter * attenuation, 0.00001) &&
        plugin.output_level() > 0.0, "input meter follows pre-filter gain");
    plugin.set_parameter_from_gui(ParamId::input_volume, 0.0);

    plugin.reset();
    audio.clear();
    audio.input.channel_count = 1;
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "mono input process");
    require(audio.output_left == audio.output_right, "mono input is duplicated to stereo");

    plugin.reset();
    audio.clear();
    audio.input_left[0] = 1.0f;
    clap_event_param_value event{};
    event.header.size = sizeof(event);
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = CLAP_EVENT_PARAM_VALUE;
    event.header.time = 4;
    event.param_id = static_cast<clap_id>(ParamId::morph);
    event.value = 2.0;
    event.note_id = -1;
    event.port_index = -1;
    event.channel = -1;
    event.key = -1;
    InputEvents events;
    events.events.push_back(&event.header);
    auto input_interface = events.interface();
    audio.process_data.in_events = &input_interface;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "parameter event process");
    require(near(plugin.parameter_value(ParamId::morph), 2.0) &&
        std::all_of(audio.output_left.begin(), audio.output_left.end(),
        [](float value) { return std::isfinite(value); }), "parameter event applied safely");
    interface->stop_processing(interface);
    interface->deactivate(interface);
}

void test_drive_parameter() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "drive parameter init");
    const clap_plugin* interface = plugin.plugin_interface();
    require(interface->activate(interface, 48000.0, 1, 64) &&
        interface->start_processing(interface), "drive parameter activate");
    plugin.set_parameter_from_gui(ParamId::resonance, 0.0);
    plugin.set_parameter_from_gui(ParamId::drive_mode, 2.0);
    AudioFixture audio;
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "clean drive parameter process");
    const auto clean = audio.output_left;

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::drive, 1.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "full drive parameter process");
    require(audio.output_left != clean &&
        std::all_of(audio.output_left.begin(), audio.output_left.end(), [](float value) {
            return std::isfinite(value);
        }), "drive parameter is clearly audible without resonance");
    const auto analogue = audio.output_left;

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::drive_mode, 0.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "filter drive parameter process");
    require(audio.output_left != analogue, "filter drive mode is selectable");
    const auto filter = audio.output_left;

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::drive_mode, 1.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "hot tape parameter process");
    require(audio.output_left != analogue && audio.output_left != filter,
        "hot tape mode is selectable and distinct");

    plugin.reset();
    audio.clear();
    plugin.set_parameter_from_gui(ParamId::drive, 0.0);
    audio.input_left[0] = 1.0f;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "bypass drive parameter process");
    require(audio.output_left == clean, "drive zero restores the exact plug-in bypass");
    interface->stop_processing(interface);
    interface->deactivate(interface);
}

void test_effective_modulation_values() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "effective modulation init");
    const clap_plugin* interface = plugin.plugin_interface();
    require(interface->activate(interface, 48000.0, 1, 64) &&
        interface->start_processing(interface), "effective modulation activate");
    plugin.set_parameter_from_gui(ParamId::cutoff, 1000.0);
    plugin.set_parameter_from_gui(ParamId::resonance, 0.2);
    plugin.set_parameter_from_gui(ParamId::morph, 1.0);
    for (std::uint32_t group = 0; group < 3; ++group) {
        const auto base = static_cast<ParamId>(6 + group * 9);
        plugin.set_parameter_from_gui(static_cast<ParamId>(static_cast<std::uint32_t>(base) + 0), 1.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(static_cast<std::uint32_t>(base) + 1), 3.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(static_cast<std::uint32_t>(base) + 3),
            group == 1 ? 0.25 : 0.5);
        plugin.set_parameter_from_gui(static_cast<ParamId>(static_cast<std::uint32_t>(base) + 4), 0.5);
        plugin.set_parameter_from_gui(static_cast<ParamId>(static_cast<std::uint32_t>(base) + 5), 2.0);
    }
    AudioFixture audio;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "modulated process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), 4000.0) &&
        near(plugin.effective_parameter_value(ParamId::resonance), 0.45) &&
        near(plugin.effective_parameter_value(ParamId::morph), 2.0),
        "all effective modulated values are published");
    require(near(plugin.parameter_value(ParamId::cutoff), 1000.0) &&
        near(plugin.parameter_value(ParamId::resonance), 0.2) &&
        near(plugin.parameter_value(ParamId::morph), 1.0),
        "published modulation does not overwrite base values");

    for (std::uint32_t group = 0; group < 3; ++group) {
        const std::uint32_t base = 6 + group * 9;
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 1), 0.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 2), 20.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 4), 0.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 5), 1.0);
    }
    audio.clear();
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "moving modulation process");
    require(!near(plugin.effective_parameter_value(ParamId::cutoff), 1000.0) &&
        !near(plugin.effective_parameter_value(ParamId::resonance), 0.2) &&
        !near(plugin.effective_parameter_value(ParamId::morph), 1.0),
        "effective values move as LFO phases advance");
    interface->stop_processing(interface);
    interface->deactivate(interface);
}

void test_sequencer_values() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "sequencer init");
    const clap_plugin* interface = plugin.plugin_interface();
    require(interface->activate(interface, 48000.0, 1, 64) &&
        interface->start_processing(interface), "sequencer activate");
    plugin.set_parameter_from_gui(ParamId::cutoff, 1000.0);
    plugin.set_parameter_from_gui(ParamId::resonance, 0.2);
    plugin.set_parameter_from_gui(ParamId::morph, 0.0);
    for (std::uint32_t group = 0; group < 3; ++group) {
        const std::uint32_t base = 6 + group * 9;
        plugin.set_parameter_from_gui(static_cast<ParamId>(base), 2.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 2), 0.01);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 6), 0.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(base + 8), 1.0);
        plugin.set_parameter_from_gui(static_cast<ParamId>(33 + group * 8), 0.5);
    }
    AudioFixture audio;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "sequencer process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), 4000.0) &&
        near(plugin.effective_parameter_value(ParamId::resonance), 0.7) &&
        near(plugin.effective_parameter_value(ParamId::morph), 1.0),
        "sequencer effective values are published");
    require(plugin.sequencer_position(0) == 0 && plugin.sequencer_position(1) == 0 &&
        plugin.sequencer_position(2) == 0, "sequencer positions are published");
    require(near(plugin.parameter_value(ParamId::cutoff), 1000.0) &&
        near(plugin.parameter_value(ParamId::resonance), 0.2) &&
        near(plugin.parameter_value(ParamId::morph), 0.0),
        "sequencer preserves base parameter values");

    for (std::uint32_t group = 0; group < 3; ++group)
        plugin.set_parameter_from_gui(static_cast<ParamId>(33 + group * 8), 1.0);
    audio.clear();
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "sequencer full step process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), 16000.0) &&
        near(plugin.effective_parameter_value(ParamId::resonance), 1.0) &&
        near(plugin.effective_parameter_value(ParamId::morph), 2.0),
        "full sequencer steps reach their clamped targets");

    for (std::uint32_t group = 0; group < 3; ++group)
        plugin.set_parameter_from_gui(static_cast<ParamId>(6 + group * 9), 0.0);
    audio.clear();
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "sequencer off process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), 1000.0) &&
        near(plugin.effective_parameter_value(ParamId::resonance), 0.2) &&
        near(plugin.effective_parameter_value(ParamId::morph), 0.0) &&
        plugin.sequencer_position(0) == -1 && plugin.sequencer_position(1) == -1 &&
        plugin.sequencer_position(2) == -1, "off restores base values and hides step positions");
    interface->stop_processing(interface);
    interface->deactivate(interface);
}

void test_transport_tempo_and_seek() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "transport init");
    const clap_plugin* interface = plugin.plugin_interface();
    require(interface->activate(interface, 48000.0, 1, 64) &&
        interface->start_processing(interface), "transport activate");
    plugin.set_parameter_from_gui(ParamId::cutoff, 1000.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_enabled, 1.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_shape, 0.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_strength, 0.5);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_phase, 0.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_direction, 1.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_tempo_sync, 1.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_division, 3.0);
    plugin.set_parameter_from_gui(ParamId::cutoff_lfo_phase_reset, 1.0);

    clap_event_transport transport{};
    transport.header.size = sizeof(transport);
    transport.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    transport.header.type = CLAP_EVENT_TRANSPORT;
    transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE;
    transport.tempo = 120.0;
    transport.song_pos_seconds = 0;
    AudioFixture audio;
    audio.process_data.transport = &transport;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "tempo sync process");

    const auto expected_cutoff = [](double bpm) {
        const double frequency = bpm / 60.0 / 0.5;
        const double phase = 16.0 / 48000.0 * frequency;
        const double modulation = std::sin(phase * 6.28318530717958647692);
        return 1000.0 * std::pow(2.0, modulation * 0.5 * 4.0);
    };
    const double at_120 = expected_cutoff(120.0);
    require(near(plugin.effective_parameter_value(ParamId::cutoff), at_120),
        "1/8 tempo sync follows 120 BPM transport tempo");

    audio.clear();
    audio.process_data.transport = &transport;
    transport.song_pos_seconds = static_cast<clap_sectime>(std::llround(
        32.0 / 48000.0 * static_cast<double>(CLAP_SECTIME_FACTOR)));
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "continuous transport process");
    audio.clear();
    audio.process_data.transport = &transport;
    transport.song_pos_seconds = 0;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "seek transport process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), at_120),
        "seek resets LFO phase deterministically");

    plugin.reset();
    audio.clear();
    audio.process_data.transport = &transport;
    transport.tempo = 240.0;
    transport.song_pos_seconds = 0;
    require(interface->process(interface, &audio.process_data) == CLAP_PROCESS_CONTINUE,
        "changed tempo process");
    require(near(plugin.effective_parameter_value(ParamId::cutoff), expected_cutoff(240.0)) &&
        !near(plugin.effective_parameter_value(ParamId::cutoff), at_120),
        "tempo sync follows 240 BPM transport tempo");
    interface->stop_processing(interface);
    interface->deactivate(interface);
}

void test_parameter_queue_retry_and_latest_value() {
    HostContext context;
    clap_host host = make_host(context);
    Plugin plugin(&host);
    require(plugin.init(), "queue init");
    const clap_plugin* interface = plugin.plugin_interface();
    const auto* params = params_for(interface);
    OutputEvents output;
    output.failures_before_success = 1;
    auto output_interface = output.interface();
    plugin.begin_parameter_gesture(ParamId::cutoff);
    plugin.set_parameter_from_gui(ParamId::cutoff, 2000.0);
    plugin.end_parameter_gesture(ParamId::cutoff);
    params->flush(interface, nullptr, &output_interface);
    require(output.events.empty(), "failed output remains queued");
    params->flush(interface, nullptr, &output_interface);
    require(output.events.size() == 3 && output.events[0].type == CLAP_EVENT_PARAM_GESTURE_BEGIN &&
        output.events[1].type == CLAP_EVENT_PARAM_VALUE &&
        output.events[2].type == CLAP_EVENT_PARAM_GESTURE_END &&
        output.events[1].param_id == 1 && near(output.events[1].value, 2000.0),
        "gesture and value retry in order");

    OutputEvents latest;
    auto latest_interface = latest.interface();
    plugin.set_parameter_from_gui(ParamId::morph, 0.25);
    plugin.set_parameter_from_gui(ParamId::morph, 1.75);
    params->flush(interface, nullptr, &latest_interface);
    require(latest.events.size() == 1 && latest.events[0].param_id == 5 &&
        near(latest.events[0].value, 1.75), "stale queued value is not emitted");
}

}

int main() {
    test_factory_and_parameters();
    test_state_roundtrip();
    test_state_backward_compatibility();
    test_processing();
    test_drive_parameter();
    test_effective_modulation_values();
    test_sequencer_values();
    test_transport_tempo_and_seek();
    test_parameter_queue_retry_and_latest_value();
    std::cout << "All Bandido plug-in tests passed\n";
    return 0;
}
