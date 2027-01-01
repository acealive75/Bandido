#pragma once

#include "filter_engine.h"
#include "gui.h"
#include "parameters.h"

#include <clap/clap.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace bandido {

class Plugin final : public GuiDelegate {
public:
    explicit Plugin(const clap_host* host) noexcept;
    ~Plugin() override;

    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    const clap_plugin* plugin_interface() const noexcept { return &plugin_; }
    static const clap_plugin_descriptor* descriptor() noexcept;

    bool init() noexcept;
    bool activate(double sample_rate, std::uint32_t min_frames, std::uint32_t max_frames) noexcept;
    void deactivate() noexcept;
    bool start_processing() noexcept;
    void stop_processing() noexcept;
    void reset() noexcept;
    clap_process_status process(const clap_process* process_data) noexcept;
    void on_main_thread() noexcept;
    const void* get_extension(const char* id) const noexcept;

    double parameter_value(ParamId id) const noexcept override;
    double effective_parameter_value(ParamId id) const noexcept override;
    int sequencer_position(std::size_t index) const noexcept override;
    double input_level() const noexcept override;
    double output_level() const noexcept override;
    void begin_parameter_gesture(ParamId id) noexcept override;
    void set_parameter_from_gui(ParamId id, double value) noexcept override;
    void end_parameter_gesture(ParamId id) noexcept override;

private:
    enum class ParameterEventType : std::uint8_t { begin, value, end };

    struct ParameterEvent {
        ParameterEventType type = ParameterEventType::value;
        ParamId id = ParamId::cutoff;
        double value = 0.0;
        std::uint64_t epoch = 0;
    };

    struct ParameterQueue {
        static constexpr std::size_t capacity = 128;
        std::array<ParameterEvent, capacity> events{};
        std::atomic<std::uint64_t> head{0};
        std::atomic<std::uint64_t> tail{0};
    };

    const clap_host* host_ = nullptr;
    const clap_host_params* host_params_ = nullptr;
    const clap_host_state* host_state_ = nullptr;
    clap_plugin plugin_{};
    FilterEngine engine_;

    std::atomic<bool> active_{false};
    std::atomic<bool> processing_{false};
    double sample_rate_ = 48000.0;
    std::array<std::atomic<double>, param_storage_count> values_{};
    std::atomic<bool> parameters_dirty_{true};
    std::atomic<double> effective_cutoff_{param_default(ParamId::cutoff)};
    std::atomic<double> effective_resonance_{param_default(ParamId::resonance)};
    std::atomic<double> effective_morph_{param_default(ParamId::morph)};
    std::array<std::atomic<int>, 3> sequencer_positions_{};
    std::atomic<float> input_meter_{0.0f};
    std::atomic<float> output_meter_{0.0f};

    double transport_tempo_ = 120.0;
    double last_song_position_ = -1.0;
    std::uint32_t last_transport_frames_ = 0;
    bool transport_valid_ = false;
    std::int64_t last_steady_time_ = -1;
    std::uint32_t last_steady_frames_ = 0;

    ParameterQueue parameter_queue_;
    std::atomic_flag parameter_queue_lock_ = ATOMIC_FLAG_INIT;
    std::array<std::atomic<std::uint64_t>, param_storage_count> parameter_epochs_{};
    std::array<std::atomic<std::uint64_t>, param_storage_count> overflow_epochs_{};
    std::array<std::atomic<double>, param_storage_count> overflow_values_{};
    std::array<std::atomic<bool>, param_storage_count> gui_gesture_active_{};
    std::uint64_t sent_value_epochs_[param_storage_count] = {};
    bool host_gesture_active_[param_storage_count] = {};

    std::mutex editor_mutex_;
    Editor* editor_ = nullptr;
    std::atomic<bool> editor_refresh_pending_{false};

    static Plugin* from(const clap_plugin* plugin) noexcept;
    static bool init_entry(const clap_plugin* plugin) noexcept;
    static void destroy_entry(const clap_plugin* plugin) noexcept;
    static bool activate_entry(const clap_plugin* plugin, double sample_rate,
        std::uint32_t min_frames, std::uint32_t max_frames) noexcept;
    static void deactivate_entry(const clap_plugin* plugin) noexcept;
    static bool start_processing_entry(const clap_plugin* plugin) noexcept;
    static void stop_processing_entry(const clap_plugin* plugin) noexcept;
    static void reset_entry(const clap_plugin* plugin) noexcept;
    static clap_process_status process_entry(const clap_plugin* plugin,
        const clap_process* process_data) noexcept;
    static const void* get_extension_entry(const clap_plugin* plugin, const char* id) noexcept;
    static void on_main_thread_entry(const clap_plugin* plugin) noexcept;

    void apply_parameter(ParamId id, double value) noexcept;
    void apply_pending_parameters() noexcept;
    FilterSettings current_settings() const noexcept;
    LfoSettings current_lfo_settings(std::size_t index) const noexcept;
    SequencerSettings current_sequencer_settings(std::size_t index) const noexcept;
    void handle_event(const clap_event_header* header, std::uint32_t frames) noexcept;
    void handle_transport(const clap_event_transport& transport, std::uint32_t frames) noexcept;
    void handle_steady_time(std::int64_t steady_time, std::uint32_t frames) noexcept;
    void publish_effective_settings() noexcept;
    void update_meter(std::atomic<float>& meter, double peak, std::uint32_t frames) noexcept;
    void render_segment(const clap_process& process_data, std::uint32_t start,
        std::uint32_t frames) noexcept;
    template <typename T>
    void render_typed(const clap_process& process_data, std::uint32_t start,
        std::uint32_t frames) noexcept;

    void enqueue_parameter_event(ParameterEventType type, ParamId id, double value,
        std::uint64_t epoch) noexcept;
    void drain_parameter_queue(const clap_output_events* out) noexcept;
    bool emit_parameter_value(ParamId id, double value, std::uint64_t epoch,
        const clap_output_events* out) noexcept;
    bool emit_parameter_gesture(ParamId id, bool begin,
        const clap_output_events* out) noexcept;
    bool reconcile_parameter_gestures(const clap_output_events* out) noexcept;
    void request_flush() noexcept;
    void notify_editor() noexcept;
    void refresh_editor() noexcept;

    static std::uint32_t params_count_entry(const clap_plugin* plugin) noexcept;
    static bool params_get_info_entry(const clap_plugin* plugin, std::uint32_t index,
        clap_param_info* info) noexcept;
    static bool params_get_value_entry(const clap_plugin* plugin, clap_id id, double* value) noexcept;
    static bool params_value_to_text_entry(const clap_plugin* plugin, clap_id id, double value,
        char* out, std::uint32_t capacity) noexcept;
    static bool params_text_to_value_entry(const clap_plugin* plugin, clap_id id,
        const char* text, double* value) noexcept;
    static void params_flush_entry(const clap_plugin* plugin, const clap_input_events* in,
        const clap_output_events* out) noexcept;

    static std::uint32_t audio_ports_count_entry(const clap_plugin* plugin, bool is_input) noexcept;
    static bool audio_ports_get_entry(const clap_plugin* plugin, std::uint32_t index,
        bool is_input, clap_audio_port_info* info) noexcept;

    static bool state_save_entry(const clap_plugin* plugin, const clap_ostream* stream) noexcept;
    static bool state_load_entry(const clap_plugin* plugin, const clap_istream* stream) noexcept;

    static bool gui_is_api_supported_entry(const clap_plugin* plugin, const char* api,
        bool is_floating) noexcept;
    static bool gui_get_preferred_api_entry(const clap_plugin* plugin, const char** api,
        bool* is_floating) noexcept;
    static bool gui_create_entry(const clap_plugin* plugin, const char* api,
        bool is_floating) noexcept;
    static void gui_destroy_entry(const clap_plugin* plugin) noexcept;
    static bool gui_set_scale_entry(const clap_plugin* plugin, double scale) noexcept;
    static bool gui_get_size_entry(const clap_plugin* plugin, std::uint32_t* width,
        std::uint32_t* height) noexcept;
    static bool gui_can_resize_entry(const clap_plugin* plugin) noexcept;
    static bool gui_get_resize_hints_entry(const clap_plugin* plugin,
        clap_gui_resize_hints* hints) noexcept;
    static bool gui_adjust_size_entry(const clap_plugin* plugin, std::uint32_t* width,
        std::uint32_t* height) noexcept;
    static bool gui_set_size_entry(const clap_plugin* plugin, std::uint32_t width,
        std::uint32_t height) noexcept;
    static bool gui_set_parent_entry(const clap_plugin* plugin, const clap_window* window) noexcept;
    static bool gui_set_transient_entry(const clap_plugin* plugin, const clap_window* window) noexcept;
    static void gui_suggest_title_entry(const clap_plugin* plugin, const char* title) noexcept;
    static bool gui_show_entry(const clap_plugin* plugin) noexcept;
    static bool gui_hide_entry(const clap_plugin* plugin) noexcept;

    clap_plugin_params params_extension_{};
    clap_plugin_audio_ports audio_ports_extension_{};
    clap_plugin_state state_extension_{};
    clap_plugin_gui gui_extension_{};
};

}
