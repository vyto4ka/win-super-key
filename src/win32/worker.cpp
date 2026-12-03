#include "win32/worker.hpp"
#include "win32/window.hpp"

namespace wsk::win32 {

Worker::Worker() : thread_(&Worker::run, this) {}

Worker::~Worker() {
    stop();
}

void Worker::schedule_begin(HWND hwnd, const std::optional<core::Rect>& unmaximize_to, bool raise) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs_.push_back(BeginJob{.hwnd = hwnd, .unmaximize_to = unmaximize_to, .raise = raise});
    }
    cv_.notify_one();
}

void Worker::schedule_rect(HWND hwnd, const core::Rect& rect) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const MoveJob job{.hwnd = hwnd, .rect = rect};
        if (!jobs_.empty() && std::holds_alternative<MoveJob>(jobs_.back())) {
            jobs_.back() = job;
        } else {
            jobs_.push_back(job);
        }
    }
    cv_.notify_one();
}

void Worker::schedule_cancel(HWND hwnd, const core::Rect& start_rect, bool was_maximized) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Moves still queued would be undone by the cancel anyway.
        while (!jobs_.empty() && std::holds_alternative<MoveJob>(jobs_.back())) {
            jobs_.pop_back();
        }
        jobs_.push_back(CancelJob{
            .hwnd = hwnd,
            .start_rect = start_rect,
            .was_maximized = was_maximized,
        });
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
    // What the last unmaximized window looked like before we grabbed it, for an exact Esc.
    HWND unmaximized_hwnd = nullptr;
    std::optional<WINDOWPLACEMENT> unmaximized_from;

    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [&] { return stop_requested_ || !jobs_.empty(); });
            if (stop_requested_) {
                return;
            }
            job = jobs_.front();
            jobs_.pop_front();
        }

        if (const auto* begin = std::get_if<BeginJob>(&job)) {
            unmaximized_hwnd = begin->hwnd;
            unmaximized_from = begin_window_operation(begin->hwnd, begin->unmaximize_to, begin->raise);
        } else if (const auto* move = std::get_if<MoveJob>(&job)) {
            apply_window_rect(move->hwnd, move->rect);
        } else if (const auto* cancel = std::get_if<CancelJob>(&job)) {
            const bool have_placement = cancel->was_maximized && cancel->hwnd == unmaximized_hwnd;
            restore_window_after_cancel(cancel->hwnd,
                                        cancel->start_rect,
                                        cancel->was_maximized,
                                        have_placement ? unmaximized_from : std::nullopt);
        }
    }
}

} // namespace wsk::win32
