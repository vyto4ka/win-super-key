#pragma once

#include "core/config.hpp"
#include "core/state.hpp"
#include "win32/worker.hpp"

#include <windows.h>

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
    static LRESULT CALLBACK keyboard_proc(int code, WPARAM wparam, LPARAM lparam);
    static LRESULT CALLBACK mouse_proc(int code, WPARAM wparam, LPARAM lparam);

    LRESULT handle_keyboard(WPARAM wparam, const KBDLLHOOKSTRUCT& info);
    LRESULT handle_mouse(WPARAM wparam, const MSLLHOOKSTRUCT& info);

    void sync_modifiers_from_os();
    bool begin_drag_on_window(HWND hwnd, POINT pt);
    bool begin_resize_on_window(HWND hwnd, POINT pt);
    void mask_and_release_win_key(WORD win_vk);
    void replay_mouse_click(core::MouseButton button);

    static Hooks* instance_;

    Worker& worker_;
    core::Config config_;
    core::StateMachine state_;

    HHOOK keyboard_hook_ = nullptr;
    HHOOK mouse_hook_ = nullptr;
};

} // namespace wsk::win32
