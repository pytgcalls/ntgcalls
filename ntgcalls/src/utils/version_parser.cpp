//
// Created by Lauren on 13/10/24.
//

#include <sstream>
#include <vector>
#include <ntgcalls/utils/version_parser.hpp>

namespace ntgcalls::utils {
    VersionParser VersionParser::parse(const std::string& version) {
        try {
            std::vector<std::string> parts;
            std::istringstream stream(version);
            std::string part;
            while (std::getline(stream, part, '.')) {
                parts.push_back(part);
            }
            if (parts.size() != 3) {
                return {};
            }
            return {.major = std::stoi(parts[0]), .minor = std::stoi(parts[1]), .micro = std::stoi(parts[2])};
        } catch (const std::invalid_argument&) {
            return {};
        }
    }

    bool VersionParser::operator>=(const VersionParser& other) {
        return std::tie(major, minor, micro) >= std::tie(other.major, other.minor, other.micro);
    }

    bool VersionParser::operator<=(const VersionParser& other) {
        return std::tie(major, minor, micro) <= std::tie(other.major, other.minor, other.micro);
    }

    bool VersionParser::operator<(const VersionParser& other) {
        return std::tie(major, minor, micro) < std::tie(other.major, other.minor, other.micro);
    }

    bool VersionParser::operator>(const VersionParser& other) {
        return std::tie(major, minor, micro) > std::tie(other.major, other.minor, other.micro);
    }

    bool VersionParser::operator==(const VersionParser& other) {
        return std::tie(major, minor, micro) == std::tie(other.major, other.minor, other.micro);
    }

    std::string VersionParser::to_string() const {
        return std::to_string(major) + '.' + std::to_string(minor) + '.' + std::to_string(micro);
    }
} // ntgcalls::utils
