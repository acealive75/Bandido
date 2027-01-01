#include "gui.h"

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <new>

namespace bandido {
namespace {

constexpr wchar_t window_class_name[] = L"BandidoVintageAutoFilterWindow";
constexpr UINT_PTR refresh_timer_id = 1;
constexpr double content_base_width = 960.0;
constexpr double side_column_width = (editor_base_width - content_base_width) * 0.5;
constexpr double track_x = 260.0;
constexpr double track_width = 480.0;
constexpr double track_height = 22.0;
constexpr double row_y[6] = {74.0, 120.0, 166.0, 212.0, 264.0, 310.0};
constexpr double meter_top = 74.0;
constexpr double meter_bottom = 342.0;
constexpr double left_meter_x = -34.0;
constexpr double right_meter_x = content_base_width + 24.0;
constexpr double meter_width = 10.0;
constexpr double slope_x = 790.0;
constexpr double slope_y = 24.0;
constexpr double slope_height = 30.0;
constexpr double slope_button_width = 64.0;
constexpr double panel_y = 356.0;
constexpr double panel_width = 300.0;
constexpr double panel_height = 322.0;
constexpr double panel_x[3] = {24.0, 336.0, 648.0};
constexpr double lfo_track_offset = 86.0;
constexpr double lfo_track_width = 122.0;
constexpr double sequencer_track_y = panel_y + 234.0;
constexpr double sequencer_track_height = 64.0;
constexpr double sequencer_step_stride = 34.0;
constexpr double sequencer_step_width = 26.0;
constexpr int division_count = static_cast<int>(tempo_division_count);
constexpr int division_ui_count = static_cast<int>(tempo_division_ui_count);

HINSTANCE module_handle = nullptr;
std::mutex module_mutex;
unsigned module_users = 0;

void shutdown_editor() noexcept;

HINSTANCE get_module_handle() noexcept {
    HINSTANCE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&get_module_handle), &module);
    return module;
}

struct RectD {
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
};

struct Layout {
    double scale = 1.0;
    double offset_x = 0.0;
    double offset_y = 0.0;

    explicit Layout(const RECT& client) noexcept {
        const double width = std::max<LONG>(1, client.right - client.left);
        const double height = std::max<LONG>(1, client.bottom - client.top);
        scale = std::max(0.01, std::min(width / editor_base_width, height / editor_base_height));
        offset_x = (width - editor_base_width * scale) * 0.5 + side_column_width * scale;
        offset_y = (height - editor_base_height * scale) * 0.5;
    }

    int x(double value) const noexcept {
        return static_cast<int>(std::lround(offset_x + value * scale));
    }

    int y(double value) const noexcept {
        return static_cast<int>(std::lround(offset_y + value * scale));
    }

    int length(double value) const noexcept {
        return std::max(1, static_cast<int>(std::lround(value * scale)));
    }

    RECT rect(double left, double top, double right, double bottom) const noexcept {
        return RECT{x(left), y(top), x(right), y(bottom)};
    }

    RECT rect(const RectD& value) const noexcept {
        return rect(value.left, value.top, value.right, value.bottom);
    }

    POINT point(POINT client_point) const noexcept {
        return POINT{
            static_cast<LONG>((client_point.x - offset_x) / scale),
            static_cast<LONG>((client_point.y - offset_y) / scale)
        };
    }
};

enum class HitKind {
    none,
    main_slider,
    slope,
    drive_mode,
    lfo_slider,
    lfo_button,
    sequencer_slider,
    sequencer_glide,
    sync_swing
};

struct Hit {
    HitKind kind = HitKind::none;
    int index = -1;
    int slot = -1;
    ParamId id = ParamId::cutoff;
};

bool inside(POINT point, const RectD& rect) noexcept {
    return point.x >= rect.left && point.x <= rect.right &&
        point.y >= rect.top && point.y <= rect.bottom;
}

bool same_hit(const Hit& a, HitKind kind, int index, int slot) noexcept {
    return a.kind == kind && a.index == index && a.slot == slot;
}

class Win32Editor final : public Editor {
public:
    explicit Win32Editor(GuiDelegate& delegate) noexcept : delegate_(delegate) {}

    ~Win32Editor() override {
        destroy_window();
        shutdown_editor();
    }

    void refresh() noexcept override {
        if (hwnd_ != nullptr)
            InvalidateRect(hwnd_, nullptr, FALSE);
    }

    bool set_parent(const clap_window& window) noexcept override {
        if (window.api == nullptr || std::strcmp(window.api, CLAP_WINDOW_API_WIN32) != 0 ||
            window.win32 == nullptr)
            return false;
        floating_ = false;
        return ensure_window(static_cast<HWND>(window.win32), false);
    }

    bool set_transient(const clap_window& window) noexcept override {
        if (window.api != nullptr && *window.api != '\0' &&
            std::strcmp(window.api, CLAP_WINDOW_API_WIN32) != 0)
            return false;
        floating_ = true;
        return ensure_window(static_cast<HWND>(window.win32), true);
    }

    void suggest_title(const char*) noexcept override {
        if (hwnd_ != nullptr)
            SetWindowTextW(hwnd_, L"Bandido - Vintage Auto Filter");
    }

    bool show() noexcept override {
        if (hwnd_ == nullptr)
            return false;
        ShowWindow(hwnd_, SW_SHOWNA);
        SetTimer(hwnd_, refresh_timer_id, 33, nullptr);
        refresh();
        return true;
    }

    bool hide() noexcept override {
        if (hwnd_ == nullptr)
            return false;
        cancel_drag();
        if (GetCapture() == hwnd_)
            ReleaseCapture();
        KillTimer(hwnd_, refresh_timer_id);
        ShowWindow(hwnd_, SW_HIDE);
        return true;
    }

    bool set_scale(double scale) noexcept override {
        if (!std::isfinite(scale) || scale <= 0.0)
            return false;
        scale_ = std::clamp(scale, editor_min_scale, editor_max_scale);
        update_size();
        resize_window();
        return true;
    }

    bool get_size(std::uint32_t* width, std::uint32_t* height) const noexcept override {
        if (width == nullptr || height == nullptr)
            return false;
        *width = width_;
        *height = height_;
        return true;
    }

    bool can_resize() const noexcept override {
        return true;
    }

    bool get_resize_hints(clap_gui_resize_hints* hints) const noexcept override {
        if (hints == nullptr)
            return false;
        hints->can_resize_horizontally = true;
        hints->can_resize_vertically = true;
        hints->preserve_aspect_ratio = true;
        hints->aspect_ratio_width = editor_base_width;
        hints->aspect_ratio_height = editor_base_height;
        return true;
    }

    bool adjust_size(std::uint32_t* width, std::uint32_t* height) noexcept override {
        if (width == nullptr || height == nullptr || *width == 0 || *height == 0)
            return false;
        const double requested = std::min(static_cast<double>(*width) / editor_base_width,
            static_cast<double>(*height) / editor_base_height);
        const double adjusted = std::clamp(requested, editor_min_scale, editor_max_scale);
        *width = static_cast<std::uint32_t>(std::lround(editor_base_width * adjusted));
        *height = static_cast<std::uint32_t>(std::lround(editor_base_height * adjusted));
        return true;
    }

    bool set_size(std::uint32_t width, std::uint32_t height) noexcept override {
        if (width == 0 || height == 0)
            return false;
        const double requested = std::min(static_cast<double>(width) / editor_base_width,
            static_cast<double>(height) / editor_base_height);
        scale_ = std::clamp(requested, editor_min_scale, editor_max_scale);
        update_size();
        resize_window();
        return true;
    }

private:
    ParamId row_param(int row) const noexcept {
        switch (row) {
            case 0: return ParamId::cutoff;
            case 1: return ParamId::resonance;
            case 2: return ParamId::drive;
            case 3: return ParamId::morph;
            case 4: return ParamId::input_volume;
            default: return ParamId::output_volume;
        }
    }

    ParamId lfo_param(int index, int slot) const noexcept {
        return static_cast<ParamId>(6 + index * 9 + slot);
    }

    ParamId sequencer_param(int index, int step) const noexcept {
        return static_cast<ParamId>(33 + index * 8 + step);
    }

    ParamId sequencer_glide_param(int index) const noexcept {
        return static_cast<ParamId>(57 + index);
    }

    ParamId swing_param(int index) const noexcept {
        return static_cast<ParamId>(60 + index);
    }

    RectD main_track(int row) const noexcept {
        return RectD{track_x, row_y[row] + 4.0,
            track_x + track_width, row_y[row] + 4.0 + track_height};
    }

    RectD drive_mode_row(int mode) const noexcept {
        const double top = 6.0 + mode * 18.0;
        return RectD{516.0, top, 736.0, top + 16.0};
    }

    RectD drive_mode_radio(int mode) const noexcept {
        const double top = 6.0 + mode * 18.0;
        return RectD{520.0, top + 3.0, 530.0, top + 13.0};
    }

    RectD slope_button(int button) const noexcept {
        const double left = slope_x + button * (slope_button_width + 10.0);
        return RectD{left, slope_y, left + slope_button_width, slope_y + slope_height};
    }

    double lfo_slider_y(int slot) const noexcept {
        return panel_y + 70.0 + (slot - 2) * 28.0;
    }

    RectD lfo_slider_track(int index, int slot) const noexcept {
        const double x = panel_x[index] + lfo_track_offset;
        const double y = lfo_slider_y(slot) + 7.0;
        return RectD{x, y, x + lfo_track_width, y + 12.0};
    }

    RectD lfo_button(int index, int slot) const noexcept {
        const double x = panel_x[index];
        const double top = panel_y + 36.0;
        switch (slot) {
            case 0: return RectD{x + 12.0, top, x + 82.0, top + 26.0};
            case 1: return RectD{x + 90.0, top, x + 182.0, top + 26.0};
            case 5: return RectD{x + 88.0, panel_y + 158.0, x + 288.0, panel_y + 182.0};
            case 6: return RectD{x + 12.0, panel_y + 186.0, x + 92.0, panel_y + 210.0};
            case 7: return RectD{x + 100.0, panel_y + 186.0, x + 188.0, panel_y + 210.0};
            default: return RectD{x + 190.0, top, x + 288.0, top + 26.0};
        }
    }

    RectD sequencer_track(int index, int step) const noexcept {
        const double x = panel_x[index] + 12.0 + step * sequencer_step_stride;
        return RectD{x, sequencer_track_y, x + sequencer_step_width,
            sequencer_track_y + sequencer_track_height};
    }

    RectD sequencer_glide_button(int index) const noexcept {
        const double x = panel_x[index];
        return RectD{x + 104.0, panel_y + 214.0, x + 202.0, panel_y + 232.0};
    }

    RectD sync_swing_button(int index) const noexcept {
        const double x = panel_x[index];
        return RectD{x + 196.0, panel_y + 186.0, x + 288.0, panel_y + 210.0};
    }

    Hit hit_test(POINT client_point) const noexcept {
        if (hwnd_ == nullptr)
            return {};
        RECT client{};
        GetClientRect(hwnd_, &client);
        const Layout layout(client);
        const POINT point = layout.point(client_point);
        for (int mode = 0; mode < 3; ++mode) {
            if (inside(point, drive_mode_row(mode)))
                return Hit{HitKind::drive_mode, mode, -1, ParamId::drive_mode};
        }
        for (int row = 0; row < 6; ++row) {
            const double bottom = row_y[row] + (row == 3 ? 46.0 : 36.0);
            if (inside(point, RectD{track_x - 12.0, row_y[row] - 6.0,
                track_x + track_width + 12.0, bottom}))
                return Hit{HitKind::main_slider, row, -1, row_param(row)};
        }
        for (int button = 0; button < 2; ++button) {
            if (inside(point, slope_button(button)))
                return Hit{HitKind::slope, button, -1, ParamId::slope};
        }
        for (int index = 0; index < 3; ++index) {
            for (const int slot : {0, 1, 5, 6, 7, 8}) {
                if (inside(point, lfo_button(index, slot)))
                    return Hit{HitKind::lfo_button, index, slot, lfo_param(index, slot)};
            }
            for (int slot = 2; slot <= 4; ++slot) {
                const double y = lfo_slider_y(slot);
                if (inside(point, RectD{panel_x[index] + 8.0, y,
                    panel_x[index] + 292.0, y + 26.0}))
                    return Hit{HitKind::lfo_slider, index, slot, lfo_param(index, slot)};
            }
            if (inside(point, sync_swing_button(index)))
                return Hit{HitKind::sync_swing, index, -1, swing_param(index)};
            if (inside(point, sequencer_glide_button(index)))
                return Hit{HitKind::sequencer_glide, index, -1, sequencer_glide_param(index)};
            for (int step = 0; step < 8; ++step) {
                const RectD track = sequencer_track(index, step);
                if (inside(point, RectD{track.left - 2.0, track.top - 2.0,
                    track.right + 2.0, track.bottom + 16.0}))
                    return Hit{HitKind::sequencer_slider, index, step,
                        sequencer_param(index, step)};
            }
        }
        return {};
    }

    void update_size() noexcept {
        width_ = static_cast<std::uint32_t>(std::lround(editor_base_width * scale_));
        height_ = static_cast<std::uint32_t>(std::lround(editor_base_height * scale_));
    }

    void cancel_drag() noexcept {
        if (!dragging_)
            return;
        delegate_.end_parameter_gesture(drag_param_);
        dragging_ = false;
    }

    void destroy_window() noexcept {
        cancel_drag();
        if (hwnd_ != nullptr) {
            if (GetCapture() == hwnd_)
                ReleaseCapture();
            KillTimer(hwnd_, refresh_timer_id);
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
    }

    bool ensure_window(HWND parent, bool floating) noexcept {
        if (hwnd_ != nullptr) {
            if (floating)
                SetWindowLongPtrW(hwnd_, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(parent));
            else
                SetParent(hwnd_, parent);
            resize_window();
            return true;
        }
        const DWORD style = floating ? WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN
            : WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
        const DWORD ex_style = floating ? WS_EX_TOOLWINDOW : 0;
        hwnd_ = CreateWindowExW(ex_style, window_class_name, L"Bandido - Vintage Auto Filter", style,
            CW_USEDEFAULT, CW_USEDEFAULT, static_cast<int>(width_), static_cast<int>(height_),
            parent, nullptr, module_handle, this);
        if (hwnd_ == nullptr)
            return false;
        if (floating && parent != nullptr) {
            RECT parent_rect{};
            if (GetWindowRect(parent, &parent_rect)) {
                const int x = parent_rect.left +
                    (parent_rect.right - parent_rect.left - static_cast<int>(width_)) / 2;
                const int y = parent_rect.top +
                    (parent_rect.bottom - parent_rect.top - static_cast<int>(height_)) / 2;
                SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        return true;
    }

    void resize_window() noexcept {
        if (hwnd_ != nullptr)
            SetWindowPos(hwnd_, nullptr, 0, 0, static_cast<int>(width_), static_cast<int>(height_),
                SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    double value_to_fraction(ParamId id, double value) const noexcept {
        value = coerce_param(id, value);
        if (id == ParamId::cutoff || lfo_slot(id) == 2) {
            const double minimum = param_min(id);
            const double maximum = param_max(id);
            return std::log(value / minimum) / std::log(maximum / minimum);
        }
        return (value - param_min(id)) / (param_max(id) - param_min(id));
    }

    double fraction_to_value(ParamId id, double fraction) const noexcept {
        fraction = std::clamp(fraction, 0.0, 1.0);
        if (id == ParamId::cutoff || lfo_slot(id) == 2) {
            const double minimum = param_min(id);
            const double maximum = param_max(id);
            return minimum * std::exp(fraction * std::log(maximum / minimum));
        }
        return param_min(id) + fraction * (param_max(id) - param_min(id));
    }

    double wheel_fraction_step(ParamId id, bool fine) const noexcept {
        if (id == ParamId::cutoff || lfo_slot(id) == 2)
            return fine ? 0.002 : 0.02;
        if (id == ParamId::morph)
            return fine ? 0.005 : 0.05;
        if (is_volume_param(id))
            return fine ? 0.002 : 0.01;
        return fine ? 0.01 : 0.05;
    }

    void start_drag(const Hit& hit, POINT point) noexcept {
        dragging_ = true;
        drag_param_ = hit.id;
        drag_start_x_ = point.x;
        drag_start_y_ = point.y;
        drag_vertical_ = hit.kind == HitKind::sequencer_slider;
        drag_start_value_ = delegate_.parameter_value(hit.id);
        drag_width_ = drag_vertical_ ? sequencer_track_height :
            hit.kind == HitKind::main_slider ? track_width : lfo_track_width;
        delegate_.begin_parameter_gesture(hit.id);
        SetCapture(hwnd_);
    }

    void set_drag_value(double value) noexcept {
        delegate_.set_parameter_from_gui(drag_param_, coerce_param(drag_param_, value));
        refresh();
    }

    void activate_button(const Hit& hit, int direction = 1) noexcept {
        if (hit.kind != HitKind::slope && hit.kind != HitKind::drive_mode &&
            hit.kind != HitKind::lfo_button && hit.kind != HitKind::sequencer_glide &&
            hit.kind != HitKind::sync_swing)
            return;
        double value = hit.kind == HitKind::slope ? hit.index :
            delegate_.parameter_value(hit.id);
        if (hit.kind == HitKind::drive_mode) {
            value = hit.index;
        } else if (hit.kind == HitKind::lfo_button) {
            if (hit.slot == 6 || hit.slot == 8) {
                value = value >= 0.5 ? 0.0 : 1.0;
            } else if (hit.slot == 7) {
                const auto current = static_cast<std::uint32_t>(std::clamp(
                    static_cast<int>(std::lround(value)), 0, division_count - 1));
                int position = 0;
                while (position < division_ui_count && tempo_division_ui_order[position] != current)
                    ++position;
                if (position == division_ui_count)
                    position = direction > 0 ? division_ui_count - 1 : 0;
                int next = (position + direction) % division_ui_count;
                if (next < 0)
                    next += division_ui_count;
                value = tempo_division_ui_order[next];
            } else {
                const int count = static_cast<int>(param_max(hit.id)) + 1;
                int stepped = static_cast<int>(std::lround(value)) + direction;
                stepped %= count;
                if (stepped < 0)
                    stepped += count;
                value = stepped;
            }
        } else if (hit.kind == HitKind::sequencer_glide) {
            const int count = static_cast<int>(param_max(hit.id)) + 1;
            int stepped = static_cast<int>(std::lround(value)) + direction;
            stepped %= count;
            if (stepped < 0)
                stepped += count;
            value = stepped;
        } else if (hit.kind == HitKind::sync_swing) {
            constexpr double presets[5] = {0.0, 0.2, 0.4, 0.68, 1.0};
            int position = 0;
            double best_distance = std::abs(value - presets[0]);
            for (int index = 1; index < 5; ++index) {
                const double distance = std::abs(value - presets[index]);
                if (distance < best_distance) {
                    best_distance = distance;
                    position = index;
                }
            }
            const int next = (position + direction + 5) % 5;
            value = presets[next];
        }
        delegate_.begin_parameter_gesture(hit.id);
        delegate_.set_parameter_from_gui(hit.id, coerce_param(hit.id, value));
        delegate_.end_parameter_gesture(hit.id);
        refresh();
    }

    void paint() noexcept {
        PAINTSTRUCT paint_struct{};
        HDC window_dc = BeginPaint(hwnd_, &paint_struct);
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        if (width <= 0 || height <= 0) {
            EndPaint(hwnd_, &paint_struct);
            return;
        }
        HDC dc = CreateCompatibleDC(window_dc);
        HBITMAP bitmap = CreateCompatibleBitmap(window_dc, width, height);
        HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
        const Layout layout(client);
        HBRUSH background = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(dc, &client, background);
        DeleteObject(background);
        const Hit hover = mouse_inside_ ? hit_test(mouse_position_) : Hit{};

        draw_text(dc, layout, L"BANDIDO", layout.rect(32, 12, 170, 42),
            24, RGB(170, 170, 178), true, DT_LEFT);
        draw_text(dc, layout, L"VINTAGE AUTO FILTER", layout.rect(172, 12, 500, 42),
            14, RGB(255, 183, 77), true, DT_LEFT);
        draw_main_row(dc, layout, 0, L"Cutoff", hover);
        draw_main_row(dc, layout, 1, L"Resonance", hover);
        draw_main_row(dc, layout, 2, L"Drive", hover);
        draw_main_row(dc, layout, 3, L"Filter Morph", hover);
        draw_main_row(dc, layout, 4, L"Input Gain", hover);
        draw_main_row(dc, layout, 5, L"Volume Out", hover);
        draw_drive_modes(dc, layout, hover);
        draw_slope(dc, layout, hover);
        draw_meters(dc, layout);
        for (int index = 0; index < 3; ++index)
            draw_lfo_panel(dc, layout, index, hover);
        draw_text(dc, layout,
            L"Ziehen: Wert ändern     Doppelklick: Standard     Mausrad: ändern     Shift: fein     Heller Strich: Basiswert",
            layout.rect(24, 688, 936, 714), 12, RGB(135, 135, 145), false, DT_LEFT);

        BitBlt(window_dc, 0, 0, width, height, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old_bitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
        EndPaint(hwnd_, &paint_struct);
    }

    void draw_meters(HDC dc, const Layout& layout) noexcept {
        draw_text(dc, layout, L"IN dB", layout.rect(-38, 54, -4, 72),
            8, RGB(255, 183, 77), true, DT_CENTER);
        draw_text(dc, layout, L"OUT dB", layout.rect(content_base_width + 2, 54,
            content_base_width + 38, 72), 8, RGB(255, 183, 77), true, DT_CENTER);
        draw_meter(dc, layout, RectD{left_meter_x, meter_top,
            left_meter_x + meter_width, meter_bottom}, delegate_.input_level());
        draw_meter(dc, layout, RectD{right_meter_x, meter_top,
            right_meter_x + meter_width, meter_bottom}, delegate_.output_level());
        const int marks[6] = {0, -12, -24, -36, -48, -60};
        for (const int mark : marks) {
            const double fraction = (mark + 60.0) / 72.0;
            const double y = meter_bottom - (meter_bottom - meter_top) * fraction;
            wchar_t text[8]{};
            std::swprintf(text, 8, L"%d", mark);
            draw_text(dc, layout, text, layout.rect(-22, y - 5, -4, y + 5),
                7, RGB(135, 135, 145), false, DT_RIGHT);
            draw_text(dc, layout, text, layout.rect(content_base_width + 4, y - 5,
                content_base_width + 22, y + 5), 7, RGB(135, 135, 145), false, DT_LEFT);
        }
    }

    void draw_meter(HDC dc, const Layout& layout, const RectD& bounds, double level) noexcept {
        const RECT outer = layout.rect(bounds);
        fill_rect(dc, outer, RGB(20, 20, 24));
        constexpr int segment_count = 24;
        constexpr double segment_gap = 2.0;
        const double segment_height = (bounds.bottom - bounds.top -
            (segment_count - 1) * segment_gap) / segment_count;
        level = std::isfinite(level) ? std::max(0.0, level) : 0.0;
        const double db = level > 0.0 ? 20.0 * std::log10(level) : -60.0;
        const double fraction = std::clamp((db + 60.0) / 72.0, 0.0, 1.0);
        const int active = std::clamp(static_cast<int>(std::ceil(fraction * segment_count)),
            0, segment_count);
        for (int segment = 0; segment < segment_count; ++segment) {
            const double bottom = bounds.bottom - segment * (segment_height + segment_gap);
            const RectD segment_bounds{bounds.left, bottom - segment_height,
                bounds.right, bottom};
            const double position = segment / static_cast<double>(segment_count - 1);
            const COLORREF color = position < 0.70 ? RGB(184, 115, 36) :
                position < 0.83 ? RGB(255, 183, 77) : RGB(224, 80, 60);
            fill_rect(dc, layout.rect(segment_bounds),
                segment < active ? color : RGB(30, 30, 34));
        }
        frame_rect(dc, outer, RGB(70, 70, 78), layout.length(1));
    }

    void draw_main_row(HDC dc, const Layout& layout, int row, const wchar_t* label,
        const Hit& hover) noexcept {
        const ParamId id = row_param(row);
        const double base = delegate_.parameter_value(id);
        const double effective = delegate_.effective_parameter_value(id);
        const double y = row_y[row];
        draw_text(dc, layout, label, layout.rect(32, y - 4, 240, y + 32),
            17, RGB(225, 225, 230), true, DT_LEFT);
        RECT track = layout.rect(main_track(row));
        fill_rect(dc, track, RGB(38, 38, 44));
        const double fraction = std::clamp(value_to_fraction(id, effective), 0.0, 1.0);
        RECT fill = track;
        fill.right = track.left + static_cast<LONG>(std::lround((track.right - track.left) * fraction));
        if (fill.right > fill.left)
            fill_rect(dc, fill, RGB(184, 115, 36));
        frame_rect(dc, track, same_hit(hover, HitKind::main_slider, row, -1)
            ? RGB(255, 183, 77) : RGB(70, 70, 78), layout.length(1));

        if (id == ParamId::cutoff || id == ParamId::resonance || id == ParamId::morph) {
            const double base_fraction = std::clamp(value_to_fraction(id, base), 0.0, 1.0);
            const int marker_x = track.left + static_cast<INT>(std::lround(
                (track.right - track.left) * base_fraction));
            RECT marker{marker_x - layout.length(1), track.top - layout.length(3),
                marker_x + layout.length(1) + 1, track.bottom + layout.length(3)};
            fill_rect(dc, marker, RGB(245, 245, 245));
        }

        if (id == ParamId::morph) {
            const wchar_t* names[3] = {L"LP", L"BP", L"HP"};
            const int nearest = std::clamp(static_cast<int>(std::lround(effective)), 0, 2);
            for (int index = 0; index < 3; ++index) {
                const double left = track_x + index * track_width / 3.0;
                draw_text(dc, layout, names[index],
                    layout.rect(left, y + 29, left + track_width / 3.0, y + 45),
                    10, nearest == index ? RGB(255, 183, 77) : RGB(135, 135, 145),
                    nearest == index, DT_CENTER);
            }
        }

        wchar_t value_text[64]{};
        format_main_value(id, effective, value_text, 64);
        draw_text(dc, layout, value_text, layout.rect(756, y - 4, 928, y + 32),
            id == ParamId::morph ? 14 : 16, RGB(255, 183, 77), true, DT_RIGHT);
    }

    void format_main_value(ParamId id, double value, wchar_t* output,
        std::size_t capacity) const noexcept {
        if (id == ParamId::cutoff) {
            if (value >= 1000.0)
                std::swprintf(output, capacity, L"%.2f kHz", value / 1000.0);
            else
                std::swprintf(output, capacity, L"%.0f Hz", value);
        } else if (id == ParamId::resonance || id == ParamId::drive) {
            std::swprintf(output, capacity, L"%.0f %%", value * 100.0);
        } else if (is_volume_param(id)) {
            std::swprintf(output, capacity, L"%.1f dB", value);
        } else if (value <= 0.0) {
            std::swprintf(output, capacity, L"LP");
        } else if (value >= 2.0) {
            std::swprintf(output, capacity, L"HP");
        } else if (value == 1.0) {
            std::swprintf(output, capacity, L"BP");
        } else if (value < 1.0) {
            std::swprintf(output, capacity, L"LP-BP %.0f %%", value * 100.0);
        } else {
            std::swprintf(output, capacity, L"BP-HP %.0f %%", (value - 1.0) * 100.0);
        }
    }

    void draw_drive_modes(HDC dc, const Layout& layout, const Hit& hover) noexcept {
        const wchar_t* labels[3] = {L"Filter Drive", L"Hot Tape", L"Analogue Clip"};
        const int selected = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(ParamId::drive_mode))), 0, 2);
        for (int mode = 0; mode < 3; ++mode) {
            const bool active = mode == selected;
            const bool hovered = same_hit(hover, HitKind::drive_mode, mode, -1);
            const COLORREF color = active ? RGB(255, 183, 77) :
                hovered ? RGB(225, 225, 230) : RGB(135, 135, 145);
            const RECT radio = layout.rect(drive_mode_radio(mode));
            HPEN pen = CreatePen(PS_SOLID, 1, color);
            HBRUSH brush = CreateSolidBrush(active ? RGB(255, 183, 77) : RGB(0, 0, 0));
            const HGDIOBJ old_pen = SelectObject(dc, pen);
            const HGDIOBJ old_brush = SelectObject(dc, brush);
            Ellipse(dc, radio.left, radio.top, radio.right, radio.bottom);
            SelectObject(dc, old_brush);
            SelectObject(dc, old_pen);
            DeleteObject(brush);
            DeleteObject(pen);
            const double top = 6.0 + mode * 18.0;
            draw_text(dc, layout, labels[mode], layout.rect(538, top, 736, top + 16),
                9, color, active, DT_LEFT);
        }
    }

    void draw_slope(HDC dc, const Layout& layout, const Hit& hover) noexcept {
        draw_text(dc, layout, L"Slope", layout.rect(742, slope_y - 4, 780, slope_y + 34),
            11, RGB(225, 225, 230), true, DT_RIGHT);
        const int selected = delegate_.parameter_value(ParamId::slope) >= 0.5 ? 1 : 0;
        const wchar_t* labels[2] = {L"12 dB", L"24 dB"};
        for (int button = 0; button < 2; ++button) {
            draw_button(dc, layout, slope_button(button), labels[button], selected == button,
                same_hit(hover, HitKind::slope, button, -1), 11);
        }
    }

    void draw_lfo_panel(HDC dc, const Layout& layout, int index, const Hit& hover) noexcept {
        const double x = panel_x[index];
        const RectD panel{x, panel_y, x + panel_width, panel_y + panel_height};
        fill_rect(dc, layout.rect(panel), RGB(0, 0, 0));
        frame_rect(dc, layout.rect(panel), RGB(55, 55, 63), layout.length(1));
        const int mode = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(lfo_param(index, 0)))), 0, 2);
        const bool off = mode == 0;
        const bool seq = mode == 2;
        const wchar_t* titles[3] = {L"CUTOFF LFO", L"RESONANCE LFO", L"MORPH LFO"};
        draw_text(dc, layout, titles[index],
            layout.rect(x + 12, panel_y + 6, x + 288, panel_y + 30),
            15, off ? RGB(135, 135, 145) : RGB(255, 183, 77), !off, DT_LEFT);

        const bool sync = delegate_.parameter_value(lfo_param(index, 6)) >= 0.5;
        const auto muted_slot = [&](int slot) {
            if (off)
                return true;
            if (!seq)
                return false;
            if (slot == 6 || slot == 8)
                return false;
            if (slot == 7)
                return !sync;
            if (slot == 2)
                return sync;
            return true;
        };

        const wchar_t* modes[3] = {L"LFO Aus", L"LFO An", L"SEQ"};
        draw_button(dc, layout, lfo_button(index, 0), modes[mode], mode != 0,
            same_hit(hover, HitKind::lfo_button, index, 0), 10, off);
        const int shape = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(lfo_param(index, 1)))), 0, 6);
        draw_waveform_button(dc, layout, lfo_button(index, 1), shape,
            same_hit(hover, HitKind::lfo_button, index, 1), muted_slot(1));
        for (int slot = 2; slot <= 4; ++slot) {
            draw_lfo_slider(dc, layout, index, slot, hover, muted_slot(slot), seq);
        }

        draw_text(dc, layout, L"Richtung",
            layout.rect(x + 12, panel_y + 158, x + 82, panel_y + 182),
            10, muted_slot(5) ? RGB(135, 135, 145) : RGB(180, 180, 190), false, DT_LEFT);
        const wchar_t* directions[3] = {L"Negativ", L"Zentriert", L"Positiv"};
        const int direction = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(lfo_param(index, 5)))), 0, 2);
        draw_button(dc, layout, lfo_button(index, 5), directions[direction], false,
            same_hit(hover, HitKind::lfo_button, index, 5), 10, muted_slot(5));

        draw_button(dc, layout, lfo_button(index, 6), sync ? L"Sync Ein" : L"Sync Aus",
            sync, same_hit(hover, HitKind::lfo_button, index, 6), 10, muted_slot(6));
        const wchar_t* divisions[division_count] = {
            L"1/1", L"1/2", L"1/4", L"1/8", L"1/16", L"1/32",
            L"2/1", L"3/1", L"4/1", L"8/1", L"16/1", L"32/1"
        };
        const int division = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(lfo_param(index, 7)))), 0, division_count - 1);
        draw_button(dc, layout, lfo_button(index, 7), divisions[division], sync,
            same_hit(hover, HitKind::lfo_button, index, 7), 10, muted_slot(7));
        const double swing = std::clamp(delegate_.parameter_value(swing_param(index)), 0.0, 1.0);
        wchar_t swing_text[24]{};
        if (swing <= 0.0) {
            std::swprintf(swing_text, 24, L"Swing Off");
        } else {
            const int long_percent = static_cast<int>(std::lround(50.0 + 25.0 * swing));
            std::swprintf(swing_text, 24, L"%d:%d", long_percent, 100 - long_percent);
        }
        draw_button(dc, layout, sync_swing_button(index), swing_text, swing > 0.0,
            same_hit(hover, HitKind::sync_swing, index, -1), 8, off || !sync);
        const bool reset = delegate_.parameter_value(lfo_param(index, 8)) >= 0.5;
        draw_button(dc, layout, lfo_button(index, 8), L"Phase Reset", reset,
            same_hit(hover, HitKind::lfo_button, index, 8), 10, muted_slot(8));
        draw_sequencer(dc, layout, index, hover, seq);
    }

    void draw_waveform_button(HDC dc, const Layout& layout, const RectD& bounds,
        int shape, bool hover, bool muted) noexcept {
        const wchar_t* names[7] = {
            L"Sinus", L"Dreieck", L"Säge", L"Rechteck", L"Ramp", L"Random", L"Smooth Random"
        };
        RECT rect = layout.rect(bounds);
        fill_rect(dc, rect, muted ? (hover ? RGB(45, 45, 50) : RGB(30, 30, 34)) :
            (hover ? RGB(72, 48, 25) : RGB(38, 38, 44)));
        frame_rect(dc, rect, hover ? (muted ? RGB(110, 110, 118) : RGB(255, 183, 77)) :
            (muted ? RGB(65, 65, 72) : RGB(70, 70, 78)), layout.length(1));
        draw_text(dc, layout, names[shape],
            layout.rect(bounds.left + 2.0, bounds.top, bounds.right - 2.0, bounds.top + 10.0),
            8, muted ? RGB(135, 135, 145) : RGB(255, 183, 77), false, DT_CENTER);
        HPEN pen = CreatePen(PS_SOLID, 1, muted ? RGB(135, 135, 145) : RGB(255, 183, 77));
        HGDIOBJ old_pen = SelectObject(dc, pen);
        const int left = rect.left + 5;
        const int right = rect.right - 5;
        const int top = rect.top + layout.length(11);
        const int bottom = rect.bottom - layout.length(3);
        const double middle = (top + bottom) * 0.5;
        const double amplitude = (bottom - top) * 0.5;
        if (shape == 3) {
            const int middle_x = (left + right) / 2;
            const POINT points[5] = {
                {left, bottom}, {middle_x, bottom}, {middle_x, top},
                {right, top}, {right, bottom}
            };
            MoveToEx(dc, points[0].x, points[0].y, nullptr);
            for (int index = 1; index < 5; ++index)
                LineTo(dc, points[index].x, points[index].y);
        } else if (shape == 5) {
            const double values[8] = {-0.65, 0.35, -0.1, 0.8, -0.85, 0.15, 0.55, -0.35};
            for (int index = 0; index < 8; ++index) {
                const int x0 = left + static_cast<int>(std::lround((right - left) * index / 8.0));
                const int x1 = left + static_cast<int>(std::lround((right - left) * (index + 1) / 8.0));
                const int y = static_cast<int>(std::lround(middle - values[index] * amplitude));
                if (index == 0)
                    MoveToEx(dc, x0, y, nullptr);
                else
                    LineTo(dc, x0, y);
                LineTo(dc, x1, y);
            }
        } else if (shape == 6) {
            const double values[8] = {0.0, 0.18, -0.12, 0.25, -0.2, 0.1, -0.05, 0.0};
            for (int index = 0; index < 8; ++index) {
                const int x = left + static_cast<int>(std::lround((right - left) * index / 7.0));
                const int y = static_cast<int>(std::lround(middle - values[index] * amplitude));
                if (index == 0)
                    MoveToEx(dc, x, y, nullptr);
                else
                    LineTo(dc, x, y);
            }
        } else {
            for (int index = 0; index <= 48; ++index) {
                const double position = static_cast<double>(index) / 48.0;
                double wave = 0.0;
                if (shape == 0)
                    wave = std::sin(position * 6.28318530717958647692);
                else if (shape == 1)
                    wave = position < 0.5 ? 4.0 * position - 1.0 : 3.0 - 4.0 * position;
                else if (shape == 2)
                    wave = 2.0 * position - 1.0;
                else
                    wave = 1.0 - 2.0 * position;
                const int x = left + static_cast<int>(std::lround((right - left) * position));
                const int y = static_cast<int>(std::lround(middle - wave * amplitude));
                if (index == 0)
                    MoveToEx(dc, x, y, nullptr);
                else
                    LineTo(dc, x, y);
            }
            if (shape == 2)
                LineTo(dc, right, bottom);
            else if (shape == 4)
                LineTo(dc, right, top);
        }
        SelectObject(dc, old_pen);
        DeleteObject(pen);
    }

    void draw_lfo_slider(HDC dc, const Layout& layout, int index, int slot,
        const Hit& hover, bool muted, bool seq) noexcept {
        const ParamId id = lfo_param(index, slot);
        const double value = delegate_.parameter_value(id);
        const double x = panel_x[index];
        const double y = lfo_slider_y(slot);
        const wchar_t* labels[3] = {seq ? L"Rate" : L"Speed", L"Strength", L"Phase"};
        draw_text(dc, layout, labels[slot - 2], layout.rect(x + 12, y, x + 82, y + 26),
            10, muted ? RGB(135, 135, 145) : RGB(180, 180, 190), false, DT_LEFT);
        RECT track = layout.rect(lfo_slider_track(index, slot));
        fill_rect(dc, track, muted ? RGB(30, 30, 34) : RGB(38, 38, 44));
        const double fraction = std::clamp(value_to_fraction(id, value), 0.0, 1.0);
        RECT fill = track;
        fill.right = track.left + static_cast<LONG>(std::lround((track.right - track.left) * fraction));
        if (fill.right > fill.left) {
            fill_rect(dc, fill, muted ? RGB(85, 85, 92) : RGB(184, 115, 36));
        }
        const bool hovered = same_hit(hover, HitKind::lfo_slider, index, slot);
        frame_rect(dc, track, hovered ? (muted ? RGB(110, 110, 118) : RGB(255, 183, 77)) :
            (muted ? RGB(65, 65, 72) : RGB(70, 70, 78)), layout.length(1));
        wchar_t text[32]{};
        if (slot == 2)
            std::swprintf(text, 32, L"%.2f Hz", value);
        else if (slot == 3)
            std::swprintf(text, 32, L"%.0f %%", value * 100.0);
        else
            std::swprintf(text, 32, L"%.0f °", value * 360.0);
        draw_text(dc, layout, text, layout.rect(x + 214, y, x + 288, y + 26),
            10, muted ? RGB(135, 135, 145) : RGB(255, 183, 77), !muted, DT_RIGHT);
    }

    void draw_sequencer(HDC dc, const Layout& layout, int index, const Hit& hover,
        bool active) noexcept {
        const double x = panel_x[index];
        const bool muted = !active;
        draw_text(dc, layout, L"8-STEP SEQ",
            layout.rect(x + 12, panel_y + 214, x + 96, panel_y + 232),
            8, muted ? RGB(135, 135, 145) : RGB(255, 183, 77), !muted, DT_LEFT);
        const int glide = std::clamp(static_cast<int>(std::lround(
            delegate_.parameter_value(sequencer_glide_param(index)))), 0, 3);
        const wchar_t* glide_labels[4] = {L"Glide Off", L"Glide Slow", L"Glide Med", L"Glide Fast"};
        draw_button(dc, layout, sequencer_glide_button(index), glide_labels[glide], glide != 0,
            same_hit(hover, HitKind::sequencer_glide, index, -1), 8, muted);
        const int current = delegate_.sequencer_position(index);
        if (active && current >= 0) {
            wchar_t position_text[24]{};
            std::swprintf(position_text, 24, L"Schritt %d", current + 1);
            draw_text(dc, layout, position_text,
                layout.rect(x + 180, panel_y + 216, x + 288, panel_y + 230),
                9, RGB(255, 183, 77), true, DT_RIGHT);
        }
        for (int step = 0; step < 8; ++step) {
            const ParamId id = sequencer_param(index, step);
            const double value = std::clamp(delegate_.parameter_value(id), 0.0, 1.0);
            RECT track = layout.rect(sequencer_track(index, step));
            fill_rect(dc, track, muted ? RGB(30, 30, 34) : RGB(38, 38, 44));
            const int fill_height = static_cast<int>(std::lround(
                (track.bottom - track.top) * value));
            if (fill_height > 0) {
                RECT fill{track.left, track.bottom - fill_height, track.right, track.bottom};
                fill_rect(dc, fill, muted ? RGB(85, 85, 92) : RGB(184, 115, 36));
            }
            const bool hovered = same_hit(hover, HitKind::sequencer_slider, index, step);
            const bool current_step = active && current == step;
            frame_rect(dc, track, current_step ? RGB(255, 220, 170) :
                hovered ? (muted ? RGB(110, 110, 118) : RGB(255, 183, 77)) :
                (muted ? RGB(65, 65, 72) : RGB(70, 70, 78)), layout.length(current_step ? 2 : 1));
            wchar_t number[8]{};
            std::swprintf(number, 8, L"%d", step + 1);
            draw_text(dc, layout, number,
                layout.rect(track.left, track.bottom + 4, track.right, track.bottom + 16),
                8, muted ? RGB(135, 135, 145) :
                (current_step ? RGB(255, 183, 77) : RGB(160, 160, 170)),
                current_step, DT_CENTER);
        }
    }

    void draw_button(HDC dc, const Layout& layout, const RectD& bounds,
        const wchar_t* text, bool active, bool hover, int font_size, bool muted = false) noexcept {
        RECT rect = layout.rect(bounds);
        if (muted) {
            fill_rect(dc, rect, hover ? RGB(45, 45, 50) : RGB(30, 30, 34));
            frame_rect(dc, rect, hover ? RGB(110, 110, 118) : RGB(65, 65, 72), layout.length(1));
            draw_text(dc, layout, text, rect, font_size, RGB(135, 135, 145), false, DT_CENTER);
            return;
        }
        fill_rect(dc, rect, active ? RGB(184, 115, 36) :
            hover ? RGB(72, 48, 25) : RGB(38, 38, 44));
        frame_rect(dc, rect, active || hover ? RGB(255, 183, 77) : RGB(70, 70, 78),
            layout.length(active ? 2 : 1));
        draw_text(dc, layout, text, rect, font_size,
            active ? RGB(255, 220, 170) : RGB(180, 180, 190), active, DT_CENTER);
    }

    void fill_rect(HDC dc, const RECT& rect, COLORREF color) noexcept {
        HBRUSH brush = CreateSolidBrush(color);
        RECT copy = rect;
        FillRect(dc, &copy, brush);
        DeleteObject(brush);
    }

    void frame_rect(HDC dc, const RECT& rect, COLORREF color, int thickness) noexcept {
        HBRUSH brush = CreateSolidBrush(color);
        RECT outer = rect;
        FrameRect(dc, &outer, brush);
        if (thickness > 1) {
            RECT inner{rect.left + 1, rect.top + 1, rect.right - 1, rect.bottom - 1};
            FrameRect(dc, &inner, brush);
        }
        DeleteObject(brush);
    }

    void draw_text(HDC dc, const Layout& layout, const wchar_t* text, const RECT& rect,
        int size, COLORREF color, bool bold, UINT alignment) noexcept {
        if (text == nullptr)
            return;
        HFONT font = CreateFontW(-layout.length(size), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        HGDIOBJ old_font = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        RECT text_rect = rect;
        DrawTextW(dc, text, -1, &text_rect,
            alignment | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(dc, old_font);
        DeleteObject(font);
    }

public:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        Win32Editor* self = reinterpret_cast<Win32Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            self = static_cast<Win32Editor*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        }
        if (self == nullptr)
            return DefWindowProcW(hwnd, message, wparam, lparam);
        switch (message) {
            case WM_PAINT:
                self->paint();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_SIZE:
                self->refresh();
                return 0;
            case WM_TIMER:
                if (wparam == refresh_timer_id)
                    self->refresh();
                return 0;
            case WM_MOUSEMOVE: {
                const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                self->mouse_position_ = point;
                self->mouse_inside_ = true;
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                TrackMouseEvent(&track);
                if (self->dragging_ && (wparam & MK_LBUTTON) == 0) {
                    self->cancel_drag();
                    ReleaseCapture();
                } else if (self->dragging_) {
                    RECT client{};
                    GetClientRect(hwnd, &client);
                    const Layout layout(client);
                    const double delta = self->drag_vertical_
                        ? (self->drag_start_y_ - point.y) / layout.scale
                        : (point.x - self->drag_start_x_) / layout.scale;
                    const double fraction = self->value_to_fraction(self->drag_param_,
                        self->drag_start_value_) + delta / self->drag_width_;
                    self->set_drag_value(self->fraction_to_value(self->drag_param_, fraction));
                } else {
                    self->refresh();
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                self->mouse_inside_ = false;
                self->refresh();
                return 0;
            case WM_LBUTTONDOWN: {
                self->cancel_drag();
                SetFocus(hwnd);
                const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                const Hit hit = self->hit_test(point);
                if (hit.kind == HitKind::main_slider || hit.kind == HitKind::lfo_slider ||
                    hit.kind == HitKind::sequencer_slider)
                    self->start_drag(hit, point);
                else
                    self->activate_button(hit);
                return 0;
            }
            case WM_LBUTTONUP:
                if (self->dragging_) {
                    self->cancel_drag();
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                }
                return 0;
            case WM_LBUTTONDBLCLK: {
                const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                const Hit hit = self->hit_test(point);
                if (hit.kind == HitKind::main_slider || hit.kind == HitKind::lfo_slider ||
                    hit.kind == HitKind::sequencer_slider) {
                    self->cancel_drag();
                    self->delegate_.begin_parameter_gesture(hit.id);
                    self->delegate_.set_parameter_from_gui(hit.id, param_default(hit.id));
                    self->delegate_.end_parameter_gesture(hit.id);
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    self->refresh();
                }
                return 0;
            }
            case WM_MOUSEWHEEL: {
                POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                ScreenToClient(hwnd, &point);
                self->mouse_position_ = point;
                const int direction = GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? 1 : -1;
                const Hit hit = self->hit_test(point);
                if (hit.kind == HitKind::main_slider || hit.kind == HitKind::lfo_slider ||
                    hit.kind == HitKind::sequencer_slider) {
                    const double fraction = self->value_to_fraction(hit.id,
                        self->delegate_.parameter_value(hit.id)) + direction *
                        self->wheel_fraction_step(hit.id, (wparam & MK_SHIFT) != 0);
                    self->delegate_.begin_parameter_gesture(hit.id);
                    self->delegate_.set_parameter_from_gui(hit.id,
                        self->fraction_to_value(hit.id, fraction));
                    self->delegate_.end_parameter_gesture(hit.id);
                    self->refresh();
                } else {
                    self->activate_button(hit, direction);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                self->cancel_drag();
                return 0;
            case WM_CLOSE:
                self->hide();
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd, refresh_timer_id);
                self->hwnd_ = nullptr;
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

private:
    GuiDelegate& delegate_;
    HWND hwnd_ = nullptr;
    bool floating_ = false;
    double scale_ = 1.0;
    std::uint32_t width_ = editor_base_width;
    std::uint32_t height_ = editor_base_height;
    bool dragging_ = false;
    ParamId drag_param_ = ParamId::cutoff;
    int drag_start_x_ = 0;
    int drag_start_y_ = 0;
    bool drag_vertical_ = false;
    double drag_start_value_ = 0.0;
    double drag_width_ = track_width;
    POINT mouse_position_{};
    bool mouse_inside_ = false;
};

bool register_window_class() noexcept {
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = &Win32Editor::window_proc;
    window_class.hInstance = module_handle;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = window_class_name;
    if (RegisterClassExW(&window_class) != 0)
        return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

bool initialize_editor() noexcept {
    std::lock_guard<std::mutex> lock(module_mutex);
    if (module_users++ == 0) {
        module_handle = get_module_handle();
        if (module_handle == nullptr || !register_window_class()) {
            --module_users;
            module_handle = nullptr;
            return false;
        }
    }
    return true;
}

void shutdown_editor() noexcept {
    std::lock_guard<std::mutex> lock(module_mutex);
    if (module_users == 0)
        return;
    if (--module_users == 0) {
        UnregisterClassW(window_class_name, module_handle);
        module_handle = nullptr;
    }
}

}

Editor* create_editor(GuiDelegate& delegate) noexcept {
    if (!initialize_editor())
        return nullptr;
    Win32Editor* editor = new (std::nothrow) Win32Editor(delegate);
    if (editor == nullptr) {
        shutdown_editor();
        return nullptr;
    }
    return editor;
}

}
