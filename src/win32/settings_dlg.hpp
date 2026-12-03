#pragma once

#include "core/config.hpp"

#include <windows.h>

#include <functional>

namespace wsk::win32 {

struct SettingsCallbacks {
    std::function<core::Config()> get_config;
    std::function<bool()> is_autostart;
    std::function<bool()> is_elevated;
    std::function<void(const core::Config&, bool autostart)> on_save;
    std::function<void()> on_open_config;
    std::function<void()> on_restart_as_admin;
};

class SettingsWindow {
public:
    explicit SettingsWindow(SettingsCallbacks callbacks);
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    void show(HINSTANCE instance);
    void close();
    [[nodiscard]] HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    LRESULT handle_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    void create_font();
    void create_controls();
    void load_values();
    void save_values();
    [[nodiscard]] core::Config read_controls(bool& autostart) const;
    void write_controls(const core::Config& cfg, bool autostart);
    [[nodiscard]] int scale(int px) const;

    SettingsCallbacks callbacks_;
    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    UINT dpi_ = 96;

    HWND combo_modifier_ = nullptr;
    HWND edit_threshold_ = nullptr;
    HWND edit_snap_ = nullptr;
    HWND chk_enabled_ = nullptr;
    HWND chk_bring_to_front_ = nullptr;
    HWND chk_unmaximize_ = nullptr;
    HWND chk_ignore_fullscreen_ = nullptr;
    HWND chk_autostart_ = nullptr;
    HWND btn_admin_ = nullptr;
};

} // namespace wsk::win32
