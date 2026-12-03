#pragma once

#include "core/config.hpp"
#include "core/geometry.hpp"

#include <windows.h>

namespace wsk::win32 {

[[nodiscard]] core::Rect to_core_rect(const RECT& r);
[[nodiscard]] RECT to_win_rect(const core::Rect& r);

[[nodiscard]] HWND find_target_window(POINT cursor,
                                      const core::Config& cfg,
                                      bool for_resize);

[[nodiscard]] core::Rect get_window_rect(HWND hwnd);
[[nodiscard]] core::Rect get_visible_rect(HWND hwnd);
[[nodiscard]] core::Size get_min_track_size(HWND hwnd);

[[nodiscard]] bool prepare_window_for_drag(HWND hwnd,
                                           POINT cursor,
                                           const core::Config& cfg,
                                           core::Rect& out_start_rect,
                                           bool& out_was_maximized);

void bring_window_to_front_if_needed(HWND hwnd, const core::Config& cfg);

void apply_window_rect(HWND hwnd, const core::Rect& rect);

void restore_window_after_cancel(HWND hwnd,
                                 const core::Rect& start_rect,
                                 bool was_maximized);

} // namespace wsk::win32
