#include "win32/window.hpp"

#include <dwmapi.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>

namespace wsk::win32 {

namespace {

std::string wide_to_utf8(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8,
                                           0,
                                           ws.data(),
                                           static_cast<int>(ws.size()),
                                           nullptr,
                                           0,
                                           nullptr,
                                           nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8,
                        0,
                        ws.data(),
                        static_cast<int>(ws.size()),
                        out.data(),
                        needed,
                        nullptr,
                        nullptr);
    return out;
}

std::string get_window_class_utf8(HWND hwnd) {
    wchar_t buf[256]{};
    const int len = GetClassNameW(hwnd, buf, static_cast<int>(std::size(buf)));
    if (len <= 0) {
        return {};
    }
    return wide_to_utf8(std::wstring_view(buf, static_cast<size_t>(len)));
}

std::string get_process_name_utf8(DWORD pid) {
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) {
        return {};
    }

    wchar_t path[MAX_PATH * 2]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::string result;
    if (QueryFullProcessImageNameW(proc, 0, path, &size) && size > 0) {
        std::wstring_view full(path, size);
        const size_t slash = full.find_last_of(L"\\/");
        if (slash != std::wstring_view::npos) {
            full.remove_prefix(slash + 1);
        }
        result = wide_to_utf8(full);
    }
    CloseHandle(proc);
    return result;
}

bool is_system_excluded_class(std::string_view cls) {
    static constexpr std::array<std::string_view, 10> kExcluded = {
        "Progman",
        "WorkerW",
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "NotifyIconOverflowWindow",
        "Windows.UI.Core.CoreWindow",
        "#32768",
        "MultitaskingViewFrame",         // Alt+Tab / Task View, Windows 10
        "XamlExplorerHostIslandWindow",  // Alt+Tab / Task View, Windows 11: full-screen, would eat the click
        "TaskListThumbnailWnd",
    };

    for (std::string_view item : kExcluded) {
        if (cls == item) {
            return true;
        }
    }
    return false;
}

// Mandatory integrity level of a process (SECURITY_MANDATORY_*_RID), or 0 if its token can't be read.
DWORD integrity_level(HANDLE process) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) {
        return 0;
    }
    DWORD level = 0;
    alignas(TOKEN_MANDATORY_LABEL) BYTE buf[64]{};  // the label and its one-subauthority SID
    DWORD size = 0;
    if (GetTokenInformation(token, TokenIntegrityLevel, buf, sizeof(buf), &size)) {
        const PSID sid = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(buf)->Label.Sid;
        level = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1u);
    }
    CloseHandle(token);
    return level;
}

// UIPI drops our SetWindowPos on a window of a process above our integrity level (an elevated one while we
// are not, e.g. Task Manager), so grabbing it would only swallow the click. Unknown counts as not above.
bool is_above_our_integrity(DWORD pid) {
    static const DWORD ours = integrity_level(GetCurrentProcess());
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return false;
    }
    const DWORD theirs = integrity_level(process);
    CloseHandle(process);
    return ours != 0 && theirs > ours;
}

bool is_cloaked_window(HWND hwnd) {
    DWORD cloaked = 0;
    const HRESULT hr = DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return SUCCEEDED(hr) && cloaked != 0;
}

bool is_fullscreen_window(HWND hwnd) {
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if ((style & WS_CAPTION) == WS_CAPTION) {
        return false;
    }

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (!mon) {
        return false;
    }

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }

    RECT wr{};
    if (!GetWindowRect(hwnd, &wr)) {
        return false;
    }

    return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
           wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

} // namespace

core::Rect to_core_rect(const RECT& r) {
    return core::Rect{
        .left = static_cast<int32_t>(r.left),
        .top = static_cast<int32_t>(r.top),
        .right = static_cast<int32_t>(r.right),
        .bottom = static_cast<int32_t>(r.bottom),
    };
}

RECT to_win_rect(const core::Rect& r) {
    return RECT{
        static_cast<LONG>(r.left),
        static_cast<LONG>(r.top),
        static_cast<LONG>(r.right),
        static_cast<LONG>(r.bottom),
    };
}

HWND find_target_window(POINT cursor, const core::Config& cfg, bool for_resize) {
    HWND child = WindowFromPoint(cursor);
    if (!child) {
        return nullptr;
    }

    HWND hwnd = GetAncestor(child, GA_ROOT);
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        return nullptr;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        return nullptr;
    }

    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if ((style & WS_DISABLED) != 0) {
        return nullptr;
    }

    if (for_resize) {
        if (IsZoomed(hwnd) || (style & WS_THICKFRAME) == 0) {
            return nullptr;
        }
    } else if (IsZoomed(hwnd) && !cfg.unmaximize_on_drag) {
        // Can't be dragged; turning it away here lets the click through, also with a drag threshold.
        return nullptr;
    }

    if (is_above_our_integrity(pid)) {
        return nullptr;
    }

    if (is_cloaked_window(hwnd)) {
        return nullptr;
    }

    const std::string cls = get_window_class_utf8(hwnd);
    if (is_system_excluded_class(cls)) {
        return nullptr;
    }

    if (cfg.ignore_fullscreen && is_fullscreen_window(hwnd)) {
        return nullptr;
    }

    if (!cfg.blacklist_classes.empty() &&
        core::is_in_list_case_insensitive(cfg.blacklist_classes, cls)) {
        return nullptr;
    }

    if (!cfg.blacklist_processes.empty()) {
        const std::string proc = get_process_name_utf8(pid);
        if (!proc.empty() && core::is_in_list_case_insensitive(cfg.blacklist_processes, proc)) {
            return nullptr;
        }
    }

    return hwnd;
}

core::Rect get_window_rect(HWND hwnd) {
    RECT r{};
    if (!GetWindowRect(hwnd, &r)) {
        return {};
    }
    return to_core_rect(r);
}

core::Rect get_visible_rect(HWND hwnd) {
    RECT r{};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))) {
        return to_core_rect(r);
    }
    return get_window_rect(hwnd);
}

core::Size get_min_track_size(HWND hwnd) {
    MINMAXINFO mmi{};
    DWORD_PTR result = 0;
    const LRESULT ok = SendMessageTimeoutW(hwnd,
                                           WM_GETMINMAXINFO,
                                           0,
                                           reinterpret_cast<LPARAM>(&mmi),
                                           // BLOCK: called from the hooks under their lock, so this thread
                                           // must not run nested hook callbacks while it waits.
                                           SMTO_ABORTIFHUNG | SMTO_BLOCK,
                                           50,
                                           &result);

    int32_t min_w = 160;
    int32_t min_h = 100;
    if (ok != 0) {
        if (mmi.ptMinTrackSize.x > 0) {
            min_w = std::max<int32_t>(min_w, static_cast<int32_t>(mmi.ptMinTrackSize.x));
        }
        if (mmi.ptMinTrackSize.y > 0) {
            min_h = std::max<int32_t>(min_h, static_cast<int32_t>(mmi.ptMinTrackSize.y));
        }
    }
    return core::Size{.width = min_w, .height = min_h};
}

bool compute_drag_start(HWND hwnd,
                        POINT cursor,
                        const core::Config& cfg,
                        core::Rect& out_start_rect,
                        bool& out_was_maximized) {
    out_was_maximized = false;

    if (IsZoomed(hwnd)) {
        if (!cfg.unmaximize_on_drag) {
            return false;
        }

        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (!GetWindowPlacement(hwnd, &wp)) {
            return false;
        }

        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        core::Rect work_area{};
        if (mon && GetMonitorInfoW(mon, &mi)) {
            work_area = to_core_rect(mi.rcWork);
        }

        const core::Rect normal_rect = to_core_rect(wp.rcNormalPosition);
        const core::Rect target = core::compute_unmaximize_rect(
            normal_rect, work_area, core::Point{static_cast<int32_t>(cursor.x), static_cast<int32_t>(cursor.y)});

        out_start_rect = target;
        out_was_maximized = true;
    } else {
        out_start_rect = get_window_rect(hwnd);
        if (!out_start_rect.is_valid()) {
            return false;
        }
    }
    return true;
}

namespace {

// A frozen window must not stall the worker, and with it every drag queued behind it.
// Changes to a window that answers are applied and waited for (which also paces the drag);
// a window that doesn't answer within 50 ms only gets the change posted to its queue.
bool responds(HWND hwnd) {
    DWORD_PTR ignored = 0;
    return SendMessageTimeoutW(hwnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 50, &ignored) != 0;
}

// rcNormalPosition is in workspace coordinates: screen coordinates shifted by the taskbar's offset.
RECT to_workspace_rect(HWND hwnd, const core::Rect& rect) {
    RECT out = to_win_rect(rect);
    if ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) {
        return out;
    }
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromRect(&out, MONITOR_DEFAULTTONEAREST), &mi)) {
        OffsetRect(&out, mi.rcMonitor.left - mi.rcWork.left, mi.rcMonitor.top - mi.rcWork.top);
    }
    return out;
}

HMONITOR monitor_of(const core::Rect& rect) {
    const RECT r = to_win_rect(rect);
    return MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
}

core::Rect offset(const core::Rect& r, int32_t dx, int32_t dy) {
    return core::Rect{.left = r.left + dx, .top = r.top + dy, .right = r.right + dx, .bottom = r.bottom + dy};
}

// How far [lo, hi) has to move to contain v.
int32_t distance_to_contain(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? v - lo : (v >= hi ? v - hi + 1 : 0);
}

// Moves rect by up to (dx, dy): as far as it stays on `monitor`, the one holding most of it.
// shortcut: the binary search assumes the monitor changes once along the way, true for any sane layout.
core::Rect offset_on_monitor(const core::Rect& rect, int32_t dx, int32_t dy, HMONITOR monitor) {
    const int32_t n = std::max(std::abs(dx), std::abs(dy));
    if (n == 0 || monitor_of(offset(rect, dx, dy)) == monitor) {
        return offset(rect, dx, dy);
    }
    int32_t ok = 0;
    int32_t bad = n;
    while (bad - ok > 1) {
        const int32_t mid = ok + (bad - ok) / 2;
        (monitor_of(offset(rect, dx * mid / n, dy * mid / n)) == monitor ? ok : bad) = mid;
    }
    return offset(rect, dx * ok / n, dy * ok / n);
}

} // namespace

std::optional<WINDOWPLACEMENT> begin_window_operation(HWND hwnd,
                                                      const std::optional<core::Rect>& unmaximize_to,
                                                      bool raise) {
    if (!IsWindow(hwnd)) {
        return std::nullopt;
    }
    const bool responsive = responds(hwnd);

    std::optional<WINDOWPLACEMENT> original;
    if (unmaximize_to) {
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            original = wp;
            // Restore straight into the target rect: SW_RESTORE first flashes the old normal position.
            wp.flags = responsive ? 0 : WPF_ASYNCWINDOWPLACEMENT;
            wp.showCmd = SW_SHOWNOACTIVATE;
            wp.rcNormalPosition = to_workspace_rect(hwnd, *unmaximize_to);
            SetWindowPlacement(hwnd, &wp);
        }
        // Exact screen position, in case the workspace conversion is off (DPI, odd taskbar setups).
        apply_window_rect(hwnd, *unmaximize_to);
    }
    if (raise) {
        SetWindowPos(hwnd,
                     HWND_TOP,
                     0,
                     0,
                     0,
                     0,
                     SWP_NOMOVE | SWP_NOSIZE | (responsive ? 0 : SWP_ASYNCWINDOWPOS));
    }
    return original;
}

void apply_window_rect(HWND hwnd, const core::Rect& rect) {
    if (!IsWindow(hwnd) || !rect.is_valid()) {
        return;
    }
    SetWindowPos(hwnd,
                 nullptr,
                 rect.left,
                 rect.top,
                 rect.width(),
                 rect.height(),
                 SWP_NOZORDER | SWP_NOACTIVATE | (responds(hwnd) ? 0 : SWP_ASYNCWINDOWPOS));
}

void drag_window(HWND hwnd,
                 const core::Rect& start_rect,
                 core::Point start_cursor,
                 core::Point cursor,
                 int32_t snap_distance) {
    if (!IsWindow(hwnd)) {
        return;
    }
    // Its current size, not start_rect's: on a monitor with another DPI the window rescales itself,
    // and forcing the old size back would undo that on every mouse move.
    const core::Rect now = get_window_rect(hwnd);
    core::Rect target =
        core::compute_drag_rect(start_rect, start_cursor, cursor, core::Size{now.width(), now.height()});

    // A window that shrank around its centre can leave the cursor outside it. Pull it back under the cursor,
    // but only as far as the same monitor keeps most of it: handing it over would rescale it straight back.
    const HMONITOR monitor = monitor_of(target);
    target = offset_on_monitor(target, 0, distance_to_contain(cursor.y, target.top, target.bottom), monitor);
    target = offset_on_monitor(target, distance_to_contain(cursor.x, target.left, target.right), 0, monitor);

    if (snap_distance > 0 && now.is_valid()) {
        const core::Rect visible = get_visible_rect(hwnd);
        const core::Rect margins{
            .left = visible.left - now.left,
            .top = visible.top - now.top,
            .right = now.right - visible.right,
            .bottom = now.bottom - visible.bottom,
        };
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromPoint(POINT{cursor.x, cursor.y}, MONITOR_DEFAULTTONEAREST), &mi)) {
            const int32_t distance = MulDiv(snap_distance, static_cast<int>(GetDpiForWindow(hwnd)), 96);
            target = core::snap_to_edges(target, margins, to_core_rect(mi.rcWork), distance);
        }
    }

    SetWindowPos(hwnd,
                 nullptr,
                 target.left,
                 target.top,
                 0,
                 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | (responds(hwnd) ? 0 : SWP_ASYNCWINDOWPOS));
}

void restore_window_after_cancel(HWND hwnd,
                                 const core::Rect& start_rect,
                                 bool was_maximized,
                                 const std::optional<WINDOWPLACEMENT>& maximized_placement) {
    if (!IsWindow(hwnd)) {
        return;
    }
    if (maximized_placement) {
        // Re-maximizes and keeps the normal position the window had before we grabbed it.
        WINDOWPLACEMENT wp = *maximized_placement;
        wp.flags |= responds(hwnd) ? 0 : WPF_ASYNCWINDOWPLACEMENT;
        SetWindowPlacement(hwnd, &wp);
        return;
    }
    if (start_rect.is_valid()) {
        apply_window_rect(hwnd, start_rect);
    }
    if (was_maximized) {
        ShowWindowAsync(hwnd, SW_MAXIMIZE);
    }
}

} // namespace wsk::win32
