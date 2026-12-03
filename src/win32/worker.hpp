#pragma once

#include "core/geometry.hpp"

#include <windows.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>

namespace wsk::win32 {

class Worker {
public:
    Worker();
    ~Worker();

    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void schedule_begin(HWND hwnd, const std::optional<core::Rect>& unmaximize_to, bool raise);
    void schedule_rect(HWND hwnd, const core::Rect& rect);
    void schedule_drag(HWND hwnd,
                       const core::Rect& start_rect,
                       core::Point start_cursor,
                       core::Point cursor,
                       int32_t snap_distance);
    void schedule_cancel(HWND hwnd, const core::Rect& start_rect, bool was_maximized);
    void stop();

private:
    struct BeginJob {
        HWND hwnd = nullptr;
        std::optional<core::Rect> unmaximize_to;
        bool raise = false;
    };

    struct MoveJob {
        HWND hwnd = nullptr;
        core::Rect rect{};
    };

    // Dragging is computed here, not in the hook: it needs the window's current size and frame.
    struct DragJob {
        HWND hwnd = nullptr;
        core::Rect start_rect{};
        core::Point start_cursor{};
        core::Point cursor{};
        int32_t snap_distance = 0;
    };

    struct CancelJob {
        HWND hwnd = nullptr;
        core::Rect start_rect{};
        bool was_maximized = false;
    };

    using Job = std::variant<BeginJob, MoveJob, DragJob, CancelJob>;

    template <typename T>
    void push_collapsing(const T& job);

    void run();

    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_requested_ = false;
    // Jobs run in order; consecutive moves collapse into the latest one.
    std::deque<Job> jobs_;
    std::thread thread_;
};

} // namespace wsk::win32
