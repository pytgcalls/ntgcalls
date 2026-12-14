//
// Created by Lauren on 14/12/26.
//

#include <algorithm>
#include <charconv>
#include <wrtc/models/resolution_limit.hpp>

namespace wrtc::models {
    bool ResolutionLimit::active() const {
        return width > 0 && height > 0;
    }

    double ResolutionLimit::factor(const int source_width, const int source_height) const {
        if (!active() || source_width <= 0 || source_height <= 0) {
            return 1.0;
        }
        return std::min({1.0, static_cast<double>(width) / source_width, static_cast<double>(height) / source_height});
    }

    void ResolutionLimit::apply(std::map<std::string, std::string>& parameters) const {
        if (active()) {
            parameters[kWidthParam] = std::to_string(width);
            parameters[kHeightParam] = std::to_string(height);
        }
    }

    int ResolutionLimit::parse(const std::map<std::string, std::string>& parameters, const std::string& key) {
        const auto it = parameters.find(key);
        if (it == parameters.end()) {
            return 0;
        }
        int value = 0;
        if (std::from_chars(it->second.data(), it->second.data() + it->second.size(), value).ec != std::errc()) {
            return 0;
        }
        return value;
    }

    ResolutionLimit ResolutionLimit::from(const std::map<std::string, std::string>& parameters) {
        return {.width = parse(parameters, kWidthParam), .height = parse(parameters, kHeightParam)};
    }
} // wrtc::models
