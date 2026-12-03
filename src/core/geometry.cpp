#include "core/geometry.hpp"

#include <algorithm>
#include <cstdlib>

namespace wsk::core {

Corner detect_quadrant(const Rect& visible, Point cursor) {
    const int64_t mid_x = (static_cast<int64_t>(visible.left) + visible.right) / 2;
    const int64_t mid_y = (static_cast<int64_t>(visible.top) + visible.bottom) / 2;

    const bool is_left = cursor.x < mid_x;
    const bool is_top = cursor.y < mid_y;

    if (is_left && is_top) {
        return Corner::TopLeft;
    }
    if (!is_left && is_top) {
        return Corner::TopRight;
    }
    if (is_left && !is_top) {
        return Corner::BottomLeft;
    }
    return Corner::BottomRight;
}

Rect compute_drag_rect(const Rect& start_rect, Point start_cursor, Point current_cursor, Size current_size) {
    const int32_t start_w = start_rect.width();
    const int32_t start_h = start_rect.height();
    const int32_t w = current_size.width > 0 ? current_size.width : start_w;
    const int32_t h = current_size.height > 0 ? current_size.height : start_h;

    // The window's centre keeps its offset from the cursor, whatever the size. Windows picks the DPI of a
    // programmatically moved window by the monitor holding most of it; rescaling around a size-independent
    // centre cannot hand that majority back, so the window does not bounce between two DPIs.
    const int64_t left = current_cursor.x +
                         (static_cast<int64_t>(start_rect.left) + start_rect.right - 2LL * start_cursor.x - w) / 2;
    const int64_t top = current_cursor.y +
                        (static_cast<int64_t>(start_rect.top) + start_rect.bottom - 2LL * start_cursor.y - h) / 2;
    return Rect{.left = static_cast<int32_t>(left),
                .top = static_cast<int32_t>(top),
                .right = static_cast<int32_t>(left + w),
                .bottom = static_cast<int32_t>(top + h)};
}

Rect snap_to_edges(const Rect& rect, const Rect& frame_margins, const Rect& area, int32_t distance) {
    const int32_t visible_left = rect.left + frame_margins.left;
    const int32_t visible_top = rect.top + frame_margins.top;
    const int32_t visible_right = rect.right - frame_margins.right;
    const int32_t visible_bottom = rect.bottom - frame_margins.bottom;

    int32_t dx = 0;
    if (std::abs(visible_left - area.left) <= distance) {
        dx = area.left - visible_left;
    } else if (std::abs(visible_right - area.right) <= distance) {
        dx = area.right - visible_right;
    }

    int32_t dy = 0;
    if (std::abs(visible_top - area.top) <= distance) {
        dy = area.top - visible_top;
    } else if (std::abs(visible_bottom - area.bottom) <= distance) {
        dy = area.bottom - visible_bottom;
    }

    return Rect{
        .left = rect.left + dx,
        .top = rect.top + dy,
        .right = rect.right + dx,
        .bottom = rect.bottom + dy,
    };
}

Rect compute_resize_rect(const Rect& start_rect,
                         Corner corner,
                         Point start_cursor,
                         Point current_cursor,
                         Size min_size) {
    const int32_t dx = current_cursor.x - start_cursor.x;
    const int32_t dy = current_cursor.y - start_cursor.y;

    const int32_t min_w = std::max<int32_t>(1, min_size.width);
    const int32_t min_h = std::max<int32_t>(1, min_size.height);

    Rect result = start_rect;

    switch (corner) {
    case Corner::TopLeft:
        result.left = std::min(start_rect.left + dx, start_rect.right - min_w);
        result.top = std::min(start_rect.top + dy, start_rect.bottom - min_h);
        break;
    case Corner::TopRight:
        result.right = std::max(start_rect.right + dx, start_rect.left + min_w);
        result.top = std::min(start_rect.top + dy, start_rect.bottom - min_h);
        break;
    case Corner::BottomLeft:
        result.left = std::min(start_rect.left + dx, start_rect.right - min_w);
        result.bottom = std::max(start_rect.bottom + dy, start_rect.top + min_h);
        break;
    case Corner::BottomRight:
        result.right = std::max(start_rect.right + dx, start_rect.left + min_w);
        result.bottom = std::max(start_rect.bottom + dy, start_rect.top + min_h);
        break;
    }

    return result;
}

Rect compute_unmaximize_rect(const Rect& normal_rect,
                             const Rect& monitor_work_area,
                             Point cursor) {
    const int32_t width = std::max<int32_t>(1, normal_rect.width());
    const int32_t height = std::max<int32_t>(1, normal_rect.height());

    const int32_t mon_w = std::max<int32_t>(1, monitor_work_area.width());
    const double raw_ratio_x =
        static_cast<double>(cursor.x - monitor_work_area.left) / static_cast<double>(mon_w);
    const double ratio_x = std::clamp(raw_ratio_x, 0.0, 1.0);

    int32_t left = cursor.x - static_cast<int32_t>(ratio_x * static_cast<double>(width));
    int32_t top = cursor.y - std::min<int32_t>(height / 4, 24);

    if (monitor_work_area.is_valid()) {
        const int32_t max_left = std::max(monitor_work_area.left, monitor_work_area.right - width);
        const int32_t max_top = std::max(monitor_work_area.top, monitor_work_area.bottom - height);
        left = std::clamp(left, monitor_work_area.left, max_left);
        top = std::clamp(top, monitor_work_area.top, max_top);
    }

    return Rect{
        .left = left,
        .top = top,
        .right = left + width,
        .bottom = top + height,
    };
}

} // namespace wsk::core
