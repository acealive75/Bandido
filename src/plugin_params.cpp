#include "plugin.h"
#include "plugin_internal.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace bandido {
namespace {

constexpr std::uint32_t state_version = 9;
constexpr std::size_t state_header_v1_size = 48;
constexpr std::size_t state_header_v2_size = 192;
constexpr std::size_t state_header_v3_size = 264;
constexpr std::size_t state_header_v4_size = 456;
constexpr std::size_t state_header_v5_size = 480;
constexpr std::size_t state_header_v6_size = 504;
constexpr std::size_t state_header_v7_size = 512;
constexpr std::size_t state_header_v8_size = 520;
constexpr std::size_t state_header_size = 528;

bool parse_number(const char* text, double& value, const char*& end) noexcept {
    char* parsed_end = nullptr;
    errno = 0;
    value = std::strtod(text, &parsed_end);
    if (parsed_end == text || errno == ERANGE || !std::isfinite(value))
        return false;
    end = parsed_end;
    return true;
}

void skip_spaces(const char*& text) noexcept {
    while (*text == ' ' || *text == '\t')
        ++text;
}

bool is_speed_param(ParamId id) noexcept {
    return lfo_slot(id) == 2;
}

bool is_strength_param(ParamId id) noexcept {
    return id == ParamId::resonance || id == ParamId::drive || lfo_slot(id) == 3;
}

bool is_phase_param(ParamId id) noexcept {
    return lfo_slot(id) == 4;
}

bool is_mode_param(ParamId id) noexcept {
    return lfo_slot(id) == 0;
}

bool is_glide_param(ParamId id) noexcept {
    return sequencer_glide_group(id) >= 0;
}

bool is_swing_param(ParamId id) noexcept {
    return swing_group(id) >= 0;
}

bool is_toggle_param(ParamId id) noexcept {
    const int slot = lfo_slot(id);
    return slot == 6 || slot == 8;
}

bool is_shape_param(ParamId id) noexcept {
    return lfo_slot(id) == 1;
}

bool is_direction_param(ParamId id) noexcept {
    return lfo_slot(id) == 5;
}

bool is_division_param(ParamId id) noexcept {
    return lfo_slot(id) == 7;
}

const char* shape_name(std::uint32_t shape) noexcept {
    constexpr const char* names[] = {
        "Sine", "Triangle", "Saw", "Square", "Ramp", "Random", "Smooth Random"
    };
    return names[std::min(shape, 6u)];
}

const char* direction_name(std::uint32_t direction) noexcept {
    constexpr const char* names[] = {"Negative", "Centered", "Positive"};
    return names[std::min(direction, 2u)];
}

const char* division_name(std::uint32_t division) noexcept {
    return tempo_division_names[std::min(division, tempo_division_count - 1)];
}

const char* glide_name(std::uint32_t glide) noexcept {
    constexpr const char* names[] = {"Off", "Slow", "Med", "Fast"};
    return names[std::min(glide, 3u)];
}

}

std::uint32_t Plugin::params_count_entry(const clap_plugin*) noexcept {
    return param_count;
}

bool Plugin::params_get_info_entry(const clap_plugin* plugin, std::uint32_t index,
    clap_param_info* info) noexcept {
    if (from(plugin) == nullptr || info == nullptr || index >= param_count)
        return false;
    const ParamId id = param_id_from_index(index);
    *info = clap_param_info{};
    info->id = static_cast<clap_id>(id);
    info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_REQUIRES_PROCESS;
    if (is_stepped_param(id))
        info->flags |= CLAP_PARAM_IS_STEPPED;
    info->cookie = nullptr;
    internal::copy_text(info->name, sizeof(info->name), param_name(id));
    internal::copy_text(info->module, sizeof(info->module), param_module(id));
    info->min_value = param_min(id);
    info->max_value = param_max(id);
    info->default_value = param_default(id);
    return true;
}

bool Plugin::params_get_value_entry(const clap_plugin* plugin, clap_id id, double* value) noexcept {
    Plugin* self = from(plugin);
    const ParamId param = static_cast<ParamId>(id);
    if (self == nullptr || value == nullptr || !internal::valid_param(param))
        return false;
    *value = self->parameter_value(param);
    return true;
}

bool Plugin::params_value_to_text_entry(const clap_plugin* plugin, clap_id id, double value,
    char* out, std::uint32_t capacity) noexcept {
    const ParamId param = static_cast<ParamId>(id);
    if (from(plugin) == nullptr || out == nullptr || capacity == 0 || !internal::valid_param(param))
        return false;
    value = coerce_param(param, value);
    if (param == ParamId::cutoff) {
        if (value >= 1000.0)
            std::snprintf(out, capacity, "%.2f kHz", value / 1000.0);
        else
            std::snprintf(out, capacity, "%.0f Hz", value);
        return true;
    }
    if (param == ParamId::drive_mode) {
        internal::copy_text(out, capacity, value >= 1.5 ? "Analogue Clip" :
            value >= 0.5 ? "Hot Tape" : "Filter Drive");
        return true;
    }
    if (is_volume_param(param)) {
        std::snprintf(out, capacity, "%.1f dB", value);
        return true;
    }
    if (is_swing_param(param)) {
        if (value <= 0.0)
            internal::copy_text(out, capacity, "Off");
        else
            std::snprintf(out, capacity, "%.0f %%", 50.0 + 25.0 * value);
        return true;
    }
    if (is_glide_param(param)) {
        internal::copy_text(out, capacity, glide_name(static_cast<std::uint32_t>(value)));
        return true;
    }
    if (is_mode_param(param)) {
        internal::copy_text(out, capacity, value >= 1.5 ? "SEQ" : value >= 0.5 ? "Ein" : "Aus");
        return true;
    }
    if (is_strength_param(param)) {
        std::snprintf(out, capacity, "%.0f %%", value * 100.0);
        return true;
    }
    if (param == ParamId::slope) {
        internal::copy_text(out, capacity, value >= 0.5 ? "24 dB" : "12 dB");
        return true;
    }
    if (param == ParamId::morph) {
        if (value <= 0.0)
            internal::copy_text(out, capacity, "LP");
        else if (value >= 2.0)
            internal::copy_text(out, capacity, "HP");
        else if (value == 1.0)
            internal::copy_text(out, capacity, "BP");
        else if (value < 1.0)
            std::snprintf(out, capacity, "LP-BP %.0f %%", value * 100.0);
        else
            std::snprintf(out, capacity, "BP-HP %.0f %%", (value - 1.0) * 100.0);
        return true;
    }
    if (is_speed_param(param)) {
        std::snprintf(out, capacity, "%.3f Hz", value);
        return true;
    }
    if (is_phase_param(param)) {
        std::snprintf(out, capacity, "%.0f °", value * 360.0);
        return true;
    }
    if (is_toggle_param(param)) {
        internal::copy_text(out, capacity, value >= 0.5 ? "Ein" : "Aus");
        return true;
    }
    if (is_shape_param(param)) {
        internal::copy_text(out, capacity, shape_name(static_cast<std::uint32_t>(value)));
        return true;
    }
    if (is_direction_param(param)) {
        internal::copy_text(out, capacity, direction_name(static_cast<std::uint32_t>(value)));
        return true;
    }
    if (is_division_param(param)) {
        internal::copy_text(out, capacity, division_name(static_cast<std::uint32_t>(value)));
        return true;
    }
    return false;
}

bool Plugin::params_text_to_value_entry(const clap_plugin* plugin, clap_id id,
    const char* text, double* value) noexcept {
    const ParamId param = static_cast<ParamId>(id);
    if (from(plugin) == nullptr || text == nullptr || value == nullptr || !internal::valid_param(param))
        return false;
    skip_spaces(text);
    if (*text == '\0')
        return false;

    if (param == ParamId::drive_mode) {
        if (internal::text_equals(text, "Filter Drive") ||
            internal::text_equals(text, "Vintage Drive") ||
            internal::text_equals(text, "Vintage") ||
            internal::text_equals(text, "Vintage Overdrive")) {
            *value = 0.0;
            return true;
        }
        if (internal::text_equals(text, "Hot Tape") ||
            internal::text_equals(text, "Tape") ||
            internal::text_equals(text, "Tape Saturation")) {
            *value = 1.0;
            return true;
        }
        if (internal::text_equals(text, "Analogue Clip") ||
            internal::text_equals(text, "Soft Clip")) {
            *value = 2.0;
            return true;
        }
        return false;
    }
    if (param == ParamId::slope) {
        if (internal::text_equals(text, "12") || internal::text_equals(text, "12 dB")) {
            *value = 0.0;
            return true;
        }
        if (internal::text_equals(text, "24") || internal::text_equals(text, "24 dB")) {
            *value = 1.0;
            return true;
        }
    }
    if (param == ParamId::morph) {
        if (internal::text_equals(text, "LP")) {
            *value = 0.0;
            return true;
        }
        if (internal::text_equals(text, "BP")) {
            *value = 1.0;
            return true;
        }
        if (internal::text_equals(text, "HP")) {
            *value = 2.0;
            return true;
        }
        if (std::strncmp(text, "LP-BP", 5) == 0 || std::strncmp(text, "BP-HP", 5) == 0) {
            const bool second_section = text[0] == 'B';
            const char* end = text + 5;
            double percentage = 0.0;
            if (!parse_number(end, percentage, end))
                return false;
            skip_spaces(end);
            if (*end == '%')
                ++end;
            skip_spaces(end);
            if (*end != '\0')
                return false;
            *value = second_section ? 1.0 + percentage / 100.0 : percentage / 100.0;
            *value = coerce_param(param, *value);
            return true;
        }
    }

    if (is_swing_param(param) &&
        (internal::text_equals(text, "Off") || internal::text_equals(text, "Aus"))) {
        *value = 0.0;
        return true;
    }
    if (is_glide_param(param)) {
        for (std::uint32_t index = 0; index < 4; ++index) {
            if (internal::text_equals(text, glide_name(index))) {
                *value = static_cast<double>(index);
                return true;
            }
        }
    }
    if (is_mode_param(param)) {
        if (internal::text_equals(text, "SEQ")) {
            *value = 2.0;
            return true;
        }
        if (internal::text_equals(text, "Ein") || internal::text_equals(text, "On") ||
            internal::text_equals(text, "An")) {
            *value = 1.0;
            return true;
        }
        if (internal::text_equals(text, "Aus") || internal::text_equals(text, "Off")) {
            *value = 0.0;
            return true;
        }
    }
    if (is_toggle_param(param)) {
        if (internal::text_equals(text, "Ein") || internal::text_equals(text, "On")) {
            *value = 1.0;
            return true;
        }
        if (internal::text_equals(text, "Aus") || internal::text_equals(text, "Off")) {
            *value = 0.0;
            return true;
        }
    }
    if (is_shape_param(param)) {
        for (std::uint32_t index = 0; index < 7; ++index) {
            if (internal::text_equals(text, shape_name(index))) {
                *value = static_cast<double>(index);
                return true;
            }
        }
    }
    if (is_direction_param(param)) {
        for (std::uint32_t index = 0; index < 3; ++index) {
            if (internal::text_equals(text, direction_name(index))) {
                *value = static_cast<double>(index);
                return true;
            }
        }
    }
    if (is_division_param(param)) {
        for (std::uint32_t index = 0; index < tempo_division_count; ++index) {
            if (internal::text_equals(text, division_name(index))) {
                *value = static_cast<double>(index);
                return true;
            }
        }
    }

    const char* end = nullptr;
    double parsed = 0.0;
    if (!parse_number(text, parsed, end))
        return false;
    skip_spaces(end);
    if (is_swing_param(param)) {
        if (*end == '%') {
            ++end;
            skip_spaces(end);
        }
        if (*end != '\0')
            return false;
        parsed = (parsed - 50.0) / 25.0;
    } else if (is_volume_param(param)) {
        if (*end != '\0' && !internal::text_equals(end, "dB"))
            return false;
    } else if (param == ParamId::cutoff) {
        if (internal::text_equals(end, "kHz")) {
            parsed *= 1000.0;
        } else if (internal::text_equals(end, "Hz")) {
            parsed *= 1.0;
        } else if (*end != '\0') {
            return false;
        }
    } else if (is_speed_param(param)) {
        if (*end != '\0' && !internal::text_equals(end, "Hz"))
            return false;
    } else if (is_strength_param(param)) {
        if (*end == '%') {
            parsed /= 100.0;
            ++end;
            skip_spaces(end);
        }
        if (*end != '\0')
            return false;
    } else if (is_phase_param(param)) {
        if (*end != '\0') {
            if (internal::text_equals(end, "°") || internal::text_equals(end, "deg"))
                parsed /= 360.0;
            else if (internal::text_equals(end, "%"))
                parsed /= 100.0;
            else
                return false;
        }
    } else if (param == ParamId::slope) {
        if (parsed == 12.0)
            parsed = 0.0;
        else if (parsed == 24.0)
            parsed = 1.0;
        if (*end != '\0')
            return false;
    } else if (*end != '\0') {
        return false;
    }
    *value = coerce_param(param, parsed);
    return true;
}

void Plugin::params_flush_entry(const clap_plugin* plugin, const clap_input_events* in,
    const clap_output_events* out) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return;
    self->drain_parameter_queue(out);
    if (in == nullptr || in->size == nullptr || in->get == nullptr)
        return;
    const std::uint32_t count = in->size(in);
    for (std::uint32_t index = 0; index < count; ++index) {
        const clap_event_header* header = in->get(in, index);
        if (header != nullptr && header->space_id == CLAP_CORE_EVENT_SPACE_ID &&
            header->type == CLAP_EVENT_PARAM_VALUE && header->size >= sizeof(clap_event_param_value)) {
            const auto& event = *reinterpret_cast<const clap_event_param_value*>(header);
            self->apply_parameter(static_cast<ParamId>(event.param_id), event.value);
        }
    }
}

std::uint32_t Plugin::audio_ports_count_entry(const clap_plugin* plugin, bool) noexcept {
    return from(plugin) != nullptr ? 1 : 0;
}

bool Plugin::audio_ports_get_entry(const clap_plugin* plugin, std::uint32_t index,
    bool is_input, clap_audio_port_info* info) noexcept {
    if (from(plugin) == nullptr || info == nullptr || index != 0)
        return false;
    *info = clap_audio_port_info{};
    info->id = 0;
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    internal::copy_text(info->name, sizeof(info->name), is_input ? "Audio Input" : "Audio Output");
    return true;
}

bool Plugin::state_save_entry(const clap_plugin* plugin, const clap_ostream* stream) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || stream == nullptr || stream->write == nullptr)
        return false;
    try {
        std::vector<std::uint8_t> data;
        data.reserve(state_header_size);
        data.insert(data.end(), {'B', 'D', 'F', '1'});
        internal::append_u32(data, state_version);
        for (std::uint32_t index = 0; index < param_count; ++index) {
            const double value = self->parameter_value(param_id_from_index(index));
            std::uint64_t bits = 0;
            static_assert(sizeof(bits) == sizeof(value), "unexpected double size");
            std::memcpy(&bits, &value, sizeof(bits));
            internal::append_u64(data, bits);
        }
        return internal::write_all(stream, data.data(), data.size());
    } catch (...) {
        return false;
    }
}

bool Plugin::state_load_entry(const clap_plugin* plugin, const clap_istream* stream) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || stream == nullptr || stream->read == nullptr)
        return false;
    try {
        std::array<std::uint8_t, state_header_size> data{};
        if (!internal::read_all(stream, data.data(), 8) ||
            data[0] != 'B' || data[1] != 'D' || data[2] != 'F' || data[3] != '1')
            return false;
        const std::uint32_t version = internal::read_u32(data.data() + 4);
        std::size_t header_size = 0;
        std::uint32_t value_count = 0;
        if (version == 1) {
            header_size = state_header_v1_size;
            value_count = 5;
        } else if (version == 2) {
            header_size = state_header_v2_size;
            value_count = 23;
        } else if (version == 3) {
            header_size = state_header_v3_size;
            value_count = 32;
        } else if (version == 4) {
            header_size = state_header_v4_size;
            value_count = 56;
        } else if (version == 5) {
            header_size = state_header_v5_size;
            value_count = 59;
        } else if (version == 6) {
            header_size = state_header_v6_size;
            value_count = 62;
        } else if (version == 7) {
            header_size = state_header_v7_size;
            value_count = 63;
        } else if (version == 8) {
            header_size = state_header_v8_size;
            value_count = 64;
        } else if (version == state_version) {
            header_size = state_header_size;
            value_count = param_count;
        } else {
            return false;
        }
        if (!internal::read_all(stream, data.data() + 8, header_size - 8))
            return false;
        for (std::uint32_t index = 0; index < param_count; ++index) {
            const ParamId id = param_id_from_index(index);
            double value = param_default(id);
            if (index < value_count) {
                const std::uint64_t bits = internal::read_u64(data.data() + 8 + index * 8);
                std::memcpy(&value, &bits, sizeof(value));
            }
            self->values_[index].store(coerce_param(id, value), std::memory_order_release);
        }
        self->parameters_dirty_.store(true, std::memory_order_release);
        if (self->host_params_ != nullptr && self->host_params_->rescan != nullptr)
            self->host_params_->rescan(self->host_, CLAP_PARAM_RESCAN_VALUES);
        self->notify_editor();
        self->request_flush();
        return true;
    } catch (...) {
        return false;
    }
}

}
