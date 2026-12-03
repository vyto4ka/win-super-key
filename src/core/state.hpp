#pragma once

#include "core/config.hpp"
#include "core/geometry.hpp"

#include <cstdint>
#include <optional>

namespace wsk::core {

inline constexpr uint32_t kVkLWin = 0x5B;
inline constexpr uint32_t kVkRWin = 0x5C;
inline constexpr uint32_t kVkLMenu = 0xA4;
inline constexpr uint32_t kVkRMenu = 0xA5;
inline constexpr uint32_t kVkEscape = 0x1B;

enum class Mode {
    Idle,
    PendingDrag,
    PendingResize,
    Dragging,
    Resizing,
};

enum class MouseButton {
    Left,
    Right,
};

struct ActiveSession {
    uintptr_t window_id = 0;
    Point start_cursor{};
    Rect start_rect{};
    Corner corner = Corner::BottomRight;
    Size min_size{160, 100};
    int32_t threshold_px = 0;
    bool was_maximized = false;
};

struct KeyAction {
    bool swallow = false;
    bool cancel_operation = false;
};

struct MouseDownAction {
    bool try_start_drag = false;
    bool try_start_resize = false;
};

struct MouseMoveAction {
    bool activate_drag = false;
    bool activate_resize = false;
    std::optional<Rect> target_rect;
};

struct MouseUpAction {
    bool swallow = false;
    bool finished = false;
    bool replay_click = false;
};

class StateMachine {
public:
    [[nodiscard]] Mode mode() const { return mode_; }
    [[nodiscard]] const ActiveSession& session() const { return session_; }
    [[nodiscard]] bool is_active() const { return mode_ == Mode::Dragging || mode_ == Mode::Resizing; }
    [[nodiscard]] bool is_pending() const {
        return mode_ == Mode::PendingDrag || mode_ == Mode::PendingResize;
    }
    [[nodiscard]] bool is_tracking() const { return mode_ != Mode::Idle; }
    [[nodiscard]] bool is_modifier_pressed(Modifier mod) const;

    void sync_modifiers(bool lwin, bool rwin, bool lalt, bool ralt);

    KeyAction on_key(uint32_t vk, bool pressed);
    MouseDownAction on_mouse_down(MouseButton button, bool enabled, Modifier active_modifier) const;

    void start_pending(MouseButton button, uintptr_t window_id, Point cursor, int32_t threshold_px);

    // Возвращает true, если нужно подавить открытие меню «Пуск» через SendInput.
    bool start_drag(uintptr_t window_id,
                    Point cursor,
                    const Rect& start_rect,
                    bool was_maximized,
                    Modifier active_modifier);

    // Возвращает true, если нужно подавить открытие меню «Пуск» через SendInput.
    bool start_resize(uintptr_t window_id,
                      Point cursor,
                      const Rect& start_rect,
                      Corner corner,
                      Size min_size,
                      Modifier active_modifier);

    MouseMoveAction on_mouse_move(Point current_cursor) const;
    MouseUpAction on_mouse_up(MouseButton button);

    [[nodiscard]] std::optional<Rect> compute_target_rect(Point current_cursor) const;

    void reset_operation();
    void reset_all();

private:
    [[nodiscard]] bool uses_win_modifier(Modifier mod) const;

    Mode mode_ = Mode::Idle;
    ActiveSession session_{};

    bool lwin_down_ = false;
    bool rwin_down_ = false;
    bool lalt_down_ = false;
    bool ralt_down_ = false;
};

} // namespace wsk::core
