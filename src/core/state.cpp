#include "core/state.hpp"

#include <algorithm>
#include <cstdlib>

namespace wsk::core {

bool StateMachine::is_modifier_pressed(Modifier mod) const {
    switch (mod) {
    case Modifier::Win:
        return lwin_down_ || rwin_down_;
    case Modifier::LeftWin:
        return lwin_down_;
    case Modifier::RightWin:
        return rwin_down_;
    case Modifier::Alt:
        return lalt_down_ || ralt_down_;
    case Modifier::LeftAlt:
        return lalt_down_;
    }
    return false;
}

bool StateMachine::uses_win_modifier(Modifier mod) const {
    return mod == Modifier::Win || mod == Modifier::LeftWin || mod == Modifier::RightWin;
}

void StateMachine::sync_modifiers(bool lwin, bool rwin, bool lalt, bool ralt) {
    lwin_down_ = lwin;
    rwin_down_ = rwin;
    lalt_down_ = lalt;
    ralt_down_ = ralt;
    if (!lwin_down_ && !rwin_down_) {
        win_consumed_ = false;
    }
}

KeyAction StateMachine::on_key(uint32_t vk, bool pressed) {
    switch (vk) {
    case kVkLWin:
    case kVkRWin: {
        bool& key_flag = (vk == kVkLWin) ? lwin_down_ : rwin_down_;
        if (pressed) {
            const bool is_repeat = key_flag;
            key_flag = true;
            if (is_repeat && win_consumed_) {
                return KeyAction{.swallow = true, .cancel_operation = false, .mask_and_release_vk = 0};
            }
            return {};
        }

        key_flag = false;
        if (win_consumed_ && !lwin_down_ && !rwin_down_) {
            win_consumed_ = false;
            return KeyAction{.swallow = true, .cancel_operation = false, .mask_and_release_vk = vk};
        }
        return {};
    }
    case kVkLMenu:
        lalt_down_ = pressed;
        return {};
    case kVkRMenu:
        ralt_down_ = pressed;
        return {};
    case kVkEscape:
        if (pressed && is_active()) {
            mode_ = Mode::Idle;
            return KeyAction{.swallow = true, .cancel_operation = true, .mask_and_release_vk = 0};
        }
        if (pressed && is_pending()) {
            mode_ = Mode::Idle;
            return KeyAction{.swallow = true, .cancel_operation = false, .mask_and_release_vk = 0};
        }
        return {};
    default:
        return {};
    }
}

MouseDownAction StateMachine::on_mouse_down(MouseButton button,
                                            bool enabled,
                                            Modifier active_modifier) const {
    if (!enabled || is_tracking() || !is_modifier_pressed(active_modifier)) {
        return {};
    }

    if (button == MouseButton::Left) {
        return MouseDownAction{.try_start_drag = true, .try_start_resize = false};
    }
    return MouseDownAction{.try_start_drag = false, .try_start_resize = true};
}

void StateMachine::start_pending(MouseButton button,
                                 uintptr_t window_id,
                                 Point cursor,
                                 int32_t threshold_px) {
    mode_ = (button == MouseButton::Left) ? Mode::PendingDrag : Mode::PendingResize;
    session_ = ActiveSession{
        .window_id = window_id,
        .start_cursor = cursor,
        .start_rect = {},
        .corner = Corner::BottomRight,
        .min_size = Size{160, 100},
        .threshold_px = std::max<int32_t>(1, threshold_px),
        .was_maximized = false,
    };
}

void StateMachine::start_drag(uintptr_t window_id,
                              Point cursor,
                              const Rect& start_rect,
                              bool was_maximized,
                              Modifier active_modifier) {
    mode_ = Mode::Dragging;
    session_ = ActiveSession{
        .window_id = window_id,
        .start_cursor = cursor,
        .start_rect = start_rect,
        .corner = Corner::BottomRight,
        .min_size = Size{160, 100},
        .threshold_px = 0,
        .was_maximized = was_maximized,
    };
    if (uses_win_modifier(active_modifier)) {
        win_consumed_ = true;
    }
}

void StateMachine::start_resize(uintptr_t window_id,
                                Point cursor,
                                const Rect& start_rect,
                                Corner corner,
                                Size min_size,
                                Modifier active_modifier) {
    mode_ = Mode::Resizing;
    session_ = ActiveSession{
        .window_id = window_id,
        .start_cursor = cursor,
        .start_rect = start_rect,
        .corner = corner,
        .min_size = min_size,
        .threshold_px = 0,
        .was_maximized = false,
    };
    if (uses_win_modifier(active_modifier)) {
        win_consumed_ = true;
    }
}

MouseMoveAction StateMachine::on_mouse_move(Point current_cursor) const {
    if (mode_ == Mode::PendingDrag || mode_ == Mode::PendingResize) {
        const int32_t dx = std::abs(current_cursor.x - session_.start_cursor.x);
        const int32_t dy = std::abs(current_cursor.y - session_.start_cursor.y);
        if (std::max(dx, dy) >= session_.threshold_px) {
            return MouseMoveAction{
                .activate_drag = (mode_ == Mode::PendingDrag),
                .activate_resize = (mode_ == Mode::PendingResize),
                .target_rect = std::nullopt,
            };
        }
        return {};
    }

    if (is_active()) {
        return MouseMoveAction{
            .activate_drag = false,
            .activate_resize = false,
            .target_rect = compute_target_rect(current_cursor),
        };
    }

    return {};
}

MouseUpAction StateMachine::on_mouse_up(MouseButton button) {
    if (mode_ == Mode::PendingDrag && button == MouseButton::Left) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = false, .replay_click = true};
    }
    if (mode_ == Mode::PendingResize && button == MouseButton::Right) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = false, .replay_click = true};
    }
    if (mode_ == Mode::Dragging && button == MouseButton::Left) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = true, .replay_click = false};
    }
    if (mode_ == Mode::Resizing && button == MouseButton::Right) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = true, .replay_click = false};
    }
    return {};
}

std::optional<Rect> StateMachine::compute_target_rect(Point current_cursor) const {
    if (mode_ == Mode::Dragging) {
        return compute_drag_rect(session_.start_rect, session_.start_cursor, current_cursor);
    }
    if (mode_ == Mode::Resizing) {
        return compute_resize_rect(session_.start_rect,
                                   session_.corner,
                                   session_.start_cursor,
                                   current_cursor,
                                   session_.min_size);
    }
    return std::nullopt;
}

void StateMachine::reset_operation() {
    mode_ = Mode::Idle;
    session_ = {};
}

void StateMachine::reset_all() {
    reset_operation();
    lwin_down_ = false;
    rwin_down_ = false;
    lalt_down_ = false;
    ralt_down_ = false;
    win_consumed_ = false;
}

} // namespace wsk::core
