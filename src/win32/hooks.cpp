#include "win32/hooks.hpp"
#include "win32/window.hpp"

#include <array>

namespace wsk::win32 {

namespace {

constexpr ULONG_PTR kInjectedExtraInfo = 0x57534B01ULL;
constexpr WORD kSuppressStartMenuVk = 0xE8;

} // namespace

Hooks* Hooks::instance_ = nullptr;

Hooks::Hooks(Worker& worker, core::Config config)
    : worker_(worker), config_(std::move(config)) {}

Hooks::~Hooks() {
    uninstall();
}

bool Hooks::install() {
    if (keyboard_hook_ || mouse_hook_) {
        return true;
    }

    instance_ = this;
    keyboard_hook_ = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_proc, nullptr, 0);
    if (!keyboard_hook_) {
        instance_ = nullptr;
        return false;
    }

    mouse_hook_ = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, nullptr, 0);
    if (!mouse_hook_) {
        UnhookWindowsHookEx(keyboard_hook_);
        keyboard_hook_ = nullptr;
        instance_ = nullptr;
        return false;
    }

    return true;
}

void Hooks::uninstall() {
    if (mouse_hook_) {
        UnhookWindowsHookEx(mouse_hook_);
        mouse_hook_ = nullptr;
    }
    if (keyboard_hook_) {
        UnhookWindowsHookEx(keyboard_hook_);
        keyboard_hook_ = nullptr;
    }
    state_.reset_all();
    if (instance_ == this) {
        instance_ = nullptr;
    }
}

void Hooks::update_config(const core::Config& config) {
    config_ = config;
    if (!config_.enabled) {
        state_.reset_operation();
    }
}

void Hooks::set_enabled(bool enabled) {
    config_.enabled = enabled;
    if (!enabled) {
        state_.reset_operation();
    }
}

void Hooks::suppress_start_menu() {
    std::array<INPUT, 2> inputs{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = kSuppressStartMenuVk;
    inputs[0].ki.dwExtraInfo = kInjectedExtraInfo;

    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = kSuppressStartMenuVk;
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[1].ki.dwExtraInfo = kInjectedExtraInfo;

    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

LRESULT CALLBACK Hooks::keyboard_proc(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && instance_ && lparam != 0) {
        const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        if (info->dwExtraInfo != kInjectedExtraInfo) {
            const LRESULT res = instance_->handle_keyboard(wparam, *info);
            if (res != 0) {
                return res;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK Hooks::mouse_proc(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && instance_ && lparam != 0) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
        const LRESULT res = instance_->handle_mouse(wparam, *info);
        if (res != 0) {
            return res;
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT Hooks::handle_keyboard(WPARAM wparam, const KBDLLHOOKSTRUCT& info) {
    const bool pressed = (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN);
    const bool released = (wparam == WM_KEYUP || wparam == WM_SYSKEYUP);
    if (!pressed && !released) {
        return 0;
    }

    const core::KeyAction action = state_.on_key(static_cast<uint32_t>(info.vkCode), pressed);
    if (action.cancel_operation) {
        const auto& s = state_.session();
        worker_.schedule_cancel(
            reinterpret_cast<HWND>(s.window_id), s.start_rect, s.was_maximized);
    }

    return action.swallow ? 1 : 0;
}

LRESULT Hooks::handle_mouse(WPARAM wparam, const MSLLHOOKSTRUCT& info) {
    const core::Point cursor{
        .x = static_cast<int32_t>(info.pt.x),
        .y = static_cast<int32_t>(info.pt.y),
    };

    switch (wparam) {
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {
        const auto button = (wparam == WM_LBUTTONDOWN) ? core::MouseButton::Left : core::MouseButton::Right;
        const core::MouseDownAction decision =
            state_.on_mouse_down(button, config_.enabled, config_.modifier);

        if (decision.try_start_drag) {
            HWND hwnd = find_target_window(info.pt, config_, false);
            if (!hwnd) {
                return 0;
            }
            core::Rect start_rect{};
            bool was_maximized = false;
            if (!prepare_window_for_drag(hwnd, info.pt, config_, start_rect, was_maximized)) {
                return 0;
            }
            const bool suppress = state_.start_drag(reinterpret_cast<uintptr_t>(hwnd),
                                                    cursor,
                                                    start_rect,
                                                    was_maximized,
                                                    config_.modifier);
            if (suppress) {
                suppress_start_menu();
            }
            return 1;
        }

        if (decision.try_start_resize) {
            HWND hwnd = find_target_window(info.pt, config_, true);
            if (!hwnd) {
                return 0;
            }
            const core::Rect start_rect = get_window_rect(hwnd);
            const core::Rect visible_rect = get_visible_rect(hwnd);
            if (!start_rect.is_valid() || !visible_rect.is_valid()) {
                return 0;
            }

            const core::Corner corner = core::detect_quadrant(visible_rect, cursor);
            const core::Size min_size = get_min_track_size(hwnd);
            bring_window_to_front_if_needed(hwnd, config_);

            const bool suppress = state_.start_resize(reinterpret_cast<uintptr_t>(hwnd),
                                                      cursor,
                                                      start_rect,
                                                      corner,
                                                      min_size,
                                                      config_.modifier);
            if (suppress) {
                suppress_start_menu();
            }
            return 1;
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!state_.is_active()) {
            return 0;
        }

        HWND hwnd = reinterpret_cast<HWND>(state_.session().window_id);
        if (!IsWindow(hwnd)) {
            state_.reset_operation();
            return 0;
        }

        if (const auto target = state_.compute_target_rect(cursor)) {
            worker_.schedule_rect(hwnd, *target);
        }
        return 0;
    }

    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        const auto button = (wparam == WM_LBUTTONUP) ? core::MouseButton::Left : core::MouseButton::Right;
        const core::MouseUpAction action = state_.on_mouse_up(button);
        return action.swallow ? 1 : 0;
    }

    default:
        return 0;
    }
}

} // namespace wsk::win32
