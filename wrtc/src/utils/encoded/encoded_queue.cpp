//
// Created by Lauren on 19/11/26.
//

#include <wrtc/utils/encoded/encoded_queue.hpp>

namespace wrtc::utils::encoded {
    void EncodedQueue::push(EncodedFrame frame, const size_t limit) {
        const std::lock_guard lock(mutex_);
        frames_.push_back(std::move(frame));
        while (limit && frames_.size() > limit) {
            frames_.pop_front();
        }
    }

    void EncodedQueue::push_front(EncodedFrame frame) {
        const std::lock_guard lock(mutex_);
        frames_.push_front(std::move(frame));
    }

    std::optional<EncodedFrame> EncodedQueue::pop(const int64_t min_arrival_ms) {
        const std::lock_guard lock(mutex_);
        while (!frames_.empty() && frames_.front().arrival_ms > 0 && frames_.front().arrival_ms < min_arrival_ms) {
            frames_.pop_front();
        }
        if (frames_.empty()) {
            return std::nullopt;
        }
        auto frame = std::move(frames_.front());
        frames_.pop_front();
        return frame;
    }

    void EncodedQueue::clear() {
        const std::lock_guard lock(mutex_);
        frames_.clear();
    }
} // wrtc::utils::encoded
