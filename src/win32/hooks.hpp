#pragma once

#include "core/config.hpp"
#include "core/state.hpp"
#include "win32/worker.hpp"

#include <windows.h>

#include <mutex>
#include <optional>
#include <thread>

namespace wsk::win32 {

class Hooks {
public:
    Hooks(Worker& worker, core::Config config);
    ~Hooks();

    Hooks(const Hooks&) = delete;
    Hooks& operator=(const Hooks&) = delete;

    [[nodiscard]] bool install();
    void uninstall();

    void update_config(const core::Config& config);
    [[nodiscard]] const core::Config& config() const { return config_; }
    void set_enabled(bool enabled);
    [[nodiscard]] bool is_enabled() const { return config_.enabled; }

private:
    static LRESULT CALLBACK keyboard_proc(int code, WPARAM wparam, LPARAM lparam) noexcept;
    static LRESULT CALLBACK mouse_proc(int code, WPARAM wparam, LPARAM lparam) noexcept;

    void run(HANDLE ready, bool& installed);

    LRESULT handle_keyboard(WPARAM wparam, const KBDLLHOOKSTRUCT& info);
    LRESULT handle_mouse(WPARAM wparam, const MSLLHOOKSTRUCT& info);

    void sync_modifiers_from_os();
    void schedule_window_operation(HWND hwnd, const std::optional<core::Rect>& unmaximize_to);
    bool begin_drag_on_window(HWND hwnd, POINT pt);
    bool begin_resize_on_window(HWND hwnd, POINT pt);
    void mask_and_release_modifier(WORD vk);
    void replay_mouse_click(core::MouseButton button);

    static Hooks* instance_;

    Worker& worker_;
    // Written only by the UI thread, read by both; the hook thread reads it under mutex_.
    core::Config config_;
    core::StateMachine state_;
    // Guards config_ writes and state_ between the UI thread and the hook thread.
    std::mutex mutex_;
    // Runs nothing but the hooks' message loop, so slow UI work can never delay input.
    std::thread thread_;
};

} // namespace wsk::win32
