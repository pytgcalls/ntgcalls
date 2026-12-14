//
// Created by Lauren on 07/12/26.
//

#ifndef IS_ANDROID
#include <wrtc/video_factory/ffmpeg/cuda_devices.hpp>
#ifdef IS_WINDOWS
#include <windows.h>
#elif defined(IS_LINUX)
#include <dlfcn.h>
#endif

namespace ffmpeg {
    void* CudaDevices::library() {
#ifdef IS_WINDOWS
        return LoadLibraryA("nvcuda.dll");
#elif defined(IS_LINUX)
        return dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
#else
        return nullptr;
#endif
    }

    void* CudaDevices::symbol(void* library, const char* name) {
#ifdef IS_WINDOWS
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
#elif defined(IS_LINUX)
        return dlsym(library, name);
#else
        return nullptr;
#endif
    }

    std::vector<std::string> CudaDevices::names() {
        std::vector<std::string> result;
        void* cuda = library();
        if (!cuda) {
            return result;
        }
        const auto init = reinterpret_cast<int (*)(unsigned int)>(symbol(cuda, "cuInit"));
        const auto count = reinterpret_cast<int (*)(int*)>(symbol(cuda, "cuDeviceGetCount"));
        const auto get = reinterpret_cast<int (*)(int*, int)>(symbol(cuda, "cuDeviceGet"));
        const auto name = reinterpret_cast<int (*)(char*, int, int)>(symbol(cuda, "cuDeviceGetName"));
        int devices = 0;
        if (!init || !count || !get || !name || init(0) != 0 || count(&devices) != 0) {
            return result;
        }
        for (int index = 0; index < devices; index++) {
            int device = 0;
            char buffer[kMaxNameLength] = {};
            if (get(&device, index) != 0 || name(buffer, kMaxNameLength, device) != 0) {
                result.emplace_back("CUDA " + std::to_string(index));
                continue;
            }
            result.emplace_back(buffer);
        }
        return result;
    }
} // ffmpeg
#endif
