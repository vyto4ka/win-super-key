#include "win32/hooks.hpp"
#include "win32/window.hpp"

#include <array>

namespace wsk::win32 {

namespace {

constexpr ULONG_PTR kInjectedExtraInfo = 0x57534B01ULL;
constexpr WORD kSuppressStartMenuVk = 0xE8;
constexpr UINT kRehookIntervalMs = 10'000;

// Installs a fresh copy of the hook and drops the old one, which fails harmlessly if Windows already did.
void rehook(HHOOK& hook, int id, HOOKPROC proc) {
    if (HHOOK fresh = SetWindowsHookExW(id, proc, nullptr, 0)) {
        UnhookWindowsHookEx(hook);
        hook = fresh;
    }
}

} // namespace

Hooks* Hooks::instance_ = nullptr;

Hooks::Hooks(Worker& worker, core::Config config)
    : worker_(worker), config_(std::move(config)) {}

Hooks::~Hooks() {
    uninstall();
}

bool Hooks::install() {
    if (thread_.joinable()) {
        return true;
    }

    instance_ = this;
    // A Win32 event rather than std::promise, which drags std::exception_ptr into the static exe.
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ready) {
        instance_ = nullptr;
        return false;
    }
    bool installed = false;
    thread_ = std::thread([this, ready, &installed] { run(ready, installed); });
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
    if (installed) {
        return true;
    }

    thread_.join();
    instance_ = nullptr;
    return false;
}

void Hooks::run(HANDLE ready, bool& installed) {
    MSG msg{};
    // Create this thread's message queue now, so uninstall()'s WM_QUIT can't be posted before it exists.
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    // A callback that runs late gets the hook removed (see below): stay ahead of busy threads.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    // Low-level hook callbacks are delivered to the thread that installed them, inside its GetMessage.
    HHOOK keyboard_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_proc, nullptr, 0);
    HHOOK mouse_hook = keyboard_hook ? SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, nullptr, 0) : nullptr;
    installed = keyboard_hook != nullptr && mouse_hook != nullptr;
    SetEvent(ready);  // From here on install() owns `ready` and `installed` again.

    if (keyboard_hook && mouse_hook) {
        // Windows 7+ silently removes a low-level hook whose callback overran LowLevelHooksTimeout (system
        // under load, resume from sleep), and nothing reports it. Re-installing now and then brings it back;
        // no callback can arrive mid-swap, since they are only delivered inside GetMessage.
        SetTimer(nullptr, 0, kRehookIntervalMs, nullptr);
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_TIMER) {
                rehook(keyboard_hook, WH_KEYBOARD_LL, keyboard_proc);
                rehook(mouse_hook, WH_MOUSE_LL, mouse_proc);
            }
        }
    }

    if (mouse_hook) {
        UnhookWindowsHookEx(mouse_hook);
    }
    if (keyboard_hook) {
        UnhookWindowsHookEx(keyboard_hook);
    }
}

void Hooks::uninstall() {
    if (thread_.joinable()) {
        PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0);
        thread_.join();
    }
    state_.reset_all();
    if (instance_ == this) {
        instance_ = nullptr;
    }
}

void Hooks::update_config(const core::Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    if (!config_.enabled) {
        state_.reset_operation();
    }
}

void Hooks::set_enabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.enabled = enabled;
    if (!enabled) {
        state_.reset_operation();
    }
}

void Hooks::sync_modifiers_from_os() {
    const bool lwin = (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0;
    const bool rwin = (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
    const bool lalt = (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
    const bool ralt = (GetAsyncKeyState(VK_RMENU) & 0x8000) != 0;
    state_.sync_modifiers(lwin, rwin, lalt, ralt);
}

void Hooks::mask_and_release_modifier(WORD vk) {
    std::array<INPUT, 3> inputs{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = kSuppressStartMenuVk;
    inputs[0].ki.dwExtraInfo = kInjectedExtraInfo;

    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = kSuppressStartMenuVk;
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[1].ki.dwExtraInfo = kInjectedExtraInfo;

    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = vk;
    // LWin, RWin and RAlt are extended keys; LAlt is not.
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP | (vk == VK_LMENU ? 0 : KEYEVENTF_EXTENDEDKEY);
    inputs[2].ki.dwExtraInfo = kInjectedExtraInfo;

    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

void Hooks::replay_mouse_click(core::MouseButton button) {
    std::array<INPUT, 2> inputs{};
    inputs[0].type = INPUT_MOUSE;
    inputs[0].mi.dwFlags =
        (button == core::MouseButton::Left) ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN;
    inputs[0].mi.dwExtraInfo = kInjectedExtraInfo;

    inputs[1].type = INPUT_MOUSE;
    inputs[1].mi.dwFlags =
        (button == core::MouseButton::Left) ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP;
    inputs[1].mi.dwExtraInfo = kInjectedExtraInfo;

    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

void Hooks::start_window_operation(HWND hwnd, const std::optional<core::Rect>& unmaximize_to) {
    // Unmaximize and raise send messages to hwnd and would hang this hook on a frozen window.
    worker_.schedule_begin(hwnd, unmaximize_to, config_.bring_to_front);
    if (config_.bring_to_front) {
        // Stays here, where it always ran: it doesn't wait on hwnd's thread, and the foreground-lock
        // rules it is subject to were only ever exercised from the input thread.
        SetForegroundWindow(hwnd);
    }
}

bool Hooks::begin_drag_on_window(HWND hwnd, POINT pt) {
    core::Rect start_rect{};
    bool was_maximized = false;
    if (!compute_drag_start(hwnd, pt, config_, start_rect, was_maximized)) {
        return false;
    }
    start_window_operation(hwnd, was_maximized ? std::optional<core::Rect>(start_rect) : std::nullopt);

    const core::Point cursor{static_cast<int32_t>(pt.x), static_cast<int32_t>(pt.y)};
    state_.start_drag(
        reinterpret_cast<uintptr_t>(hwnd), cursor, start_rect, was_maximized, config_.modifier);
    return true;
}

bool Hooks::begin_resize_on_window(HWND hwnd, POINT pt) {
    const core::Rect start_rect = get_window_rect(hwnd);
    const core::Rect visible_rect = get_visible_rect(hwnd);
    if (!start_rect.is_valid() || !visible_rect.is_valid()) {
        return false;
    }

    const core::Point cursor{static_cast<int32_t>(pt.x), static_cast<int32_t>(pt.y)};
    const core::Corner corner = core::detect_quadrant(visible_rect, cursor);
    const core::Size min_size = get_min_track_size(hwnd);
    start_window_operation(hwnd, std::nullopt);

    state_.start_resize(reinterpret_cast<uintptr_t>(hwnd),
                        cursor,
                        start_rect,
                        corner,
                        min_size,
                        config_.modifier);
    return true;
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
        if (info->dwExtraInfo != kInjectedExtraInfo) {
            const LRESULT res = instance_->handle_mouse(wparam, *info);
            if (res != 0) {
                return res;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT Hooks::handle_keyboard(WPARAM wparam, const KBDLLHOOKSTRUCT& info) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool pressed = (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN);
    const bool released = (wparam == WM_KEYUP || wparam == WM_SYSKEYUP);
    if (!pressed && !released) {
        return 0;
    }

    const auto vk = static_cast<uint32_t>(info.vkCode);
    if (pressed && (vk == core::kVkLWin || vk == core::kVkRWin || vk == core::kVkLMenu || vk == core::kVkRMenu)) {
        // In the hook the OS key state is still the one before this event: a fresh press reads "up",
        // autorepeat reads "down". Syncing drops a consumed flag left by a release we never saw
        // (Win+L, secure desktop), which would otherwise swallow this press and its release.
        sync_modifiers_from_os();
    }

    const core::KeyAction action = state_.on_key(vk, pressed);
    if (action.cancel_operation) {
        const auto& s = state_.session();
        worker_.schedule_cancel(
            reinterpret_cast<HWND>(s.window_id), s.start_rect, s.was_maximized);
    }
    if (action.mask_and_release_vk != 0) {
        mask_and_release_modifier(static_cast<WORD>(action.mask_and_release_vk));
    }

    return action.swallow ? 1 : 0;
}

LRESULT Hooks::handle_mouse(WPARAM wparam, const MSLLHOOKSTRUCT& info) {
    std::lock_guard<std::mutex> lock(mutex_);
    const core::Point cursor{
        .x = static_cast<int32_t>(info.pt.x),
        .y = static_cast<int32_t>(info.pt.y),
    };

    switch (wparam) {
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {
        sync_modifiers_from_os();

        const auto button =
            (wparam == WM_LBUTTONDOWN) ? core::MouseButton::Left : core::MouseButton::Right;
        const core::MouseDownAction decision =
            state_.on_mouse_down(button, config_.enabled, config_.modifier);
        if (decision.swallow) {
            return 1;
        }

        if (decision.try_start_drag) {
            HWND hwnd = find_target_window(info.pt, config_, false);
            if (!hwnd) {
                return 0;
            }
            if (config_.drag_threshold_px > 0) {
                state_.start_pending(
                    button, reinterpret_cast<uintptr_t>(hwnd), cursor, config_.drag_threshold_px);
                return 1;
            }
            return begin_drag_on_window(hwnd, info.pt) ? 1 : 0;
        }

        if (decision.try_start_resize) {
            HWND hwnd = find_target_window(info.pt, config_, true);
            if (!hwnd) {
                return 0;
            }
            if (config_.drag_threshold_px > 0) {
                state_.start_pending(
                    button, reinterpret_cast<uintptr_t>(hwnd), cursor, config_.drag_threshold_px);
                return 1;
            }
            return begin_resize_on_window(hwnd, info.pt) ? 1 : 0;
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!state_.is_tracking()) {
            return 0;
        }

        HWND hwnd = reinterpret_cast<HWND>(state_.session().window_id);
        if (!IsWindow(hwnd)) {
            state_.reset_operation();
            return 0;
        }

        const core::MouseMoveAction action = state_.on_mouse_move(cursor);
        if (action.activate_drag) {
            const POINT start_pt{state_.session().start_cursor.x, state_.session().start_cursor.y};
            if (!begin_drag_on_window(hwnd, start_pt)) {
                state_.reset_operation();
                return 0;
            }
            const auto& s = state_.session();
            worker_.schedule_drag(hwnd, s.start_rect, s.start_cursor, cursor, config_.snap_distance_px);
            return 0;
        }

        if (action.activate_resize) {
            const POINT start_pt{state_.session().start_cursor.x, state_.session().start_cursor.y};
            if (!begin_resize_on_window(hwnd, start_pt)) {
                state_.reset_operation();
                return 0;
            }
            if (const auto target = state_.compute_target_rect(cursor)) {
                worker_.schedule_rect(hwnd, *target);
            }
            return 0;
        }

        if (state_.mode() == core::Mode::Dragging) {
            const auto& s = state_.session();
            worker_.schedule_drag(hwnd, s.start_rect, s.start_cursor, cursor, config_.snap_distance_px);
        } else if (action.target_rect.has_value()) {
            worker_.schedule_rect(hwnd, *action.target_rect);
        }
        return 0;
    }

    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        const auto button =
            (wparam == WM_LBUTTONUP) ? core::MouseButton::Left : core::MouseButton::Right;
        const core::MouseUpAction action = state_.on_mouse_up(button);
        if (action.replay_click) {
            replay_mouse_click(button);
        }
        return action.swallow ? 1 : 0;
    }

    default:
        return 0;
    }
}

} // namespace wsk::win32
