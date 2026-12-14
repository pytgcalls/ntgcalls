//
// Created by Lauren on 07/12/26.
//

#ifndef IS_ANDROID
#include <algorithm>
#include <api/video_codecs/video_codec.h>
#include <wrtc/video_factory/ffmpeg/av_decoder.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/cuda_devices.hpp>
#include <wrtc/video_factory/ffmpeg/dxgi_adapters.hpp>
#include <wrtc/video_factory/ffmpeg/gpu_catalog.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_encoder.hpp>
#include <wrtc/video_factory/software_device.hpp>
#include <wrtc/video_factory/video_factory_config.hpp>
#ifdef IS_LINUX
#include <va/va.h>
extern "C" {
#include <libavutil/hwcontext_vaapi.h>
}
#endif
#ifdef IS_MACOS
#include <VideoToolbox/VideoToolbox.h>
#endif

namespace ffmpeg {
    std::unique_ptr<AVBufferRef, AVBufferDeleter> GpuCatalog::device(const HardwareAdapter& adapter) {
        AVBufferRef* device = nullptr;
        if (HardwareDevice::create(&device, adapter.type, adapter) < 0) {
            return nullptr;
        }
        return std::unique_ptr<AVBufferRef, AVBufferDeleter>(device);
    }

    std::optional<std::string> GpuCatalog::vaapi_name(const HardwareAdapter& adapter) {
#ifdef IS_LINUX
        const auto created = device(adapter);
        if (!created) {
            return std::nullopt;
        }
        const auto* context = static_cast<const AVVAAPIDeviceContext*>(reinterpret_cast<const AVHWDeviceContext*>(created->data)->hwctx);
        const char* vendor = vaQueryVendorString(context->display);
        if (!vendor) {
            return std::nullopt;
        }
        std::string name = vendor;
        if (const size_t start = name.find(" for "); start != std::string::npos) {
            name = name.substr(start + 5);
        }
        if (const size_t end = name.find(" ("); end != std::string::npos) {
            name.resize(end);
        }
        return name;
#else
        return std::nullopt;
#endif
    }

    bool GpuCatalog::vaapi_decodes(const HardwareAdapter& adapter, const webrtc::VideoCodecType codec_type) {
#ifdef IS_LINUX
        std::vector<VAProfile> wanted;
        switch (codec_type) {
        case webrtc::kVideoCodecH264:
            wanted = {VAProfileH264ConstrainedBaseline, VAProfileH264Main, VAProfileH264High};
            break;
        case webrtc::kVideoCodecH265:
            wanted = {VAProfileHEVCMain};
            break;
        case webrtc::kVideoCodecVP8:
            wanted = {VAProfileVP8Version0_3};
            break;
        case webrtc::kVideoCodecVP9:
            wanted = {VAProfileVP9Profile0};
            break;
        case webrtc::kVideoCodecAV1:
            wanted = {VAProfileAV1Profile0};
            break;
        default:
            return false;
        }
        const auto created = device(adapter);
        if (!created) {
            return false;
        }
        const VADisplay display = static_cast<const AVVAAPIDeviceContext*>(reinterpret_cast<const AVHWDeviceContext*>(created->data)->hwctx)->display;
        std::vector<VAProfile> profiles(vaMaxNumProfiles(display));
        int profile_count = 0;
        if (vaQueryConfigProfiles(display, profiles.data(), &profile_count) != VA_STATUS_SUCCESS) {
            return false;
        }
        profiles.resize(profile_count);
        std::vector<VAEntrypoint> entrypoints(vaMaxNumEntrypoints(display));
        for (const VAProfile profile : wanted) {
            int entrypoint_count = 0;
            if (std::ranges::find(profiles, profile) == profiles.end() || vaQueryConfigEntrypoints(display, profile, entrypoints.data(), &entrypoint_count) != VA_STATUS_SUCCESS) {
                continue;
            }
            if (std::ranges::find(entrypoints.begin(), entrypoints.begin() + entrypoint_count, VAEntrypointVLD) != entrypoints.begin() + entrypoint_count) {
                return true;
            }
        }
        return false;
#else
        return true;
#endif
    }

    bool GpuCatalog::videotoolbox_decodes(const webrtc::VideoCodecType codec_type) {
#ifdef IS_MACOS
        switch (codec_type) {
        case webrtc::kVideoCodecH264:
            return VTIsHardwareDecodeSupported(kCMVideoCodecType_H264);
        case webrtc::kVideoCodecH265:
            return VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC);
        case webrtc::kVideoCodecVP9:
            return VTIsHardwareDecodeSupported(kCMVideoCodecType_VP9);
        case webrtc::kVideoCodecAV1:
            return VTIsHardwareDecodeSupported(kCMVideoCodecType_AV1);
        default:
            return false;
        }
#else
        return true;
#endif
    }

    bool GpuCatalog::decodes(const HardwareAdapter& adapter, const webrtc::VideoCodecType codec_type) {
        if (!AvDecoder::supports(codec_id(codec_type), adapter)) {
            return false;
        }
        switch (adapter.type) {
        case AV_HWDEVICE_TYPE_VAAPI:
            return vaapi_decodes(adapter, codec_type);
        case AV_HWDEVICE_TYPE_VIDEOTOOLBOX:
            return videotoolbox_decodes(codec_type);
        default:
            return true;
        }
    }

    template <typename Config>
    std::vector<webrtc::SdpVideoFormat> GpuCatalog::formats(const std::vector<Config>& configs) {
        std::vector<webrtc::SdpVideoFormat> result;
        for (const auto& config : configs) {
            const auto supported = config.get_supported_formats();
            result.insert(result.end(), supported.begin(), supported.end());
        }
        return result;
    }

    wrtc::models::GpuInfo GpuCatalog::software() {
        std::vector<wrtc::video_factory::VideoDecoderConfig> decoders;
        std::vector<wrtc::video_factory::VideoEncoderConfig> encoders;
        wrtc::video_factory::VideoFactoryConfig::add_software_decoders(decoders);
        wrtc::video_factory::VideoFactoryConfig::add_software_encoders(encoders);
        return wrtc::video_factory::SoftwareDevice::info(formats(decoders), formats(encoders));
    }

    std::optional<std::string> GpuCatalog::name(const HardwareAdapter& adapter) {
        switch (adapter.type) {
        case AV_HWDEVICE_TYPE_CUDA: {
            const auto names = CudaDevices::names();
            return static_cast<size_t>(adapter.index) < names.size() ? std::optional(names[adapter.index]) : std::nullopt;
        }
#ifdef IS_WINDOWS
        case AV_HWDEVICE_TYPE_D3D11VA:
        case AV_HWDEVICE_TYPE_D3D12VA:
        case AV_HWDEVICE_TYPE_AMF: {
            const auto names = DxgiAdapters::names();
            return static_cast<size_t>(adapter.index) < names.size() ? names[adapter.index] : std::nullopt;
        }
#endif
        case AV_HWDEVICE_TYPE_VAAPI:
            return vaapi_name(adapter);
        case AV_HWDEVICE_TYPE_VIDEOTOOLBOX:
            return wrtc::video_factory::SoftwareDevice::name();
        default:
            return std::nullopt;
        }
    }

    std::vector<wrtc::models::GpuInfo> GpuCatalog::list() {
        av_log_set_level(AV_LOG_QUIET);
        std::vector<wrtc::models::GpuInfo> result;
        for (const auto& adapter : HardwareDevice::adapters()) {
            wrtc::models::GpuInfo info{.id = adapter.id(), .name = name(adapter).value_or(av_hwdevice_get_type_name(adapter.type))};
            for (const auto codec_type : wrtc::video_factory::SoftwareDevice::kCodecs) {
                if (decodes(adapter, codec_type)) {
                    info.decoders.emplace_back(webrtc::CodecTypeToPayloadString(codec_type));
                }
                if (HardwareEncoder::find(codec_id(codec_type), adapter)) {
                    info.encoders.emplace_back(webrtc::CodecTypeToPayloadString(codec_type));
                }
            }
            result.push_back(std::move(info));
        }
        HardwareDevice::collect();
        result.push_back(software());
        return result;
    }
} // ffmpeg
#endif
