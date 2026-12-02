//
// Created by Lauren on 07/10/24.
//

#include <wrtc/models/audio_frame.hpp>

namespace wrtc::models {
    AudioFrame::AudioFrame(const uint32_t ssrc): ssrc(ssrc) {}

    void AudioFrame::own_data() {
        if (!data || size == 0) {
            return;
        }
        const auto* bytes = reinterpret_cast<const uint8_t*>(data);
        storage_.assign(bytes, bytes + size);
        data = reinterpret_cast<const int16_t*>(storage_.data());
    }
} // wrtc::models
