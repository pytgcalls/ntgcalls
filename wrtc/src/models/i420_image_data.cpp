//
// Created by Lauren on 13/08/23.
//

#include <cstring>
#include <wrtc/models/i420_image_data.hpp>

namespace wrtc::models {
    size_t I420ImageData::size_of_luminance_plane() const {
        return static_cast<size_t>(width_ * height_);
    }

    size_t I420ImageData::size_of_chroma_plane() const {
        return size_of_luminance_plane() / 4;
    }

    I420ImageData::I420ImageData(const uint16_t width, const uint16_t height, const bytes::byte* contents, const size_t size) {
        this->width_ = width;
        this->height_ = height;
        const size_t luminance_size = size_of_luminance_plane();
        const size_t chroma_size = size_of_chroma_plane();
        buffer_ = webrtc::I420Buffer::Create(width, height);
        if (contents && size == luminance_size + 2 * chroma_size) {
            std::memcpy(buffer_->MutableDataY(), contents, luminance_size);
            std::memcpy(buffer_->MutableDataU(), contents + luminance_size, chroma_size);
            std::memcpy(buffer_->MutableDataV(), contents + luminance_size + chroma_size, chroma_size);
        } else {
            std::memset(buffer_->MutableDataY(), 0, luminance_size);
            std::memset(buffer_->MutableDataU(), 0, chroma_size);
            std::memset(buffer_->MutableDataV(), 0, chroma_size);
        }
    }

    I420ImageData::~I420ImageData() = default;

    webrtc::scoped_refptr<webrtc::I420Buffer> I420ImageData::buffer() const {
        return buffer_;
    }
}
