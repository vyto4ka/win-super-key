#include "win32/worker.hpp"
#include "win32/window.hpp"

namespace wsk::win32 {

Worker::Worker() : thread_(&Worker::run, this) {}

Worker::~Worker() {
    stop();
}

void Worker::schedule_rect(HWND hwnd, const core::Rect& rect) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_move_ = PendingMove{.hwnd = hwnd, .rect = rect};
    }
    cv_.notify_one();
}

void Worker::schedule_cancel(HWND hwnd, const core::Rect& start_rect, bool was_maximized) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_move_.reset();
        pending_cancel_ = PendingCancel{
            .hwnd = hwnd,
            .start_rect = start_rect,
            .was_maximized = was_maximized,
        };
    }
    cv_.notify_one();
}

void Worker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_requested_) {
            return;
        }
        stop_requested_ = true;
    }
    cv_.notify_one();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void Worker::run() {
    for (;;) {
        std::optional<PendingCancel> cancel_job;
        std::optional<PendingMove> move_job;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [&] {
                return stop_requested_ || pending_cancel_.has_value() || pending_move_.has_value();
            });

            if (stop_requested_) {
                return;
            }

            if (pending_cancel_.has_value()) {
                cancel_job = pending_cancel_;
                pending_cancel_.reset();
                pending_move_.reset();
            } else if (pending_move_.has_value()) {
                move_job = pending_move_;
                pending_move_.reset();
            }
        }

        if (cancel_job.has_value()) {
            restore_window_after_cancel(
                cancel_job->hwnd, cancel_job->start_rect, cancel_job->was_maximized);
        } else if (move_job.has_value()) {
            apply_window_rect(move_job->hwnd, move_job->rect);
        }
    }
}

} // namespace wsk::win32
