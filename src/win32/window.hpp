#pragma once

#include "core/config.hpp"
#include "core/geometry.hpp"

#include <windows.h>

#include <optional>

namespace wsk::win32 {

[[nodiscard]] core::Rect to_core_rect(const RECT& r);
[[nodiscard]] RECT to_win_rect(const core::Rect& r);

[[nodiscard]] HWND find_target_window(POINT cursor,
                                      const core::Config& cfg,
                                      bool for_resize);

[[nodiscard]] core::Rect get_window_rect(HWND hwnd);
[[nodiscard]] core::Rect get_visible_rect(HWND hwnd);
[[nodiscard]] core::Size get_min_track_size(HWND hwnd);

[[nodiscard]] bool compute_drag_start(HWND hwnd,
                                      POINT cursor,
                                      const core::Config& cfg,
                                      core::Rect& out_start_rect,
                                      bool& out_was_maximized);

// Everything below sends messages to hwnd and blocks on a hung window:
// call it from the worker thread only, never from the low-level hooks.

// Returns the placement the window had before it was unmaximized, so a cancel can restore it exactly.
std::optional<WINDOWPLACEMENT> begin_window_operation(HWND hwnd,
                                                      const std::optional<core::Rect>& unmaximize_to,
                                                      bool raise);

void apply_window_rect(HWND hwnd, const core::Rect& rect);

void restore_window_after_cancel(HWND hwnd,
                                 const core::Rect& start_rect,
                                 bool was_maximized,
                                 const std::optional<WINDOWPLACEMENT>& maximized_placement);

} // namespace wsk::win32
