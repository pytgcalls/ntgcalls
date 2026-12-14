//
// Created by Lauren on 07/10/24.
//

#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wrtc::models {

    class AudioFrame {
    public:
        uint32_t ssrc;
        const int16_t* data = nullptr;
        size_t size = 0;
        int sample_rate = 0;
        size_t channels = 0;
        int64_t absolute_capture_timestamp_ms = 0;
        bool encoded = false;

        explicit AudioFrame(uint32_t ssrc);

        void own_data();

    private:
        std::vector<uint8_t> storage_;
    };

} // wrtc::models
