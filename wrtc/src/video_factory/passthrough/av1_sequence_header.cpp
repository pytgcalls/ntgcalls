//
// Created by Lauren on 27/11/26.
//

#include <rtc_base/bitstream_reader.h>
#include <wrtc/video_factory/passthrough/av1_sequence_header.hpp>

namespace wrtc::video_factory {
    std::optional<std::pair<uint16_t, uint16_t>> Av1SequenceHeader::frame_size(const uint8_t* data, const size_t size) {
        size_t offset = 0;
        while (offset < size) {
            const uint8_t header = data[offset++];
            const uint8_t type = header >> 3 & 0x0F;
            if (header & 0x04) {
                ++offset;
            }
            size_t length = size - offset;
            if (header & 0x02) {
                length = 0;
                for (int shift = 0; offset < size && shift < 56; shift += 7) {
                    const uint8_t byte = data[offset++];
                    length |= static_cast<size_t>(byte & 0x7F) << shift;
                    if (!(byte & 0x80)) {
                        break;
                    }
                }
            }
            if (offset > size || length > size - offset) {
                return std::nullopt;
            }
            if (type == kSequenceHeaderObu) {
                return parse(data + offset, length);
            }
            offset += length;
        }
        return std::nullopt;
    }

    std::optional<std::pair<uint16_t, uint16_t>> Av1SequenceHeader::parse(const uint8_t* data, const size_t size) {
        webrtc::BitstreamReader reader(std::span(data, size));
        reader.ConsumeBits(3);
        reader.ConsumeBits(1);
        if (reader.Read<bool>()) {
            reader.ConsumeBits(5);
        } else {
            bool decoder_model_info_present = false;
            int buffer_delay_length = 0;
            if (reader.Read<bool>()) {
                reader.ConsumeBits(64);
                if (reader.Read<bool>()) {
                    int leading_zeros = 0;
                    while (reader.Ok() && !reader.Read<bool>() && leading_zeros < 32) {
                        ++leading_zeros;
                    }
                    reader.ConsumeBits(leading_zeros);
                }
                decoder_model_info_present = reader.Read<bool>();
                if (decoder_model_info_present) {
                    buffer_delay_length = static_cast<int>(reader.ReadBits(5)) + 1;
                    reader.ConsumeBits(32 + 5 + 5);
                }
            }
            const bool initial_display_delay_present = reader.Read<bool>();
            const int operating_points = static_cast<int>(reader.ReadBits(5)) + 1;
            for (int i = 0; i < operating_points && reader.Ok(); i++) {
                reader.ConsumeBits(12);
                if (reader.ReadBits(5) > 7) {
                    reader.ConsumeBits(1);
                }
                if (decoder_model_info_present && reader.Read<bool>()) {
                    reader.ConsumeBits(2 * buffer_delay_length + 1);
                }
                if (initial_display_delay_present && reader.Read<bool>()) {
                    reader.ConsumeBits(4);
                }
            }
        }
        const int width_bits = static_cast<int>(reader.ReadBits(4)) + 1;
        const int height_bits = static_cast<int>(reader.ReadBits(4)) + 1;
        const auto width = reader.ReadBits(width_bits) + 1;
        const auto height = reader.ReadBits(height_bits) + 1;
        if (!reader.Ok() || width > UINT16_MAX || height > UINT16_MAX) {
            return std::nullopt;
        }
        return std::pair{static_cast<uint16_t>(width), static_cast<uint16_t>(height)};
    }
} // wrtc::video_factory
