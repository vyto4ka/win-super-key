#pragma once

#include "core/geometry.hpp"

#include <windows.h>

#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace wsk::win32 {

class Worker {
public:
    Worker();
    ~Worker();

    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void schedule_rect(HWND hwnd, const core::Rect& rect);
    void schedule_cancel(HWND hwnd, const core::Rect& start_rect, bool was_maximized);
    void stop();

private:
    struct PendingMove {
        HWND hwnd = nullptr;
        core::Rect rect{};
    };

    struct PendingCancel {
        HWND hwnd = nullptr;
        core::Rect start_rect{};
        bool was_maximized = false;
    };

    void run();

    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_requested_ = false;
    std::optional<PendingMove> pending_move_;
    std::optional<PendingCancel> pending_cancel_;
    std::thread thread_;
};

} // namespace wsk::win32
