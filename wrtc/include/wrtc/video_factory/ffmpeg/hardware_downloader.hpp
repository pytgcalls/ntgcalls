//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <api/video/video_frame_buffer.h>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_scaler.hpp>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>

namespace ffmpeg {

    class HardwareFrame;

    class HardwareDownloader {
        static constexpr size_t kWorkers = 2;

        wrtc::models::HdrMapping mapping_;
        std::mutex scaler_mutex_;
        HardwareScaler scaler_;
        bool gpu_scaling_ = true;
        std::mutex mappers_mutex_;
        std::vector<std::unique_ptr<ToneMapper>> mappers_;
        std::atomic<int> width_ = 0;
        std::atomic<int> height_ = 0;
        std::mutex queue_mutex_;
        std::condition_variable condition_;
        std::deque<std::weak_ptr<HardwareFrame>> pending_;
        int pending_width_ = 0;
        int pending_height_ = 0;
        bool running_ = true;
        std::vector<std::thread> workers_;

        bool scale(const AVFrame* frame, int width, int height, AVFrame* output);

        std::unique_ptr<ToneMapper> acquire_mapper();

        void release_mapper(std::unique_ptr<ToneMapper> mapper);

        webrtc::scoped_refptr<webrtc::I420BufferInterface> map(const AVFrame* frame);

        void run();

    public:
        explicit HardwareDownloader(wrtc::models::HdrMapping mapping);

        HardwareDownloader(const HardwareDownloader&) = delete;

        HardwareDownloader& operator=(const HardwareDownloader&) = delete;

        ~HardwareDownloader();

        void prepare(const std::shared_ptr<HardwareFrame>& frame, int width, int height);

        webrtc::scoped_refptr<webrtc::I420BufferInterface> tone_map(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& source, const AVFrame* properties, int width, int height);

        std::unique_ptr<AVFrame, AVFrameDeleter> prescale(const AVFrame* frame, int width, int height);

        webrtc::scoped_refptr<webrtc::I420BufferInterface> download(const AVFrame* frame, const AVFrame* scaled, int width, int height);

        [[nodiscard]] bool converts_colors(const AVFrame* frame) const;

        [[nodiscard]] int width() const;

        [[nodiscard]] int height() const;
    };

} // ffmpeg
#endif
