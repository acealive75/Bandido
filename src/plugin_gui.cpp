#include "plugin.h"

#include <cstring>

namespace bandido {

bool Plugin::gui_is_api_supported_entry(const clap_plugin* plugin, const char* api,
    bool is_floating) noexcept {
    if (from(plugin) == nullptr || api == nullptr)
        return false;
#if defined(_WIN32)
    const bool supported = std::strcmp(api, CLAP_WINDOW_API_WIN32) == 0;
#else
    const bool supported = false;
#endif
    return supported && !is_floating;
}

bool Plugin::gui_get_preferred_api_entry(const clap_plugin* plugin, const char** api,
    bool* is_floating) noexcept {
    if (from(plugin) == nullptr || api == nullptr || is_floating == nullptr)
        return false;
#if defined(_WIN32)
    *api = CLAP_WINDOW_API_WIN32;
    *is_floating = false;
    return true;
#else
    (void)api;
    (void)is_floating;
    return false;
#endif
}

bool Plugin::gui_create_entry(const clap_plugin* plugin, const char* api,
    bool is_floating) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || api == nullptr || is_floating ||
        !self->gui_is_api_supported_entry(plugin, api, false))
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    if (self->editor_ != nullptr)
        return false;
    self->editor_ = create_editor(*self);
    self->editor_refresh_pending_ = true;
    return self->editor_ != nullptr;
}

void Plugin::gui_destroy_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    delete self->editor_;
    self->editor_ = nullptr;
}

bool Plugin::gui_set_scale_entry(const clap_plugin* plugin, double scale) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->set_scale(scale);
}

bool Plugin::gui_get_size_entry(const clap_plugin* plugin, std::uint32_t* width,
    std::uint32_t* height) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || width == nullptr || height == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->get_size(width, height);
}

bool Plugin::gui_can_resize_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->can_resize();
}

bool Plugin::gui_get_resize_hints_entry(const clap_plugin* plugin,
    clap_gui_resize_hints* hints) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || hints == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->get_resize_hints(hints);
}

bool Plugin::gui_adjust_size_entry(const clap_plugin* plugin, std::uint32_t* width,
    std::uint32_t* height) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || width == nullptr || height == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->adjust_size(width, height);
}

bool Plugin::gui_set_size_entry(const clap_plugin* plugin, std::uint32_t width,
    std::uint32_t height) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->set_size(width, height);
}

bool Plugin::gui_set_parent_entry(const clap_plugin* plugin, const clap_window* window) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || window == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->set_parent(*window);
}

bool Plugin::gui_set_transient_entry(const clap_plugin* plugin, const clap_window* window) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr || window == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->set_transient(*window);
}

void Plugin::gui_suggest_title_entry(const clap_plugin* plugin, const char* title) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    if (self->editor_ != nullptr)
        self->editor_->suggest_title(title);
}

bool Plugin::gui_show_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->show();
}

bool Plugin::gui_hide_entry(const clap_plugin* plugin) noexcept {
    Plugin* self = from(plugin);
    if (self == nullptr)
        return false;
    std::lock_guard<std::mutex> lock(self->editor_mutex_);
    return self->editor_ != nullptr && self->editor_->hide();
}

}
