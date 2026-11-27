//
// Created by Lauren on 27/11/26.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace wrtc::video_factory {

    class Av1SequenceHeader {
        static constexpr uint8_t kSequenceHeaderObu = 1;

        static std::optional<std::pair<uint16_t, uint16_t>> parse(const uint8_t* data, size_t size);

    public:
        static std::optional<std::pair<uint16_t, uint16_t>> frame_size(const uint8_t* data, size_t size);
    };

} // wrtc::video_factory
