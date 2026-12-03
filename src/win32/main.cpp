#include "win32/hooks.hpp"
#include "win32/settings_dlg.hpp"
#include "win32/system.hpp"
#include "win32/tray.hpp"
#include "win32/worker.hpp"

#include <windows.h>
#include <commctrl.h>

#include <cwchar>

namespace {

constexpr wchar_t kSingleInstanceMutex[] = L"Local\\win-super-key-single-instance";

struct UniqueHandle {
    HANDLE handle = nullptr;
    ~UniqueHandle() {
        if (handle) {
            CloseHandle(handle);
        }
    }
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmd_line, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    const bool is_elevated_restart =
        (cmd_line != nullptr && std::wcsstr(cmd_line, L"--elevated-restart") != nullptr);

    UniqueHandle mutex{};
    for (int attempt = 0; attempt < (is_elevated_restart ? 20 : 1); ++attempt) {
        mutex.handle = CreateMutexW(nullptr, FALSE, kSingleInstanceMutex);
        const DWORD error = GetLastError();
        if (mutex.handle && error != ERROR_ALREADY_EXISTS) {
            break;
        }
        // A normal process may not even open the mutex of an elevated instance: that one is running too.
        if (!mutex.handle && error != ERROR_ACCESS_DENIED) {
            return 1;
        }
        if (mutex.handle) {
            CloseHandle(mutex.handle);
            mutex.handle = nullptr;
        }
        if (!is_elevated_restart) {
            if (HWND existing = FindWindowW(wsk::win32::kTrayWindowClass, nullptr)) {
                PostMessageW(existing, wsk::win32::kShowSettingsMsg, 0, 0);
            }
            return 0;
        }
        Sleep(100);
    }

    if (!mutex.handle) {
        return 0;
    }

    const auto config_path = wsk::win32::get_config_path();
    wsk::core::Config config = wsk::win32::load_or_create_config(config_path);

    wsk::win32::Worker worker;
    wsk::win32::Hooks hooks(worker, config);
    if (!hooks.install()) {
        MessageBoxW(nullptr,
                    L"Не удалось установить системные хуки клавиатуры и мыши.",
                    L"win-super-key",
                    MB_ICONERROR | MB_OK);
        return 1;
    }

    wsk::win32::Tray* tray_ptr = nullptr;

    wsk::win32::SettingsCallbacks settings_cb{};
    settings_cb.get_config = [&] { return hooks.config(); };
    settings_cb.is_autostart = [] { return wsk::win32::is_autostart_enabled(); };
    settings_cb.is_elevated = [] { return wsk::win32::is_elevated(); };
    settings_cb.on_save = [&](const wsk::core::Config& updated, bool autostart) {
        hooks.update_config(updated);
        wsk::win32::save_config(config_path, updated);
        wsk::win32::set_autostart_enabled(autostart);
        if (tray_ptr) {
            tray_ptr->update_state();
        }
    };
    settings_cb.on_open_config = [&] { wsk::win32::open_file_in_editor(config_path); };
    settings_cb.on_restart_as_admin = [&] {
        if (wsk::win32::restart_as_admin()) {
            PostQuitMessage(0);
        }
    };

    wsk::win32::SettingsWindow settings(std::move(settings_cb));

    wsk::win32::TrayCallbacks tray_cb{};
    tray_cb.is_enabled = [&] { return hooks.is_enabled(); };
    tray_cb.on_toggle_enabled = [&] {
        hooks.set_enabled(!hooks.is_enabled());
        wsk::win32::save_config(config_path, hooks.config());
    };
    tray_cb.on_open_settings = [&] { settings.show(instance); };
    tray_cb.is_autostart = [] { return wsk::win32::is_autostart_enabled(); };
    tray_cb.on_toggle_autostart = [] {
        wsk::win32::set_autostart_enabled(!wsk::win32::is_autostart_enabled());
    };
    tray_cb.on_open_config = [&] { wsk::win32::open_file_in_editor(config_path); };
    tray_cb.on_reload_config = [&] {
        hooks.update_config(wsk::win32::load_or_create_config(config_path));
    };
    tray_cb.is_elevated = [] { return wsk::win32::is_elevated(); };
    tray_cb.on_restart_as_admin = [&] {
        if (wsk::win32::restart_as_admin()) {
            PostQuitMessage(0);
        }
    };
    tray_cb.on_exit = [] { PostQuitMessage(0); };

    wsk::win32::Tray tray(std::move(tray_cb));
    tray_ptr = &tray;
    if (!tray.create(instance)) {
        hooks.uninstall();
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (HWND dlg = settings.hwnd(); dlg && IsDialogMessageW(dlg, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    settings.close();
    tray.destroy();
    hooks.uninstall();
    worker.stop();
    return 0;
}
