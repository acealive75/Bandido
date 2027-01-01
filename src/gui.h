#pragma once

#include "parameters.h"

#include <clap/clap.h>

#include <cstddef>
#include <cstdint>

namespace bandido {

class GuiDelegate {
public:
    virtual ~GuiDelegate() = default;
    virtual double parameter_value(ParamId id) const noexcept = 0;
    virtual double effective_parameter_value(ParamId id) const noexcept {
        return parameter_value(id);
    }
    virtual int sequencer_position(std::size_t) const noexcept {
        return -1;
    }
    virtual double input_level() const noexcept { return 0.0; }
    virtual double output_level() const noexcept { return 0.0; }
    virtual void begin_parameter_gesture(ParamId id) noexcept = 0;
    virtual void set_parameter_from_gui(ParamId id, double value) noexcept = 0;
    virtual void end_parameter_gesture(ParamId id) noexcept = 0;
};

class Editor {
public:
    virtual ~Editor() = default;
    virtual void refresh() noexcept = 0;
    virtual bool set_parent(const clap_window& window) noexcept = 0;
    virtual bool set_transient(const clap_window& window) noexcept = 0;
    virtual void suggest_title(const char* title) noexcept = 0;
    virtual bool show() noexcept = 0;
    virtual bool hide() noexcept = 0;
    virtual bool set_scale(double scale) noexcept = 0;
    virtual bool get_size(std::uint32_t* width, std::uint32_t* height) const noexcept = 0;
    virtual bool can_resize() const noexcept = 0;
    virtual bool get_resize_hints(clap_gui_resize_hints* hints) const noexcept = 0;
    virtual bool adjust_size(std::uint32_t* width, std::uint32_t* height) noexcept = 0;
    virtual bool set_size(std::uint32_t width, std::uint32_t height) noexcept = 0;
};

constexpr std::uint32_t editor_base_width = 1040;
constexpr std::uint32_t editor_base_height = 720;
constexpr double editor_min_scale = 0.65;
constexpr double editor_max_scale = 3.0;

Editor* create_editor(GuiDelegate& delegate) noexcept;

}
