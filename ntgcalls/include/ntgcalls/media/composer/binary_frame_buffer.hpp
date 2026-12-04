//
// Created by Lauren on 04/12/26.
//

#pragma once

#include <api/video/video_frame_buffer.h>
#include <wrtc/utils/binary.hpp>

namespace ntgcalls::media::composer {

    class BinaryFrameBuffer: public webrtc::I420BufferInterface {
        bytes::binary data_;
        int width_;
        int height_;

    public:
        BinaryFrameBuffer(bytes::binary data, int width, int height);

        static webrtc::scoped_refptr<BinaryFrameBuffer> create(bytes::binary data, int width, int height);

        [[nodiscard]] int width() const override;

        [[nodiscard]] int height() const override;

        [[nodiscard]] const uint8_t* DataY() const override;

        [[nodiscard]] const uint8_t* DataU() const override;

        [[nodiscard]] const uint8_t* DataV() const override;

        [[nodiscard]] int StrideY() const override;

        [[nodiscard]] int StrideU() const override;

        [[nodiscard]] int StrideV() const override;
    };

} // ntgcalls::media::composer
