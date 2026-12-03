#pragma once

#include <cstdint>

namespace wsk::core {

struct Point {
    int32_t x = 0;
    int32_t y = 0;

    bool operator==(const Point&) const = default;
};

struct Size {
    int32_t width = 0;
    int32_t height = 0;

    bool operator==(const Size&) const = default;
};

struct Rect {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;

    [[nodiscard]] constexpr int32_t width() const { return right - left; }
    [[nodiscard]] constexpr int32_t height() const { return bottom - top; }
    [[nodiscard]] constexpr bool is_valid() const { return right > left && bottom > top; }

    bool operator==(const Rect&) const = default;
};

enum class Corner {
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight,
};

[[nodiscard]] Corner detect_quadrant(const Rect& visible, Point cursor);

// current_size is the window's size now, if it changed mid-drag (it rescaled itself on a monitor with
// another DPI): the window then keeps its centre's offset from the cursor. Empty means "same as start_rect".
[[nodiscard]] Rect compute_drag_rect(const Rect& start_rect,
                                     Point start_cursor,
                                     Point current_cursor,
                                     Size current_size = {});

// Shifts rect so that a visible edge within `distance` of an edge of `area` lands exactly on it.
// frame_margins holds, per side, how far the visible frame sits inside rect (Windows' invisible borders).
[[nodiscard]] Rect snap_to_edges(const Rect& rect, const Rect& frame_margins, const Rect& area, int32_t distance);

[[nodiscard]] Rect compute_resize_rect(const Rect& start_rect,
                                       Corner corner,
                                       Point start_cursor,
                                       Point current_cursor,
                                       Size min_size);

[[nodiscard]] Rect compute_unmaximize_rect(const Rect& normal_rect,
                                           const Rect& monitor_work_area,
                                           Point cursor);

} // namespace wsk::core
