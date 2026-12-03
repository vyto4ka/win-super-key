#include "win32/settings_dlg.hpp"
#include "win32/resource.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <string>

namespace wsk::win32 {

namespace {

constexpr wchar_t kSettingsClassName[] = L"WinSuperKeySettingsWindow";

enum ControlId : int {
    kIdModifierCombo = 2001,
    kIdThresholdEdit = 2002,
    kIdEnabledCheck = 2003,
    kIdBringToFrontCheck = 2004,
    kIdUnmaximizeCheck = 2005,
    kIdIgnoreFullscreenCheck = 2006,
    kIdAutostartCheck = 2007,
    kIdOpenConfigBtn = 2008,
    kIdRestartAdminBtn = 2009,
    kIdSaveBtn = 2010,
    kIdCancelBtn = 2011,
    kIdSnapEdit = 2012,
};

struct ModifierOption {
    core::Modifier value;
    const wchar_t* label;
};

constexpr std::array<ModifierOption, 5> kModifierOptions = {{
    {core::Modifier::Win, L"Win (любая)"},
    {core::Modifier::LeftWin, L"Левый Win"},
    {core::Modifier::RightWin, L"Правый Win"},
    {core::Modifier::Alt, L"Alt (любая)"},
    {core::Modifier::LeftAlt, L"Левый Alt"},
}};

void set_font(HWND ctrl, HFONT font) {
    if (ctrl && font) {
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

} // namespace

SettingsWindow::SettingsWindow(SettingsCallbacks callbacks)
    : callbacks_(std::move(callbacks)) {}

SettingsWindow::~SettingsWindow() {
    close();
}

int SettingsWindow::scale(int px) const {
    return MulDiv(px, static_cast<int>(dpi_), 96);
}

void SettingsWindow::show(HINSTANCE instance) {
    if (hwnd_ && IsWindow(hwnd_)) {
        load_values();
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        SetForegroundWindow(hwnd_);
        return;
    }

    instance_ = instance;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wc.lpszClassName = kSettingsClassName;

    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return;
    }

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    const DWORD ex_style = WS_EX_DLGMODALFRAME;

    // Окно открывается на мониторе под курсором и сразу создаётся там: его DPI, от которого считаются все
    // размеры ниже, — это DPI монитора, на котором окно создано.
    POINT cursor{};
    GetCursorPos(&cursor);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &mi);

    hwnd_ = CreateWindowExW(ex_style,
                            kSettingsClassName,
                            L"Настройки — win-super-key",
                            style,
                            mi.rcWork.left,
                            mi.rcWork.top,
                            460,
                            370,
                            nullptr,
                            nullptr,
                            instance_,
                            this);
    if (!hwnd_) {
        return;
    }

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0) {
        dpi_ = 96;
    }

    RECT desired{0, 0, scale(430), scale(366)};
    AdjustWindowRectExForDpi(&desired, style, FALSE, ex_style, dpi_);
    const int win_w = desired.right - desired.left;
    const int win_h = desired.bottom - desired.top;
    SetWindowPos(hwnd_,
                 nullptr,
                 mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - win_w) / 2,
                 mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - win_h) / 2,
                 win_w,
                 win_h,
                 SWP_NOZORDER);

    create_font();
    create_controls();
    load_values();

    ShowWindow(hwnd_, SW_SHOWNORMAL);
    UpdateWindow(hwnd_);
    SetForegroundWindow(hwnd_);
}

void SettingsWindow::create_font() {
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi_)) {
        font_ = CreateFontIndirectW(&ncm.lfMessageFont);
    } else {
        font_ = CreateFontW(-scale(14),
                            0,
                            0,
                            0,
                            FW_NORMAL,
                            FALSE,
                            FALSE,
                            FALSE,
                            DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_SWISS,
                            L"Segoe UI");
    }
}

void SettingsWindow::close() {
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
}

void SettingsWindow::create_controls() {
    const int margin = scale(16);
    const int content_w = scale(430) - margin * 2;
    int y = margin;

    // Клавиша-модификатор
    HWND lbl_mod = CreateWindowExW(0,
                                   L"STATIC",
                                   L"Клавиша-модификатор:",
                                   WS_CHILD | WS_VISIBLE,
                                   margin,
                                   y + scale(4),
                                   scale(175),
                                   scale(22),
                                   hwnd_,
                                   nullptr,
                                   instance_,
                                   nullptr);
    set_font(lbl_mod, font_);

    combo_modifier_ = CreateWindowExW(0,
                                      L"COMBOBOX",
                                      L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                      margin + scale(180),
                                      y,
                                      content_w - scale(180),
                                      scale(160),
                                      hwnd_,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdModifierCombo)),
                                      instance_,
                                      nullptr);
    set_font(combo_modifier_, font_);
    for (const auto& opt : kModifierOptions) {
        SendMessageW(combo_modifier_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(opt.label));
    }

    y += scale(34);

    // Числовые поля в пикселях: подпись слева, поле справа
    auto add_px_row = [&](int id, const wchar_t* text) -> HWND {
        HWND lbl = CreateWindowExW(0,
                                   L"STATIC",
                                   text,
                                   WS_CHILD | WS_VISIBLE,
                                   margin,
                                   y + scale(4),
                                   scale(260),
                                   scale(22),
                                   hwnd_,
                                   nullptr,
                                   instance_,
                                   nullptr);
        set_font(lbl, font_);

        HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE,
                                    L"EDIT",
                                    L"0",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER,
                                    margin + scale(265),
                                    y,
                                    scale(70),
                                    scale(24),
                                    hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                    instance_,
                                    nullptr);
        set_font(edit, font_);
        SendMessageW(edit, EM_SETLIMITTEXT, 3, 0);
        y += scale(36);
        return edit;
    };

    edit_threshold_ = add_px_row(kIdThresholdEdit, L"Порог начала движения (px):");
    edit_snap_ = add_px_row(kIdSnapEdit, L"Прилипание к краям (px, 0 = выкл.):");

    auto add_checkbox = [&](int id, const wchar_t* text) -> HWND {
        HWND cb = CreateWindowExW(0,
                                  L"BUTTON",
                                  text,
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                  margin,
                                  y,
                                  content_w,
                                  scale(24),
                                  hwnd_,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                  instance_,
                                  nullptr);
        set_font(cb, font_);
        y += scale(28);
        return cb;
    };

    chk_enabled_ = add_checkbox(kIdEnabledCheck, L"Включено (перехват Win + ЛКМ / ПКМ)");
    chk_bring_to_front_ =
        add_checkbox(kIdBringToFrontCheck, L"Поднимать окно на передний план при захвате");
    chk_unmaximize_ =
        add_checkbox(kIdUnmaximizeCheck, L"Восстанавливать максимизированное окно при перемещении");
    chk_ignore_fullscreen_ =
        add_checkbox(kIdIgnoreFullscreenCheck, L"Игнорировать полноэкранные окна (игры и видео)");
    chk_autostart_ = add_checkbox(kIdAutostartCheck, L"Запускать вместе с Windows");

    y += scale(10);

    // Дополнительные кнопки (конфиг и права администратора)
    HWND btn_cfg = CreateWindowExW(0,
                                   L"BUTTON",
                                   L"Открыть config.ini",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                   margin,
                                   y,
                                   scale(145),
                                   scale(28),
                                   hwnd_,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdOpenConfigBtn)),
                                   instance_,
                                   nullptr);
    set_font(btn_cfg, font_);

    const bool elevated = callbacks_.is_elevated ? callbacks_.is_elevated() : false;
    if (!elevated) {
        btn_admin_ = CreateWindowExW(
            0,
            L"BUTTON",
            L"От администратора",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            margin + scale(155),
            y,
            scale(150),
            scale(28),
            hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdRestartAdminBtn)),
            instance_,
            nullptr);
        set_font(btn_admin_, font_);
    }

    y += scale(42);

    // Нижние кнопки Сохранить / Отмена
    const int btn_w = scale(96);
    const int btn_h = scale(28);
    HWND btn_cancel = CreateWindowExW(0,
                                      L"BUTTON",
                                      L"Отмена",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                      margin + content_w - btn_w,
                                      y,
                                      btn_w,
                                      btn_h,
                                      hwnd_,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCancelBtn)),
                                      instance_,
                                      nullptr);
    set_font(btn_cancel, font_);

    HWND btn_save = CreateWindowExW(0,
                                    L"BUTTON",
                                    L"Сохранить",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                    margin + content_w - btn_w * 2 - scale(10),
                                    y,
                                    btn_w,
                                    btn_h,
                                    hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdSaveBtn)),
                                    instance_,
                                    nullptr);
    set_font(btn_save, font_);
}

void SettingsWindow::load_values() {
    write_controls(callbacks_.get_config ? callbacks_.get_config() : core::Config{},
                   callbacks_.is_autostart ? callbacks_.is_autostart() : false);
}

void SettingsWindow::save_values() {
    bool autostart = false;
    const core::Config cfg = read_controls(autostart);
    if (callbacks_.on_save) {
        callbacks_.on_save(cfg, autostart);
    }
    close();
}

void SettingsWindow::write_controls(const core::Config& cfg, bool autostart) {
    int selected = 0;
    for (size_t i = 0; i < kModifierOptions.size(); ++i) {
        if (kModifierOptions[i].value == cfg.modifier) {
            selected = static_cast<int>(i);
            break;
        }
    }
    SendMessageW(combo_modifier_, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);

    SetWindowTextW(edit_threshold_, std::to_wstring(cfg.drag_threshold_px).c_str());
    SetWindowTextW(edit_snap_, std::to_wstring(cfg.snap_distance_px).c_str());

    auto set_check = [](HWND cb, bool checked) {
        SendMessageW(cb, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    };

    set_check(chk_enabled_, cfg.enabled);
    set_check(chk_bring_to_front_, cfg.bring_to_front);
    set_check(chk_unmaximize_, cfg.unmaximize_on_drag);
    set_check(chk_ignore_fullscreen_, cfg.ignore_fullscreen);
    set_check(chk_autostart_, autostart);
}

core::Config SettingsWindow::read_controls(bool& autostart) const {
    // Fields the window has no controls for (the blacklists) keep their current values.
    core::Config cfg = callbacks_.get_config ? callbacks_.get_config() : core::Config{};

    const LRESULT sel = SendMessageW(combo_modifier_, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && static_cast<size_t>(sel) < kModifierOptions.size()) {
        cfg.modifier = kModifierOptions[static_cast<size_t>(sel)].value;
    }

    // Пустое поле — 0, как и раньше для порога; диапазон тот же, что при чтении config.ini
    auto read_px = [](HWND edit) -> int32_t {
        wchar_t buf[16]{};
        GetWindowTextW(edit, buf, static_cast<int>(std::size(buf)));
        try {
            return std::clamp(std::stoi(buf), 0, 100);
        } catch (...) {
            return 0;
        }
    };
    cfg.drag_threshold_px = read_px(edit_threshold_);
    cfg.snap_distance_px = read_px(edit_snap_);

    auto is_checked = [](HWND cb) -> bool {
        return SendMessageW(cb, BM_GETCHECK, 0, 0) == BST_CHECKED;
    };

    cfg.enabled = is_checked(chk_enabled_);
    cfg.bring_to_front = is_checked(chk_bring_to_front_);
    cfg.unmaximize_on_drag = is_checked(chk_unmaximize_);
    cfg.ignore_fullscreen = is_checked(chk_ignore_fullscreen_);
    autostart = is_checked(chk_autostart_);
    return cfg;
}

LRESULT CALLBACK SettingsWindow::window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    SettingsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->handle_message(hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT SettingsWindow::handle_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wparam);
        if (id == kIdSaveBtn || id == IDOK) {
            save_values();
            return 0;
        }
        if (id == kIdCancelBtn || id == IDCANCEL) {
            close();
            return 0;
        }
        if (id == kIdOpenConfigBtn) {
            if (callbacks_.on_open_config) {
                callbacks_.on_open_config();
            }
            return 0;
        }
        if (id == kIdRestartAdminBtn) {
            if (callbacks_.on_restart_as_admin) {
                callbacks_.on_restart_as_admin();
            }
            return 0;
        }
        break;
    }
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            close();
            return 0;
        }
        break;
    case WM_CLOSE:
        close();
        return 0;
    case WM_DPICHANGED: {
        // Moved to a monitor with another scale: rebuild the controls at it, keeping what was typed so far.
        bool autostart = false;
        const core::Config edited = combo_modifier_ ? read_controls(autostart) : core::Config{};
        dpi_ = HIWORD(wparam);
        if (combo_modifier_) {
            while (HWND child = GetWindow(hwnd, GW_CHILD)) {
                DestroyWindow(child);
            }
            create_font();
            create_controls();
            write_controls(edited, autostart);
        }
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        SetWindowPos(hwnd,
                     nullptr,
                     suggested->left,
                     suggested->top,
                     suggested->right - suggested->left,
                     suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_NCDESTROY:
        hwnd_ = nullptr;
        combo_modifier_ = nullptr;  // a later window's DPI change must not read the destroyed controls
        if (font_) {
            DeleteObject(font_);
            font_ = nullptr;
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

} // namespace wsk::win32
