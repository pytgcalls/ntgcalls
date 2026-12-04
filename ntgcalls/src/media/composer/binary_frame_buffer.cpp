//
// Created by Lauren on 04/12/26.
//

#include <api/make_ref_counted.h>
#include <ntgcalls/media/composer/binary_frame_buffer.hpp>

namespace ntgcalls::media::composer {
    BinaryFrameBuffer::BinaryFrameBuffer(bytes::binary data, const int width, const int height): data_(std::move(data)), width_(width), height_(height) {}

    webrtc::scoped_refptr<BinaryFrameBuffer> BinaryFrameBuffer::create(bytes::binary data, const int width, const int height) {
        const auto chroma_size = static_cast<size_t>((width + 1) / 2) * ((height + 1) / 2);
        if (width <= 0 || height <= 0 || data.size() < static_cast<size_t>(width) * height + chroma_size * 2) {
            return nullptr;
        }
        return webrtc::make_ref_counted<BinaryFrameBuffer>(std::move(data), width, height);
    }

    int BinaryFrameBuffer::width() const {
        return width_;
    }

    int BinaryFrameBuffer::height() const {
        return height_;
    }

    const uint8_t* BinaryFrameBuffer::DataY() const {
        return data_.data();
    }

    const uint8_t* BinaryFrameBuffer::DataU() const {
        return DataY() + static_cast<size_t>(width_) * height_;
    }

    const uint8_t* BinaryFrameBuffer::DataV() const {
        return DataU() + static_cast<size_t>(StrideU()) * ChromaHeight();
    }

    int BinaryFrameBuffer::StrideY() const {
        return width_;
    }

    int BinaryFrameBuffer::StrideU() const {
        return (width_ + 1) / 2;
    }

    int BinaryFrameBuffer::StrideV() const {
        return StrideU();
    }
} // ntgcalls::media::composer
