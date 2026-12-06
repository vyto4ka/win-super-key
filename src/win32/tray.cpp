#include "win32/tray.hpp"
#include "win32/resource.hpp"

#include <iterator>

namespace wsk::win32 {

namespace {

constexpr UINT kTrayCallbackMsg = WM_APP + 1;
constexpr UINT kTrayIconId = 1;

enum MenuCommand : UINT {
    kCmdOpenSettings = 1000,
    kCmdToggleEnabled = 1001,
    kCmdToggleAutostart = 1002,
    kCmdOpenConfig = 1003,
    kCmdReloadConfig = 1004,
    kCmdRestartAdmin = 1005,
    kCmdExit = 1006,
};

HICON load_tray_icon(HINSTANCE instance, UINT res_id) {
    const int cx = GetSystemMetrics(SM_CXSMICON);
    const int cy = GetSystemMetrics(SM_CYSMICON);
    HICON icon = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(res_id), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
    if (!icon) {
        icon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    return icon;
}

} // namespace

Tray::Tray(TrayCallbacks callbacks) : callbacks_(std::move(callbacks)) {}

Tray::~Tray() {
    destroy();
}

bool Tray::create(HINSTANCE instance) {
    instance_ = instance;
    taskbar_created_msg_ = RegisterWindowMessageW(L"TaskbarCreated");

    icon_active_ = load_tray_icon(instance_, IDI_APP_ICON);
    icon_paused_ = load_tray_icon(instance_, IDI_APP_PAUSED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance_;
    wc.lpszClassName = kTrayWindowClass;

    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    // Скрытое top-level окно (не HWND_MESSAGE), чтобы получать широковещательное TaskbarCreated.
    hwnd_ = CreateWindowExW(0,
                            kTrayWindowClass,
                            L"win-super-key",
                            0,
                            0,
                            0,
                            0,
                            0,
                            nullptr,
                            nullptr,
                            instance_,
                            this);
    if (!hwnd_) {
        return false;
    }

    // Running elevated, UIPI drops these when they come from Explorer or from a normal second launch:
    // the icon would not come back after Explorer restarts, and a second launch could not reach us.
    if (taskbar_created_msg_ != 0) {
        ChangeWindowMessageFilterEx(hwnd_, taskbar_created_msg_, MSGFLT_ALLOW, nullptr);
    }
    ChangeWindowMessageFilterEx(hwnd_, kShowSettingsMsg, MSGFLT_ALLOW, nullptr);

    add_notify_icon();
    return icon_added_;
}

void Tray::destroy() {
    remove_notify_icon();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (icon_active_) {
        DestroyIcon(icon_active_);
        icon_active_ = nullptr;
    }
    if (icon_paused_) {
        DestroyIcon(icon_paused_);
        icon_paused_ = nullptr;
    }
}

void Tray::add_notify_icon() {
    nid_ = {};
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = hwnd_;
    nid_.uID = kTrayIconId;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = kTrayCallbackMsg;
    update_state();

    icon_added_ = (Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE);
}

void Tray::remove_notify_icon() {
    if (icon_added_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        icon_added_ = false;
    }
}

void Tray::update_state() {
    const bool enabled = callbacks_.is_enabled ? callbacks_.is_enabled() : true;
    const wchar_t* tip = enabled ? L"win-super-key (активно)" : L"win-super-key (пауза)";
    lstrcpynW(nid_.szTip, tip, static_cast<int>(std::size(nid_.szTip)));
    nid_.hIcon = enabled ? icon_active_ : icon_paused_;
    if (icon_added_) {
        Shell_NotifyIconW(NIM_MODIFY, &nid_);
    }
}

void Tray::show_context_menu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    const bool enabled = callbacks_.is_enabled ? callbacks_.is_enabled() : true;
    const bool autostart = callbacks_.is_autostart ? callbacks_.is_autostart() : false;
    const bool elevated = callbacks_.is_elevated ? callbacks_.is_elevated() : false;

    AppendMenuW(menu, MF_STRING, kCmdOpenSettings, L"Настройки...");
    SetMenuDefaultItem(menu, kCmdOpenSettings, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (enabled ? MF_CHECKED : MF_UNCHECKED), kCmdToggleEnabled, L"Включено");
    AppendMenuW(menu,
                MF_STRING | (autostart ? MF_CHECKED : MF_UNCHECKED),
                kCmdToggleAutostart,
                L"Автозапуск с Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdOpenConfig, L"Открыть config.ini");
    AppendMenuW(menu, MF_STRING, kCmdReloadConfig, L"Перезагрузить конфиг");

    if (!elevated) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kCmdRestartAdmin, L"Перезапустить от администратора");
    }

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, L"Выход");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    const UINT cmd = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_, nullptr));
    DestroyMenu(menu);
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    switch (cmd) {
    case kCmdOpenSettings:
        if (callbacks_.on_open_settings) {
            callbacks_.on_open_settings();
        }
        break;
    case kCmdToggleEnabled:
        if (callbacks_.on_toggle_enabled) {
            callbacks_.on_toggle_enabled();
        }
        update_state();
        break;
    case kCmdToggleAutostart:
        if (callbacks_.on_toggle_autostart) {
            callbacks_.on_toggle_autostart();
        }
        break;
    case kCmdOpenConfig:
        if (callbacks_.on_open_config) {
            callbacks_.on_open_config();
        }
        break;
    case kCmdReloadConfig:
        if (callbacks_.on_reload_config) {
            callbacks_.on_reload_config();
        }
        update_state();
        break;
    case kCmdRestartAdmin:
        if (callbacks_.on_restart_as_admin) {
            callbacks_.on_restart_as_admin();
        }
        break;
    case kCmdExit:
        if (callbacks_.on_exit) {
            callbacks_.on_exit();
        }
        break;
    default:
        break;
    }
}

LRESULT CALLBACK Tray::window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    Tray* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<Tray*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<Tray*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->handle_message(hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT Tray::handle_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == kTrayCallbackMsg) {
        if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU) {
            show_context_menu();
        } else if (lparam == WM_LBUTTONDBLCLK) {
            if (callbacks_.on_open_settings) {
                callbacks_.on_open_settings();
            }
        }
        return 0;
    }

    if (msg == kShowSettingsMsg) {
        if (callbacks_.on_open_settings) {
            callbacks_.on_open_settings();
        }
        return 0;
    }

    if (taskbar_created_msg_ != 0 && msg == taskbar_created_msg_) {
        icon_added_ = false;
        add_notify_icon();
        return 0;
    }

    if (msg == WM_CLOSE) {
        if (callbacks_.on_exit) {
            callbacks_.on_exit();
        }
        return 0;
    }

    if (msg == WM_DESTROY) {
        remove_notify_icon();
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

} // namespace wsk::win32
