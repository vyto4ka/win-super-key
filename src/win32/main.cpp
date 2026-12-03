#include "win32/hooks.hpp"
#include "win32/system.hpp"
#include "win32/tray.hpp"
#include "win32/worker.hpp"

#include <windows.h>

#include <cstring>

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

    const bool is_elevated_restart =
        (cmd_line != nullptr && std::wcsstr(cmd_line, L"--elevated-restart") != nullptr);

    UniqueHandle mutex{};
    for (int attempt = 0; attempt < (is_elevated_restart ? 20 : 1); ++attempt) {
        mutex.handle = CreateMutexW(nullptr, FALSE, kSingleInstanceMutex);
        if (!mutex.handle) {
            return 1;
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            break;
        }
        CloseHandle(mutex.handle);
        mutex.handle = nullptr;
        if (!is_elevated_restart) {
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

    wsk::win32::TrayCallbacks callbacks{};
    callbacks.is_enabled = [&] { return hooks.is_enabled(); };
    callbacks.on_toggle_enabled = [&] {
        hooks.set_enabled(!hooks.is_enabled());
        wsk::win32::save_config(config_path, hooks.config());
    };
    callbacks.is_autostart = [] { return wsk::win32::is_autostart_enabled(); };
    callbacks.on_toggle_autostart = [] {
        wsk::win32::set_autostart_enabled(!wsk::win32::is_autostart_enabled());
    };
    callbacks.on_open_config = [&] { wsk::win32::open_file_in_editor(config_path); };
    callbacks.on_reload_config = [&] {
        hooks.update_config(wsk::win32::load_or_create_config(config_path));
    };
    callbacks.is_elevated = [] { return wsk::win32::is_elevated(); };
    callbacks.on_restart_as_admin = [&] {
        if (wsk::win32::restart_as_admin()) {
            PostQuitMessage(0);
        }
    };
    callbacks.on_exit = [] { PostQuitMessage(0); };

    wsk::win32::Tray tray(std::move(callbacks));
    if (!tray.create(instance)) {
        hooks.uninstall();
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    tray.destroy();
    hooks.uninstall();
    worker.stop();
    return 0;
}
