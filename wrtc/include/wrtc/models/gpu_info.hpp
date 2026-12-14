//
// Created by Lauren on 07/12/26.
//

#pragma once

#include <string>
#include <vector>

namespace wrtc::models {
    struct GpuInfo {
        std::string id;
        std::string name;
        std::vector<std::string> decoders;
        std::vector<std::string> encoders;
        bool is_software = false;
    };
} // wrtc::models
