#include "gui.h"

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <new>

namespace bandido {
namespace {

constexpr wchar_t window_class_name[] = L"BandidoMoogAutoFilterWindow";
constexpr UINT_PTR refresh_timer_id = 1;
constexpr double track_x = 300.0;
constexpr double track_width = 440.0;
constexpr double track_height = 54.0;
constexpr double row_y[4] = {140.0, 260.0, 380.0, 500.0};
constexpr double slope_y = 620.0;
constexpr double slope_height = 56.0;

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

struct Layout {
    double scale = 1.0;
    double offset_x = 0.0;
    double offset_y = 0.0;

    explicit Layout(const RECT& client) noexcept {
        const double width = std::max<LONG>(1, client.right - client.left);
        const double height = std::max<LONG>(1, client.bottom - client.top);
        scale = std::max(0.01, std::min(width / editor_base_width, height / editor_base_height));
        offset_x = (width - editor_base_width * scale) * 0.5;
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

    POINT point(POINT client_point) const noexcept {
        return POINT{
            static_cast<LONG>((client_point.x - offset_x) / scale),
            static_cast<LONG>((client_point.y - offset_y) / scale)
        };
    }
};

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
            SetWindowTextW(hwnd_, L"Bandido - Moog Auto Filter");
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
            default: return ParamId::morph;
        }
    }

    void update_size() noexcept {
        width_ = static_cast<std::uint32_t>(std::lround(editor_base_width * scale_));
        height_ = static_cast<std::uint32_t>(std::lround(editor_base_height * scale_));
    }

    void cancel_drag() noexcept {
        if (drag_row_ < 0)
            return;
        delegate_.end_parameter_gesture(row_param(drag_row_));
        drag_row_ = -1;
    }

    void destroy_window() noexcept {
        cancel_drag();
        if (hwnd_ != nullptr) {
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
        hwnd_ = CreateWindowExW(ex_style, window_class_name, L"Bandido - Moog Auto Filter", style,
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
        if (id == ParamId::cutoff) {
            const double minimum = param_min(id);
            const double maximum = param_max(id);
            return std::log(value / minimum) / std::log(maximum / minimum);
        }
        return (value - param_min(id)) / (param_max(id) - param_min(id));
    }

    double fraction_to_value(ParamId id, double fraction) const noexcept {
        fraction = std::clamp(fraction, 0.0, 1.0);
        if (id == ParamId::cutoff) {
            const double minimum = param_min(id);
            const double maximum = param_max(id);
            return minimum * std::exp(fraction * std::log(maximum / minimum));
        }
        return param_min(id) + fraction * (param_max(id) - param_min(id));
    }

    int hit_row(POINT client_point) const noexcept {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const Layout layout(client);
        const POINT point = layout.point(client_point);
        for (int row = 0; row < 4; ++row) {
            if (point.x >= track_x - 24 && point.x <= track_x + track_width + 24 &&
                point.y >= row_y[row] - 20 && point.y <= row_y[row] + track_height + 20)
                return row;
        }
        return -1;
    }

    int hit_slope(POINT client_point) const noexcept {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const Layout layout(client);
        const POINT point = layout.point(client_point);
        if (point.y < slope_y || point.y > slope_y + slope_height)
            return -1;
        if (point.x >= track_x && point.x <= track_x + 210)
            return 0;
        if (point.x >= track_x + 230 && point.x <= track_x + track_width)
            return 1;
        return -1;
    }

    void set_row_value(int row, double value) noexcept {
        if (row < 0 || row >= 4)
            return;
        const ParamId id = row_param(row);
        delegate_.set_parameter_from_gui(id, coerce_param(id, value));
        refresh();
    }

    void set_slope(int slope) noexcept {
        delegate_.begin_parameter_gesture(ParamId::slope);
        delegate_.set_parameter_from_gui(ParamId::slope, slope);
        delegate_.end_parameter_gesture(ParamId::slope);
        refresh();
    }

    double wheel_step(ParamId id, bool fine) const noexcept {
        if (id == ParamId::cutoff)
            return fine ? 0.002 : 0.02;
        if (id == ParamId::morph)
            return fine ? 0.01 : 0.1;
        return fine ? 0.01 : 0.05;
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
        HBRUSH background = CreateSolidBrush(RGB(12, 12, 14));
        FillRect(dc, &client, background);
        DeleteObject(background);

        draw_text(dc, layout, L"BANDIDO", layout.rect(32, 20, 500, 66),
            34, RGB(170, 170, 178), true, DT_LEFT);
        draw_text(dc, layout, L"MOOG AUTO FILTER", layout.rect(32, 68, 600, 104),
            19, RGB(255, 183, 77), true, DT_LEFT);

        draw_row(dc, layout, 0, L"Cutoff");
        draw_row(dc, layout, 1, L"Resonance");
        draw_row(dc, layout, 2, L"Drive");
        draw_row(dc, layout, 3, L"Filter Morph");
        draw_slope(dc, layout);
        draw_text(dc, layout, L"Ziehen: ändern     Doppelklick: Standard     Mausrad: ändern     Shift: fein",
            layout.rect(32, 688, 928, 714), 14, RGB(135, 135, 145), false, DT_LEFT);

        BitBlt(window_dc, 0, 0, width, height, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old_bitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
        EndPaint(hwnd_, &paint_struct);
    }

    void draw_row(HDC dc, const Layout& layout, int row, const wchar_t* label) noexcept {
        const ParamId id = row_param(row);
        const double value = delegate_.parameter_value(id);
        const double y = row_y[row];
        draw_text(dc, layout, label, layout.rect(32, y - 4, 270, y + 58),
            27, RGB(225, 225, 230), true, DT_LEFT);
        RECT track = layout.rect(track_x, y + 4, track_x + track_width, y + 4 + track_height);
        HBRUSH track_brush = CreateSolidBrush(RGB(38, 38, 44));
        FillRect(dc, &track, track_brush);
        DeleteObject(track_brush);
        const double fraction = std::clamp(value_to_fraction(id, value), 0.0, 1.0);
        RECT fill = track;
        fill.right = track.left + static_cast<LONG>(std::lround((track.right - track.left) * fraction));
        if (fill.right > fill.left) {
            HBRUSH fill_brush = CreateSolidBrush(RGB(184, 115, 36));
            FillRect(dc, &fill, fill_brush);
            DeleteObject(fill_brush);
        }
        frame_rect(dc, track, hover_row_ == row ? RGB(255, 183, 77) : RGB(70, 70, 78),
            layout.length(1));

        if (id == ParamId::morph) {
            const wchar_t* names[3] = {L"LP", L"BP", L"HP"};
            const int nearest = static_cast<int>(std::lround(value));
            for (int index = 0; index < 3; ++index) {
                const double left = track_x + index * track_width / 3.0;
                draw_text(dc, layout, names[index],
                    layout.rect(left, y + 64, left + track_width / 3.0, y + 90),
                    16, nearest == index ? RGB(255, 183, 77) : RGB(135, 135, 145),
                    nearest == index, DT_CENTER);
            }
        }

        wchar_t value_text[64]{};
        format_value(id, value, value_text, 64);
        draw_text(dc, layout, value_text, layout.rect(770, y - 4, 928, y + 58),
            id == ParamId::morph ? 20 : 23, RGB(255, 183, 77), true, DT_RIGHT);
    }

    void format_value(ParamId id, double value, wchar_t* output, std::size_t capacity) const noexcept {
        switch (id) {
            case ParamId::cutoff:
                if (value >= 1000.0)
                    std::swprintf(output, capacity, L"%.2f kHz", value / 1000.0);
                else
                    std::swprintf(output, capacity, L"%.0f Hz", value);
                break;
            case ParamId::resonance:
            case ParamId::drive:
                std::swprintf(output, capacity, L"%.0f %%", value * 100.0);
                break;
            case ParamId::slope:
                std::swprintf(output, capacity, L"%ls", value >= 0.5 ? L"24 dB" : L"12 dB");
                break;
            case ParamId::morph:
                if (value <= 0.0)
                    std::swprintf(output, capacity, L"LP");
                else if (value >= 2.0)
                    std::swprintf(output, capacity, L"HP");
                else if (value == 1.0)
                    std::swprintf(output, capacity, L"BP");
                else if (value < 1.0)
                    std::swprintf(output, capacity, L"LP-BP %.0f %%", value * 100.0);
                else
                    std::swprintf(output, capacity, L"BP-HP %.0f %%", (value - 1.0) * 100.0);
                break;
        }
    }

    void draw_slope(HDC dc, const Layout& layout) noexcept {
        draw_text(dc, layout, L"Slope", layout.rect(32, slope_y - 4, 270, slope_y + 60),
            27, RGB(225, 225, 230), true, DT_LEFT);
        const int selected = delegate_.parameter_value(ParamId::slope) >= 0.5 ? 1 : 0;
        const wchar_t* labels[2] = {L"12 dB", L"24 dB"};
        for (int button = 0; button < 2; ++button) {
            const double x = track_x + button * 230.0;
            const double width = button == 0 ? 210.0 : 210.0;
            RECT rect = layout.rect(x, slope_y, x + width, slope_y + slope_height);
            const bool active = selected == button;
            HBRUSH brush = CreateSolidBrush(active ? RGB(184, 115, 36) :
                hover_slope_ == button ? RGB(72, 48, 25) : RGB(38, 38, 44));
            FillRect(dc, &rect, brush);
            DeleteObject(brush);
            frame_rect(dc, rect, active || hover_slope_ == button ? RGB(255, 183, 77) : RGB(70, 70, 78),
                layout.length(active ? 2 : 1));
            draw_text(dc, layout, labels[button], rect, 23,
                active ? RGB(255, 220, 170) : RGB(180, 180, 190), true, DT_CENTER);
        }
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
                if (self->drag_row_ >= 0 && (wparam & MK_LBUTTON) == 0) {
                    self->cancel_drag();
                    ReleaseCapture();
                } else if (self->drag_row_ >= 0) {
                    RECT client{};
                    GetClientRect(hwnd, &client);
                    const Layout layout(client);
                    const double delta = (point.x - self->drag_start_x_) / layout.scale;
                    const ParamId id = self->row_param(self->drag_row_);
                    const double fraction = self->value_to_fraction(id, self->drag_start_value_) +
                        delta / track_width;
                    self->set_row_value(self->drag_row_, self->fraction_to_value(id, fraction));
                } else {
                    self->hover_row_ = self->hit_row(point);
                    self->hover_slope_ = self->hit_slope(point);
                    self->refresh();
                }
                return 0;
            }
            case WM_LBUTTONDOWN: {
                self->cancel_drag();
                SetFocus(hwnd);
                const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                const int slope = self->hit_slope(point);
                if (slope >= 0) {
                    self->set_slope(slope);
                    return 0;
                }
                const int row = self->hit_row(point);
                if (row >= 0) {
                    self->drag_row_ = row;
                    self->drag_start_x_ = point.x;
                    self->drag_start_value_ = self->delegate_.parameter_value(self->row_param(row));
                    self->delegate_.begin_parameter_gesture(self->row_param(row));
                    SetCapture(hwnd);
                }
                return 0;
            }
            case WM_LBUTTONUP:
                if (self->drag_row_ >= 0) {
                    self->cancel_drag();
                    ReleaseCapture();
                }
                return 0;
            case WM_LBUTTONDBLCLK: {
                const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                const int row = self->hit_row(point);
                if (row >= 0) {
                    self->cancel_drag();
                    const ParamId id = self->row_param(row);
                    self->delegate_.begin_parameter_gesture(id);
                    self->set_row_value(row, param_default(id));
                    self->delegate_.end_parameter_gesture(id);
                    ReleaseCapture();
                }
                return 0;
            }
            case WM_MOUSEWHEEL: {
                POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                ScreenToClient(hwnd, &point);
                const double direction = GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? 1.0 : -1.0;
                const int slope = self->hit_slope(point);
                if (slope >= 0) {
                    self->set_slope(slope);
                    return 0;
                }
                const int row = self->hit_row(point);
                if (row >= 0) {
                    const ParamId id = self->row_param(row);
                    const double fraction = self->value_to_fraction(id,
                        self->delegate_.parameter_value(id)) + direction *
                        self->wheel_step(id, (wparam & MK_SHIFT) != 0);
                    self->delegate_.begin_parameter_gesture(id);
                    self->set_row_value(row, self->fraction_to_value(id, fraction));
                    self->delegate_.end_parameter_gesture(id);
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
    int drag_row_ = -1;
    int hover_row_ = -1;
    int hover_slope_ = -1;
    int drag_start_x_ = 0;
    double drag_start_value_ = 0.0;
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
