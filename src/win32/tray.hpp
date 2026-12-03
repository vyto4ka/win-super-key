#pragma once

#include <windows.h>
#include <shellapi.h>

#include <functional>

namespace wsk::win32 {

struct TrayCallbacks {
    std::function<bool()> is_enabled;
    std::function<void()> on_toggle_enabled;
    std::function<bool()> is_autostart;
    std::function<void()> on_toggle_autostart;
    std::function<void()> on_open_config;
    std::function<void()> on_reload_config;
    std::function<bool()> is_elevated;
    std::function<void()> on_restart_as_admin;
    std::function<void()> on_exit;
};

class Tray {
public:
    explicit Tray(TrayCallbacks callbacks);
    ~Tray();

    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;

    [[nodiscard]] bool create(HINSTANCE instance);
    void destroy();
    void update_tooltip();

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    LRESULT handle_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    void add_notify_icon();
    void remove_notify_icon();
    void show_context_menu();

    TrayCallbacks callbacks_;
    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT taskbar_created_msg_ = 0;
    NOTIFYICONDATAW nid_{};
    bool icon_added_ = false;
};

} // namespace wsk::win32
