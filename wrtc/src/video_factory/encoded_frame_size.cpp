//
// Created by Lauren on 05/12/26.
//

#include <wrtc/video_factory/encoded_frame_size.hpp>
#include <wrtc/video_factory/passthrough/av1_sequence_header.hpp>

namespace wrtc::video_factory {
    void EncodedFrameSize::track(const webrtc::EncodedImage& image, uint16_t& width, uint16_t& height) {
        if (image._encodedWidth > 0 && image._encodedHeight > 0) {
            width = static_cast<uint16_t>(image._encodedWidth);
            height = static_cast<uint16_t>(image._encodedHeight);
            return;
        }
        if (image._frameType != webrtc::VideoFrameType::kVideoFrameKey) {
            return;
        }
        if (const auto size = Av1SequenceHeader::frame_size(image.data(), image.size())) {
            std::tie(width, height) = *size;
        }
    }
} // wrtc::video_factory
