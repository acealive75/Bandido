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
    require(std::string(descriptor->name) == "Bandido - Moog Auto Filter", "descriptor name");
    require(std::string(descriptor->vendor) == "Andreas Kleinwächter", "descriptor vendor");

    HostContext context;
    clap_host host = make_host(context);
    const clap_plugin* plugin = factory->create_plugin(factory, &host, descriptor->id);
    require(plugin != nullptr && plugin->init(plugin), "create and init");
    const auto* params = params_for(plugin);
    require(params != nullptr && params->count(plugin) == param_count, "parameter count");
    clap_param_info info{};
    require(params->get_info(plugin, 0, &info) && info.id == 1 && info.min_value == 20.0 &&
        info.max_value == 20000.0 && info.default_value == 1000.0, "cutoff info");
    require(params->get_info(plugin, 3, &info) && info.id == 4 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) != 0, "slope info");
    require(params->get_info(plugin, 4, &info) && info.id == 5 && info.max_value == 2.0 &&
        (info.flags & CLAP_PARAM_IS_STEPPED) == 0, "continuous morph info");

    char text[64]{};
    require(params->value_to_text(plugin, 1, 1000.0, text, sizeof(text)) &&
        std::string(text) == "1.00 kHz", "cutoff text");
    require(params->value_to_text(plugin, 2, 0.744, text, sizeof(text)) &&
        std::string(text) == "74 %", "resonance text");
    require(params->value_to_text(plugin, 4, 1.0, text, sizeof(text)) &&
        std::string(text) == "24 dB", "slope text");
    require(params->value_to_text(plugin, 5, 0.5, text, sizeof(text)) &&
        std::string(text) == "LP-BP 50 %", "morph midpoint text");
    require(params->value_to_text(plugin, 5, 1.5, text, sizeof(text)) &&
        std::string(text) == "BP-HP 50 %", "second morph midpoint text");

    double value = 0.0;
    require(params->text_to_value(plugin, 1, "1.00 kHz", &value) && near(value, 1000.0),
        "cutoff parse");
    require(params->text_to_value(plugin, 2, "74 %", &value) && near(value, 0.74),
        "percentage parse");
    require(params->text_to_value(plugin, 4, "24 dB", &value) && near(value, 1.0),
        "slope parse");
    require(params->text_to_value(plugin, 5, "LP-BP 50 %", &value) && near(value, 0.5),
        "morph parse");
    require(params->text_to_value(plugin, 5, "HP", &value) && near(value, 2.0),
        "HP parse");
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
    source.set_parameter_from_gui(ParamId::slope, 0.0);
    source.set_parameter_from_gui(ParamId::morph, 1.25);
    const clap_plugin* interface = source.plugin_interface();
    const auto* state = state_for(interface);
    require(state != nullptr, "state extension");
    MemoryStream saved;
    saved.max_chunk = 3;
    auto output = saved.output();
    require(state->save(interface, &output) && saved.data.size() == 48, "state partial writes");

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
        near(restored.parameter_value(ParamId::slope), 0.0) &&
        near(restored.parameter_value(ParamId::morph), 1.25), "state values restored");

    auto invalid_data = saved;
    invalid_data.data[4] = 2;
    invalid_data.position = 0;
    auto invalid_input = invalid_data.input();
    Plugin invalid(&host);
    require(invalid.init() && !state_for(invalid.plugin_interface())->load(
        invalid.plugin_interface(), &invalid_input), "unknown state version rejected");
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
    test_processing();
    test_parameter_queue_retry_and_latest_value();
    std::cout << "All Bandido plug-in tests passed\n";
    return 0;
}
