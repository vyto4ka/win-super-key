#include "core/state.hpp"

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

KeyAction StateMachine::on_key(uint32_t vk, bool pressed) {
    switch (vk) {
    case kVkLWin:
        lwin_down_ = pressed;
        return {};
    case kVkRWin:
        rwin_down_ = pressed;
        return {};
    case kVkLMenu:
        lalt_down_ = pressed;
        return {};
    case kVkRMenu:
        ralt_down_ = pressed;
        return {};
    case kVkEscape:
        if (pressed && is_active()) {
            mode_ = Mode::Idle;
            return KeyAction{.swallow = true, .cancel_operation = true};
        }
        return {};
    default:
        return {};
    }
}

MouseDownAction StateMachine::on_mouse_down(MouseButton button,
                                            bool enabled,
                                            Modifier active_modifier) const {
    if (!enabled || is_active() || !is_modifier_pressed(active_modifier)) {
        return {};
    }

    if (button == MouseButton::Left) {
        return MouseDownAction{.try_start_drag = true, .try_start_resize = false};
    }
    return MouseDownAction{.try_start_drag = false, .try_start_resize = true};
}

bool StateMachine::start_drag(uintptr_t window_id,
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
        .was_maximized = was_maximized,
    };
    return uses_win_modifier(active_modifier);
}

bool StateMachine::start_resize(uintptr_t window_id,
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
        .was_maximized = false,
    };
    return uses_win_modifier(active_modifier);
}

MouseUpAction StateMachine::on_mouse_up(MouseButton button) {
    if (mode_ == Mode::Dragging && button == MouseButton::Left) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = true};
    }
    if (mode_ == Mode::Resizing && button == MouseButton::Right) {
        mode_ = Mode::Idle;
        return MouseUpAction{.swallow = true, .finished = true};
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
}

} // namespace wsk::core
