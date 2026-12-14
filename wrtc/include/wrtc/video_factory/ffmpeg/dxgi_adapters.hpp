//
// Created by Lauren on 07/12/26.
//

#pragma once

#ifdef IS_WINDOWS
#include <optional>
#include <string>
#include <vector>

namespace ffmpeg {

    class DxgiAdapters {
    public:
        static std::vector<std::optional<std::string>> names();
    };

} // ffmpeg
#endif
