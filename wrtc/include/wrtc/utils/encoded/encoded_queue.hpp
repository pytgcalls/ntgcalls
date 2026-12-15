//
// Created by Lauren on 19/11/26.
//

#pragma once
#include <deque>
#include <mutex>
#include <optional>
#include <wrtc/utils/encoded/encoded_frame.hpp>

namespace wrtc::utils::encoded {
    class EncodedQueue {
        std::mutex mutex_;
        std::deque<EncodedFrame> frames_;

    public:
        void push(EncodedFrame frame, size_t limit = 0);

        void push_front(EncodedFrame frame);

        std::optional<EncodedFrame> pop(int64_t min_arrival_ms = 0);

        void clear();
    };
} // wrtc::utils::encoded
