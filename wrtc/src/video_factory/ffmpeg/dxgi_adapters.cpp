//
// Created by Lauren on 07/12/26.
//

#ifdef IS_WINDOWS
#include <dxgi.h>
#include <wrl/client.h>
#include <wrtc/video_factory/ffmpeg/dxgi_adapters.hpp>

namespace ffmpeg {
    std::vector<std::optional<std::string>> DxgiAdapters::names() {
        std::vector<std::optional<std::string>> result;
        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            return result;
        }
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT index = 0; SUCCEEDED(factory->EnumAdapters1(index, &adapter)); index++) {
            DXGI_ADAPTER_DESC1 description = {};
            if (FAILED(adapter->GetDesc1(&description)) || description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                result.emplace_back(std::nullopt);
                continue;
            }
            const int size = WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, nullptr, 0, nullptr, nullptr);
            std::string name(size > 0 ? size - 1 : 0, '\0');
            WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, name.data(), size, nullptr, nullptr);
            result.emplace_back(std::move(name));
        }
        return result;
    }
} // ffmpeg
#endif
