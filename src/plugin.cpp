#include "plugin.h"
#include "plugin_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <type_traits>

namespace bandido {
namespace {

const char* descriptor_features[] = {
    CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
    CLAP_PLUGIN_FEATURE_FILTER,
    nullptr
};

const clap_plugin_descriptor plugin_descriptor = {
    CLAP_VERSION_INIT,
    "com.bandido.moogautofilter",
    "Bandido - Vintage Auto Filter 24dB 4Pole",
    "Andreas Kleinwächter",
    "https://github.com/acealive75/Bandido",
    "",
    "",
    "0.1.0",
    "Stereo 24dB 4Pole vintage-style filter with LP/BP/HP morphing, three LFOs and 8-step sequencers",
    descriptor_features
};

}

Plugin::Plugin(const clap_host* host) noexcept : host_(host) {
    for (std::uint32_t index = 0; index < param_count; ++index) {
        const ParamId id = param_id_from_index(index);
        values_[param_index(id)].store(param_default(id), std::memory_order_release);
    }
    for (auto& position : sequencer_positions_)
        position.store(-1, std::memory_order_release);

    plugin_.desc = &plugin_descriptor;
    plugin_.plugin_data = this;
    plugin_.init = &Plugin::init_entry;
    plugin_.destroy = &Plugin::destroy_entry;
    plugin_.activate = &Plugin::activate_entry;
    plugin_.deactivate = &Plugin::deactivate_entry;
    plugin_.start_processing = &Plugin::start_processing_entry;
    plugin_.stop_processing = &Plugin::stop_processing_entry;
    plugin_.reset = &Plugin::reset_entry;
    plugin_.process = &Plugin::process_entry;
    plugin_.get_extension = &Plugin::get_extension_entry;
    plugin_.on_main_thread = &Plugin::on_main_thread_entry;

    params_extension_.count = &Plugin::params_count_entry;
    params_extension_.get_info = &Plugin::params_get_info_entry;
    params_extension_.get_value = &Plugin::params_get_value_entry;
    params_extension_.value_to_text = &Plugin::params_value_to_text_entry;
    params_extension_.text_to_value = &Plugin::params_text_to_value_entry;
    params_extension_.flush = &Plugin::params_flush_entry;

    audio_ports_extension_.count = &Plugin::audio_ports_count_entry;
    audio_ports_extension_.get = &Plugin::audio_ports_get_entry;
    state_extension_.save = &Plugin::state_save_entry;
    state_extension_.load = &Plugin::state_load_entry;

    gui_extension_.is_api_supported = &Plugin::gui_is_api_supported_entry;
    gui_extension_.get_preferred_api = &Plugin::gui_get_preferred_api_entry;
    gui_extension_.create = &Plugin::gui_create_entry;
    gui_extension_.destroy = &Plugin::gui_destroy_entry;
    gui_extension_.set_scale = &Plugin::gui_set_scale_entry;
    gui_extension_.get_size = &Plugin::gui_get_size_entry;
    gui_extension_.can_resize = &Plugin::gui_can_resize_entry;
    gui_extension_.get_resize_hints = &Plugin::gui_get_resize_hints_entry;
    gui_extension_.adjust_size = &Plugin::gui_adjust_size_entry;
    gui_extension_.set_size = &Plugin::gui_set_size_entry;
    gui_extension_.set_parent = &Plugin::gui_set_parent_entry;
    gui_extension_.set_transient = &Plugin::gui_set_transient_entry;
    gui_extension_.suggest_title = &Plugin::gui_suggest_title_entry;
    gui_extension_.show = &Plugin::gui_show_entry;
    gui_extension_.hide = &Plugin::gui_hide_entry;
}

Plugin::~Plugin() {
    std::lock_guard<std::mutex> lock(editor_mutex_);
    delete editor_;
    editor_ = nullptr;
}

const clap_plugin_descriptor* Plugin::descriptor() noexcept {
    return &plugin_descriptor;
}

Plugin* Plugin::from(const clap_plugin* plugin) noexcept {
    return plugin != nullptr ? static_cast<Plugin*>(plugin->plugin_data) : nullptr;
}

bool Plugin::init() noexcept {
    if (host_ == nullptr)
        return false;
    if (host_->get_extension != nullptr) {
        host_params_ = static_cast<const clap_host_params*>(host_->get_extension(host_, CLAP_EXT_PARAMS));
        host_state_ = static_cast<const clap_host_state*>(host_->get_extension(host_, CLAP_EXT_STATE));
    }
    engine_.prepare(sample_rate_);
    apply_pending_parameters();
    return true;
}

bool Plugin::init_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    return self != nullptr && self->init();
}

void Plugin::destroy_entry(const clap_plugin* plugin) noexcept {
    delete from(plugin);
}

bool Plugin::activate(double sample_rate, std::uint32_t, std::uint32_t) noexcept {
    if (!std::isfinite(sample_rate) || sample_rate <= 0.0)
        return false;
    sample_rate_ = std::clamp(sample_rate, 1.0, 384000.0);
    processing_.store(false, std::memory_order_release);
    active_.store(true, std::memory_order_release);
    engine_.prepare(sample_rate_);
    engine_.reset();
    input_meter_.store(0.0f, std::memory_order_release);
    output_meter_.store(0.0f, std::memory_order_release);
    transport_tempo_ = 120.0;
    engine_.set_tempo(transport_tempo_);
    last_song_position_ = -1.0;
    last_transport_frames_ = 0;
    transport_valid_ = false;
    last_steady_time_ = -1;
    last_steady_frames_ = 0;
    parameters_dirty_.store(true, std::memory_order_release);
    apply_pending_parameters();
    publish_effective_settings();
    return true;
}

bool Plugin::activate_entry(const clap_plugin* plugin, double sample_rate,
    std::uint32_t min_frames, std::uint32_t max_frames) noexcept {
    Plugin* self = from(plugin);
    return self != nullptr && self->activate(sample_rate, min_frames, max_frames);
}

void Plugin::deactivate() noexcept {
    processing_.store(false, std::memory_order_release);
    active_.store(false, std::memory_order_release);
    engine_.reset();
    input_meter_.store(0.0f, std::memory_order_release);
    output_meter_.store(0.0f, std::memory_order_release);
}

void Plugin::deactivate_entry(const clap_plugin* plugin) noexcept {
    if (Plugin* self = from(plugin))
        self->deactivate();
}

bool Plugin::start_processing() noexcept {
    if (!active_.load(std::memory_order_acquire))
        return false;
    apply_pending_parameters();
    processing_.store(true, std::memory_order_release);
    return true;
}

bool Plugin::start_processing_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    return self != nullptr && self->start_processing();
}

void Plugin::stop_processing() noexcept {
    processing_.store(false, std::memory_order_release);
    engine_.reset();
    input_meter_.store(0.0f, std::memory_order_release);
    output_meter_.store(0.0f, std::memory_order_release);
}

void Plugin::stop_processing_entry(const clap_plugin* plugin) noexcept {
    if (Plugin* self = from(plugin))
        self->stop_processing();
}

void Plugin::reset() noexcept {
    engine_.reset();
    input_meter_.store(0.0f, std::memory_order_release);
    output_meter_.store(0.0f, std::memory_order_release);
}

void Plugin::reset_entry(const clap_plugin* plugin) noexcept {
    if (Plugin* self = from(plugin))
        self->reset();
}

clap_process_status Plugin::process(const clap_process* process_data) noexcept {
    if (process_data == nullptr || !active_.load(std::memory_order_acquire) ||
        !processing_.load(std::memory_order_acquire))
        return CLAP_PROCESS_ERROR;
    apply_pending_parameters();
    handle_steady_time(process_data->steady_time, process_data->frames_count);
    if (process_data->transport != nullptr)
        handle_transport(*process_data->transport, process_data->frames_count);
    drain_parameter_queue(process_data->out_events);

    std::uint32_t frame = 0;
    if (process_data->in_events != nullptr && process_data->in_events->size != nullptr &&
        process_data->in_events->get != nullptr) {
        const std::uint32_t count = process_data->in_events->size(process_data->in_events);
        for (std::uint32_t index = 0; index < count; ++index) {
            const clap_event_header* header = process_data->in_events->get(process_data->in_events, index);
            if (header == nullptr)
                continue;
            const std::uint32_t event_frame = std::min(header->time, process_data->frames_count);
            if (event_frame > frame) {
                render_segment(*process_data, frame, event_frame - frame);
                frame = event_frame;
            }
            handle_event(header, process_data->frames_count);
        }
    }
    if (frame < process_data->frames_count)
        render_segment(*process_data, frame, process_data->frames_count - frame);
    return CLAP_PROCESS_CONTINUE;
}

clap_process_status Plugin::process_entry(const clap_plugin* plugin,
    const clap_process* process_data) noexcept {
    Plugin* self = from(plugin);
    return self != nullptr ? self->process(process_data) : CLAP_PROCESS_ERROR;
}

void Plugin::on_main_thread() noexcept {
    refresh_editor();
}

void Plugin::on_main_thread_entry(const clap_plugin* plugin) noexcept {
    if (Plugin* self = from(plugin))
        self->on_main_thread();
}

const void* Plugin::get_extension(const char* id) const noexcept {
    if (id == nullptr)
        return nullptr;
    if (std::strcmp(id, CLAP_EXT_PARAMS) == 0)
        return &params_extension_;
    if (std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0)
        return &audio_ports_extension_;
    if (std::strcmp(id, CLAP_EXT_STATE) == 0)
        return &state_extension_;
    if (std::strcmp(id, CLAP_EXT_GUI) == 0)
        return &gui_extension_;
    return nullptr;
}

const void* Plugin::get_extension_entry(const clap_plugin* plugin, const char* id) noexcept {
    Plugin* self = from(plugin);
    return self != nullptr ? self->get_extension(id) : nullptr;
}

double Plugin::parameter_value(ParamId id) const noexcept {
    const int index = param_index(id);
    return index >= 0 ? values_[index].load(std::memory_order_acquire) : 0.0;
}

double Plugin::effective_parameter_value(ParamId id) const noexcept {
    if (id == ParamId::cutoff)
        return effective_cutoff_.load(std::memory_order_acquire);
    if (id == ParamId::resonance)
        return effective_resonance_.load(std::memory_order_acquire);
    if (id == ParamId::morph)
        return effective_morph_.load(std::memory_order_acquire);
    return parameter_value(id);
}

int Plugin::sequencer_position(std::size_t index) const noexcept {
    return index < sequencer_positions_.size()
        ? sequencer_positions_[index].load(std::memory_order_acquire) : -1;
}

double Plugin::input_level() const noexcept {
    return input_meter_.load(std::memory_order_acquire);
}

double Plugin::output_level() const noexcept {
    return output_meter_.load(std::memory_order_acquire);
}

FilterSettings Plugin::current_settings() const noexcept {
    FilterSettings settings;
    settings.cutoff = parameter_value(ParamId::cutoff);
    settings.resonance = parameter_value(ParamId::resonance);
    settings.drive = parameter_value(ParamId::drive);
    settings.input_volume_db = parameter_value(ParamId::input_volume);
    settings.output_volume_db = parameter_value(ParamId::output_volume);
    settings.morph = parameter_value(ParamId::morph);
    return settings;
}

LfoSettings Plugin::current_lfo_settings(std::size_t index) const noexcept {
    const std::uint32_t base = 6 + static_cast<std::uint32_t>(index * 9);
    LfoSettings settings;
    settings.enabled = parameter_value(static_cast<ParamId>(base)) == 1.0;
    settings.shape = static_cast<LfoShape>(static_cast<std::uint32_t>(
        parameter_value(static_cast<ParamId>(base + 1))));
    settings.speed_hz = parameter_value(static_cast<ParamId>(base + 2));
    settings.strength = parameter_value(static_cast<ParamId>(base + 3));
    settings.phase = parameter_value(static_cast<ParamId>(base + 4));
    settings.direction = static_cast<LfoDirection>(static_cast<std::uint32_t>(
        parameter_value(static_cast<ParamId>(base + 5))));
    settings.tempo_sync = parameter_value(static_cast<ParamId>(base + 6)) >= 0.5;
    settings.swing = parameter_value(static_cast<ParamId>(60 + index));
    settings.tempo_division = static_cast<std::uint32_t>(
        parameter_value(static_cast<ParamId>(base + 7)));
    settings.phase_reset = parameter_value(static_cast<ParamId>(base + 8)) >= 0.5;
    return settings;
}

SequencerSettings Plugin::current_sequencer_settings(std::size_t index) const noexcept {
    const std::uint32_t base = 6 + static_cast<std::uint32_t>(index * 9);
    SequencerSettings settings;
    settings.enabled = parameter_value(static_cast<ParamId>(base)) == 2.0;
    settings.speed_hz = parameter_value(static_cast<ParamId>(base + 2));
    settings.tempo_sync = parameter_value(static_cast<ParamId>(base + 6)) >= 0.5;
    settings.swing = parameter_value(static_cast<ParamId>(60 + index));
    settings.tempo_division = static_cast<std::uint32_t>(
        parameter_value(static_cast<ParamId>(base + 7)));
    settings.phase_reset = parameter_value(static_cast<ParamId>(base + 8)) >= 0.5;
    settings.glide = static_cast<SequencerGlide>(static_cast<std::uint32_t>(
        parameter_value(static_cast<ParamId>(57 + index))));
    const std::uint32_t first_step = 33 + static_cast<std::uint32_t>(index * 8);
    for (std::size_t step = 0; step < sequencer_step_count; ++step) {
        settings.steps[step] = parameter_value(static_cast<ParamId>(first_step + step));
    }
    return settings;
}

void Plugin::apply_parameter(ParamId id, double value) noexcept {
    if (!internal::valid_param(id))
        return;
    const int index = param_index(id);
    values_[index].store(coerce_param(id, value), std::memory_order_release);
    parameters_dirty_.store(true, std::memory_order_release);
    parameter_epochs_[index].fetch_add(1, std::memory_order_acq_rel);
    notify_editor();
}

void Plugin::apply_pending_parameters() noexcept {
    if (parameters_dirty_.exchange(false, std::memory_order_acq_rel)) {
        engine_.set_settings(current_settings());
        for (std::size_t index = 0; index < 3; ++index) {
            engine_.set_lfo_settings(index, current_lfo_settings(index));
            engine_.set_sequencer_settings(index, current_sequencer_settings(index));
        }
        engine_.set_tempo(transport_tempo_);
    }
}

void Plugin::handle_event(const clap_event_header* header, std::uint32_t frames) noexcept {
    if (header == nullptr || header->space_id != CLAP_CORE_EVENT_SPACE_ID)
        return;
    if (header->type == CLAP_EVENT_TRANSPORT && header->size >= sizeof(clap_event_transport)) {
        handle_transport(*reinterpret_cast<const clap_event_transport*>(header), frames);
        return;
    }
    if (header->type != CLAP_EVENT_PARAM_VALUE || header->size < sizeof(clap_event_param_value))
        return;
    const auto& event = *reinterpret_cast<const clap_event_param_value*>(header);
    const ParamId id = static_cast<ParamId>(event.param_id);
    if (internal::valid_param(id)) {
        apply_parameter(id, event.value);
        apply_pending_parameters();
    }
}

void Plugin::handle_transport(const clap_event_transport& transport, std::uint32_t frames) noexcept {
    if ((transport.flags & CLAP_TRANSPORT_HAS_TEMPO) != 0 &&
        std::isfinite(transport.tempo) && transport.tempo > 0.0) {
        transport_tempo_ = std::clamp(transport.tempo, 20.0, 300.0);
        engine_.set_tempo(transport_tempo_);
    }
    if ((transport.flags & CLAP_TRANSPORT_HAS_SECONDS_TIMELINE) != 0 &&
        transport.song_pos_seconds >= 0) {
        const double position = static_cast<double>(transport.song_pos_seconds) /
            static_cast<double>(CLAP_SECTIME_FACTOR);
        if (transport_valid_ && last_song_position_ >= 0.0) {
            const double expected = last_song_position_ +
                static_cast<double>(last_transport_frames_) / sample_rate_;
            const double tolerance = std::max(0.05, 2.0 * frames / sample_rate_);
            if (position < last_song_position_ - 0.000001 ||
                std::abs(position - expected) > tolerance)
                engine_.reset_lfo_phases_on_seek();
        }
        last_song_position_ = position;
        transport_valid_ = true;
    } else {
        last_song_position_ = -1.0;
        transport_valid_ = false;
    }
    last_transport_frames_ = frames;
}

void Plugin::handle_steady_time(std::int64_t steady_time, std::uint32_t frames) noexcept {
    if (steady_time < 0) {
        last_steady_time_ = -1;
        last_steady_frames_ = 0;
        return;
    }
    if (last_steady_time_ >= 0 &&
        (steady_time < last_steady_time_ ||
         steady_time > last_steady_time_ + static_cast<std::int64_t>(last_steady_frames_)))
        engine_.reset_lfo_phases_on_seek();
    last_steady_time_ = steady_time;
    last_steady_frames_ = frames;
}

void Plugin::publish_effective_settings() noexcept {
    const auto& settings = engine_.effective_settings();
    effective_cutoff_.store(settings.cutoff, std::memory_order_release);
    effective_resonance_.store(settings.resonance, std::memory_order_release);
    effective_morph_.store(settings.morph, std::memory_order_release);
    for (std::size_t index = 0; index < sequencer_positions_.size(); ++index) {
        sequencer_positions_[index].store(engine_.sequencer_position(index),
            std::memory_order_release);
    }
}

void Plugin::update_meter(std::atomic<float>& meter, double peak, std::uint32_t frames) noexcept {
    const double decay = std::exp(-static_cast<double>(frames) / (sample_rate_ * 0.18));
    const double previous = meter.load(std::memory_order_acquire) * decay;
    meter.store(static_cast<float>(std::max(previous, peak)), std::memory_order_release);
}

void Plugin::render_segment(const clap_process& process_data, std::uint32_t start,
    std::uint32_t frames) noexcept {
    if (frames == 0 || process_data.audio_outputs_count == 0 || process_data.audio_outputs == nullptr)
        return;
    const clap_audio_buffer& buffer = process_data.audio_outputs[0];
    if (buffer.channel_count == 0)
        return;
    if (buffer.data32 != nullptr && buffer.data32[0] != nullptr)
        render_typed<float>(process_data, start, frames);
    else if (buffer.data64 != nullptr && buffer.data64[0] != nullptr)
        render_typed<double>(process_data, start, frames);
}

template <typename T>
void Plugin::render_typed(const clap_process& process_data, std::uint32_t start,
    std::uint32_t frames) noexcept {
    const clap_audio_buffer& output = process_data.audio_outputs[0];
    T** output_channels = nullptr;
    if constexpr (std::is_same_v<T, float>)
        output_channels = output.data32;
    else
        output_channels = output.data64;
    if (output_channels == nullptr || output_channels[0] == nullptr)
        return;

    const clap_audio_buffer* input = process_data.audio_inputs_count > 0 &&
        process_data.audio_inputs != nullptr ? &process_data.audio_inputs[0] : nullptr;
    const T* const* input_channels = nullptr;
    std::uint32_t input_channel_count = 0;
    if (input != nullptr) {
        input_channel_count = input->channel_count;
        if constexpr (std::is_same_v<T, float>)
            input_channels = input->data32;
        else
            input_channels = input->data64;
    }

    T* left = output_channels[0] + start;
    T* right = output.channel_count > 1 && output_channels[1] != nullptr
        ? output_channels[1] + start : nullptr;
    const double input_gain = std::pow(10.0, parameter_value(ParamId::input_volume) / 20.0);
    double input_peak = 0.0;
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const std::uint32_t index = start + frame;
        const T first = input_channels != nullptr && input_channel_count > 0 &&
            input_channels[0] != nullptr ? input_channels[0][index] : static_cast<T>(0);
        const T second = input_channels != nullptr && input_channel_count > 1 &&
            input_channels[1] != nullptr ? input_channels[1][index] : first;
        left[frame] = first;
        if (right != nullptr)
            right[frame] = second;
        const double first_sample = static_cast<double>(first);
        const double second_sample = static_cast<double>(second);
        if (std::isfinite(first_sample))
            input_peak = std::max(input_peak, std::abs(first_sample * input_gain));
        if (right != nullptr && std::isfinite(second_sample))
            input_peak = std::max(input_peak, std::abs(second_sample * input_gain));
    }
    engine_.process(left, right, frames);
    double output_peak = 0.0;
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const double left_sample = static_cast<double>(left[frame]);
        if (std::isfinite(left_sample))
            output_peak = std::max(output_peak, std::abs(left_sample));
        if (right != nullptr) {
            const double right_sample = static_cast<double>(right[frame]);
            if (std::isfinite(right_sample))
                output_peak = std::max(output_peak, std::abs(right_sample));
        }
    }
    update_meter(input_meter_, input_peak, frames);
    update_meter(output_meter_, output_peak, frames);
    publish_effective_settings();
}

void Plugin::begin_parameter_gesture(ParamId id) noexcept {
    if (!internal::valid_param(id))
        return;
    const int index = param_index(id);
    gui_gesture_active_[index].store(true, std::memory_order_release);
    enqueue_parameter_event(ParameterEventType::begin, id, parameter_value(id), 0);
}

void Plugin::set_parameter_from_gui(ParamId id, double value) noexcept {
    if (!internal::valid_param(id))
        return;
    const int index = param_index(id);
    value = coerce_param(id, value);
    values_[index].store(value, std::memory_order_release);
    parameters_dirty_.store(true, std::memory_order_release);
    const std::uint64_t epoch = parameter_epochs_[index].fetch_add(1, std::memory_order_acq_rel) + 1;
    enqueue_parameter_event(ParameterEventType::value, id, value, epoch);
    if (host_state_ != nullptr && host_state_->mark_dirty != nullptr)
        host_state_->mark_dirty(host_);
    request_flush();
    notify_editor();
}

void Plugin::end_parameter_gesture(ParamId id) noexcept {
    if (!internal::valid_param(id))
        return;
    const int index = param_index(id);
    gui_gesture_active_[index].store(false, std::memory_order_release);
    enqueue_parameter_event(ParameterEventType::end, id, parameter_value(id), 0);
}

void Plugin::request_flush() noexcept {
    if (host_params_ != nullptr && host_params_->request_flush != nullptr)
        host_params_->request_flush(host_);
    if (host_ != nullptr && host_->request_callback != nullptr)
        host_->request_callback(host_);
}

void Plugin::enqueue_parameter_event(ParameterEventType type, ParamId id, double value,
    std::uint64_t epoch) noexcept {
    const std::uint64_t head = parameter_queue_.head.load(std::memory_order_relaxed);
    const std::uint64_t tail = parameter_queue_.tail.load(std::memory_order_acquire);
    if (head - tail >= ParameterQueue::capacity) {
        if (type == ParameterEventType::value) {
            const int index = param_index(id);
            overflow_values_[index].store(value, std::memory_order_release);
            overflow_epochs_[index].store(epoch, std::memory_order_release);
        }
        request_flush();
        return;
    }
    parameter_queue_.events[head % ParameterQueue::capacity] = ParameterEvent{type, id, value, epoch};
    parameter_queue_.head.store(head + 1, std::memory_order_release);
    request_flush();
}

bool Plugin::emit_parameter_value(ParamId id, double value, std::uint64_t epoch,
    const clap_output_events* out) noexcept {
    const int index = param_index(id);
    if (index < 0 || epoch == 0 || epoch <= sent_value_epochs_[index] ||
        epoch != parameter_epochs_[index].load(std::memory_order_acquire))
        return true;
    if (out == nullptr || out->try_push == nullptr)
        return false;
    clap_event_param_value event{};
    event.header.size = sizeof(event);
    event.header.time = 0;
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = CLAP_EVENT_PARAM_VALUE;
    event.header.flags = CLAP_EVENT_IS_LIVE;
    event.param_id = static_cast<clap_id>(id);
    event.cookie = nullptr;
    event.note_id = -1;
    event.port_index = -1;
    event.channel = -1;
    event.key = -1;
    event.value = value;
    if (!out->try_push(out, &event.header))
        return false;
    sent_value_epochs_[index] = epoch;
    return true;
}

bool Plugin::emit_parameter_gesture(ParamId id, bool begin,
    const clap_output_events* out) noexcept {
    const int index = param_index(id);
    if (index < 0 || host_gesture_active_[index] == begin)
        return true;
    if (out == nullptr || out->try_push == nullptr)
        return false;
    clap_event_param_gesture event{};
    event.header.size = sizeof(event);
    event.header.time = 0;
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = static_cast<std::uint16_t>(begin ? CLAP_EVENT_PARAM_GESTURE_BEGIN
        : CLAP_EVENT_PARAM_GESTURE_END);
    event.header.flags = CLAP_EVENT_IS_LIVE;
    event.param_id = static_cast<clap_id>(id);
    if (!out->try_push(out, &event.header))
        return false;
    host_gesture_active_[index] = begin;
    return true;
}

bool Plugin::reconcile_parameter_gestures(const clap_output_events* out) noexcept {
    for (std::uint32_t index = 0; index < param_count; ++index) {
        const ParamId id = param_id_from_index(index);
        const int storage_index = param_index(id);
        const bool desired = gui_gesture_active_[storage_index].load(std::memory_order_acquire);
        if (desired == host_gesture_active_[storage_index])
            continue;
        if (!emit_parameter_gesture(id, desired, out))
            return false;
    }
    return true;
}

void Plugin::drain_parameter_queue(const clap_output_events* out) noexcept {
    if (parameter_queue_lock_.test_and_set(std::memory_order_acquire))
        return;
    struct Unlock {
        std::atomic_flag& flag;
        ~Unlock() { flag.clear(std::memory_order_release); }
    } unlock{parameter_queue_lock_};

    while (true) {
        const std::uint64_t tail = parameter_queue_.tail.load(std::memory_order_relaxed);
        if (tail == parameter_queue_.head.load(std::memory_order_acquire))
            break;
        const ParameterEvent& event = parameter_queue_.events[tail % ParameterQueue::capacity];
        bool pushed = false;
        switch (event.type) {
            case ParameterEventType::begin:
                pushed = emit_parameter_gesture(event.id, true, out);
                break;
            case ParameterEventType::value:
                pushed = emit_parameter_value(event.id, event.value, event.epoch, out);
                break;
            case ParameterEventType::end:
                pushed = emit_parameter_gesture(event.id, false, out);
                break;
        }
        if (!pushed)
            return;
        parameter_queue_.tail.store(tail + 1, std::memory_order_release);
    }

    for (std::uint32_t index = 0; index < param_count; ++index) {
        const ParamId id = param_id_from_index(index);
        const int storage_index = param_index(id);
        const std::uint64_t epoch = overflow_epochs_[storage_index].load(std::memory_order_acquire);
        if (epoch == 0 || epoch <= sent_value_epochs_[storage_index])
            continue;
        if (!emit_parameter_value(id, overflow_values_[storage_index].load(std::memory_order_acquire),
            epoch, out))
            return;
    }
    (void)reconcile_parameter_gestures(out);
}

void Plugin::notify_editor() noexcept {
    editor_refresh_pending_.store(true, std::memory_order_release);
    if (host_ != nullptr && host_->request_callback != nullptr)
        host_->request_callback(host_);
}

void Plugin::refresh_editor() noexcept {
    std::lock_guard<std::mutex> lock(editor_mutex_);
    if (editor_ != nullptr && editor_refresh_pending_.exchange(false, std::memory_order_acq_rel))
        editor_->refresh();
}

}
