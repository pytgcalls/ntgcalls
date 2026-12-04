//
// Created by Lauren on 20/11/26.
//

#include <algorithm>
#include <cmath>
#include <ranges>
#include <libyuv/convert.h>
#include <libyuv/planar_functions.h>
#include <libyuv/scale.h>
#include <ntgcalls/media/composer/video_composer.hpp>
#include <rtc_base/logging.h>

namespace ntgcalls::media::composer {
    VideoComposer::VideoComposer(const uint16_t width, const uint16_t height): width_(width & ~1), height_(height & ~1) {}

    size_t VideoComposer::frame_size() const {
        return static_cast<size_t>(width_) * height_ * 3 / 2;
    }

    void VideoComposer::update(const int64_t ssrc, const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& frame, const webrtc::VideoRotation rotation) {
        if (!frame || frame->width() <= 0 || frame->height() <= 0) {
            return;
        }
        const bool transposed = rotation == webrtc::kVideoRotation_90 || rotation == webrtc::kVideoRotation_270;
        const auto width = static_cast<uint16_t>(frame->width());
        const auto height = static_cast<uint16_t>(frame->height());
        const std::lock_guard lock(mutex_);
        const auto now = Clock::now();
        auto& tile = tiles_[ssrc];
        const bool appeared = !tile.placed || tile.leaving;
        if (!tile.placed) {
            RTC_LOG(LS_INFO) << "Composing video " << ssrc << " " << width << "x" << height << " rotation " << static_cast<int>(rotation);
        }
        tile.frame = frame;
        tile.rotation = rotation;
        tile.width = transposed ? height : width;
        tile.height = transposed ? width : height;
        tile.last_seen = now;
        tile.removed_at = std::nullopt;
        tile.leaving = false;
        if (appeared) {
            relayout(now);
        }
    }

    void VideoComposer::remove(const int64_t ssrc) {
        const std::lock_guard lock(mutex_);
        if (const auto it = tiles_.find(ssrc); it != tiles_.end() && !it->second.leaving) {
            it->second.removed_at = Clock::now();
        }
    }

    bytes::unique_binary VideoComposer::compose() {
        const auto buffer = compose_buffer();
        const auto luma_size = static_cast<size_t>(width_) * height_;
        auto output = bytes::make_unique_binary(frame_size());
        libyuv::I420Copy(
            buffer->DataY(), buffer->StrideY(),
            buffer->DataU(), buffer->StrideU(),
            buffer->DataV(), buffer->StrideV(),
            output.get(), width_,
            output.get() + luma_size, width_ / 2,
            output.get() + luma_size + luma_size / 4, width_ / 2,
            width_, height_
        );
        return output;
    }

    webrtc::scoped_refptr<webrtc::I420Buffer> VideoComposer::compose_buffer() {
        auto buffer = webrtc::I420Buffer::Create(width_, height_);
        render(*buffer);
        return buffer;
    }

    void VideoComposer::render(webrtc::I420Buffer& output) {
        libyuv::I420Rect(output.MutableDataY(), output.StrideY(), output.MutableDataU(), output.StrideU(), output.MutableDataV(), output.StrideV(), 0, 0, width_, height_, 0, 128, 128);
        for (const auto& [tile, area] : snapshot()) {
            draw(output, tile, area);
        }
    }

    std::vector<std::pair<VideoComposer::Tile, VideoComposer::Rect>> VideoComposer::snapshot() {
        const std::lock_guard lock(mutex_);
        const auto now = Clock::now();
        if (expire(now)) {
            relayout(now);
        }
        std::vector<std::pair<Tile, Rect>> tiles;
        tiles.reserve(tiles_.size());
        for (const bool leaving : {true, false}) {
            for (const auto& tile : tiles_ | std::views::values) {
                if (tile.leaving == leaving && tile.frame) {
                    tiles.emplace_back(tile, current(tile, now));
                }
            }
        }
        return tiles;
    }

    bool VideoComposer::expire(const Clock::time_point now) {
        bool changed = false;
        for (auto it = tiles_.begin(); it != tiles_.end();) {
            auto& tile = it->second;
            if (tile.leaving && now - tile.start >= kAnimationTime) {
                it = tiles_.erase(it);
                continue;
            }
            if (!tile.leaving && tile.removed_at && now - *tile.removed_at >= kRemovalGrace) {
                tile.leaving = true;
                changed = true;
            }
            ++it;
        }
        return changed;
    }

    void VideoComposer::relayout(const Clock::time_point now) {
        size_t count = 0;
        for (const auto& tile : tiles_ | std::views::values) {
            count += tile.leaving ? 0 : 1;
        }
        size_t index = 0;
        for (auto& tile : tiles_ | std::views::values) {
            const auto position = current(tile, now);
            if (tile.leaving) {
                tile.from = position;
                tile.to = collapsed(position);
            } else {
                const auto target = cell(index++, count);
                tile.from = tile.placed ? position : collapsed(target);
                tile.to = target;
                tile.placed = true;
            }
            tile.start = now;
        }
    }

    VideoComposer::Rect VideoComposer::cell(const size_t index, const size_t count) const {
        const auto columns = static_cast<size_t>(std::ceil(std::sqrt(static_cast<double>(count))));
        const auto rows = (count + columns - 1) / columns;
        const double cell_width = static_cast<double>(width_) / static_cast<double>(columns);
        const double cell_height = static_cast<double>(height_) / static_cast<double>(rows);
        const auto row = index / columns;
        const auto column = index % columns;
        const auto in_row = row == rows - 1 ? count - row * columns : columns;
        const double offset = static_cast<double>(columns - in_row) * cell_width / 2;
        return {.x = offset + static_cast<double>(column) * cell_width, .y = static_cast<double>(row) * cell_height, .width = cell_width, .height = cell_height};
    }

    VideoComposer::Rect VideoComposer::current(const Tile& tile, const Clock::time_point now) {
        const auto elapsed = std::chrono::duration<double>(now - tile.start).count();
        const auto progress = ease(std::clamp(elapsed / std::chrono::duration<double>(kAnimationTime).count(), 0.0, 1.0));
        return {
            .x = tile.from.x + (tile.to.x - tile.from.x) * progress,
            .y = tile.from.y + (tile.to.y - tile.from.y) * progress,
            .width = tile.from.width + (tile.to.width - tile.from.width) * progress,
            .height = tile.from.height + (tile.to.height - tile.from.height) * progress,
        };
    }

    VideoComposer::Rect VideoComposer::collapsed(const Rect& rect) {
        return {.x = rect.x + rect.width / 2, .y = rect.y + rect.height / 2, .width = 0, .height = 0};
    }

    double VideoComposer::ease(const double progress) {
        return progress < 0.5 ? 4 * progress * progress * progress : 1 - std::pow(-2 * progress + 2, 3) / 2;
    }

    int VideoComposer::even(const double value) {
        return static_cast<int>(std::lround(value / 2)) * 2;
    }

    const VideoComposer::Rect& VideoComposer::largest(const Tile& tile) {
        return tile.to.width * tile.to.height >= tile.from.width * tile.from.height ? tile.to : tile.from;
    }

    std::pair<int, int> VideoComposer::fit(const Tile& tile, const Rect& area) const {
        const double scale = std::min(area.width / tile.width, area.height / tile.height);
        return {std::min(even(tile.width * scale), static_cast<int>(width_)), std::min(even(tile.height * scale), static_cast<int>(height_))};
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> VideoComposer::prepare(const Tile& tile, const int width, const int height) {
        const bool transposed = tile.rotation == webrtc::kVideoRotation_90 || tile.rotation == webrtc::kVideoRotation_270;
        const int source_width = transposed ? height : width;
        const int source_height = transposed ? width : height;
        auto scaled = tile.frame->width() == source_width && tile.frame->height() == source_height ? tile.frame->ToI420() : tile.frame->Scale(source_width, source_height)->ToI420();
        if (!scaled || tile.rotation == webrtc::kVideoRotation_0) {
            return scaled;
        }
        return webrtc::I420Buffer::Rotate(*scaled, tile.rotation);
    }

    void VideoComposer::draw(webrtc::I420Buffer& output, const Tile& tile, const Rect& area) const {
        const auto [fitted_width, fitted_height] = fit(tile, area);
        const int x = std::clamp(even(area.x + (area.width - fitted_width) / 2), 0, static_cast<int>(width_));
        const int y = std::clamp(even(area.y + (area.height - fitted_height) / 2), 0, static_cast<int>(height_));
        const int width = std::min(fitted_width, static_cast<int>(width_) - x);
        const int height = std::min(fitted_height, static_cast<int>(height_) - y);
        if (width < 2 || height < 2) {
            return;
        }
        const auto [target_width, target_height] = fit(tile, largest(tile));
        const auto source = prepare(tile, std::max(target_width, 2), std::max(target_height, 2));
        if (!source) {
            return;
        }
        libyuv::I420Scale(
            source->DataY(), source->StrideY(),
            source->DataU(), source->StrideU(),
            source->DataV(), source->StrideV(),
            source->width(), source->height(),
            output.MutableDataY() + static_cast<size_t>(y) * output.StrideY() + x, output.StrideY(),
            output.MutableDataU() + static_cast<size_t>(y / 2) * output.StrideU() + x / 2, output.StrideU(),
            output.MutableDataV() + static_cast<size_t>(y / 2) * output.StrideV() + x / 2, output.StrideV(),
            width, height,
            libyuv::kFilterBox
        );
    }
} // ntgcalls::media::composer
