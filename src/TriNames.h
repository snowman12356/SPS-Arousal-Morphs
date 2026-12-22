#pragma once

// Reads the slider names out of a BodySlide .tri file, per mesh shape. Layout
// as RaceMenu reads it (BodyMorphInterface.cpp, MorphCache::CacheFile): only
// the position section, which comes first. Standard library only, so
// tools/tri-test can check it against real files.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace SPSArousalMorphs::Tri {

using ShapeSliders = std::map<std::string, std::vector<std::string>>;

inline bool ParseNames(std::string_view data, ShapeSliders& shapes)
{
    std::size_t at = 0;
    const auto read = [&data, &at](auto& value) {
        if (data.size() - at < sizeof(value)) {
            return false;
        }
        std::memcpy(&value, data.data() + at, sizeof(value));
        at += sizeof(value);
        return true;
    };
    const auto skip = [&data, &at](std::uint64_t count) {
        if (data.size() - at < count) {
            return false;
        }
        at += static_cast<std::size_t>(count);
        return true;
    };
    const auto text = [&data, &at, &read](std::string& value) {
        std::uint8_t length = 0;
        if (!read(length) || data.size() - at < length) {
            return false;
        }
        value.assign(data.substr(at, length));
        at += length;
        return true;
    };

    if (data.size() < 4) {
        return false;
    }
    const auto magic = data.substr(0, 4);
    const bool packed = magic == "PIRT";
    if (!packed && magic != std::string_view("\0IRT", 4)) {
        return false;
    }
    at = 4;
    // Counts are 16 bit in packed files and 32 bit in the older layout.
    const auto count = [&read, packed](std::uint32_t& value) {
        if (!packed) {
            return read(value);
        }
        std::uint16_t narrow = 0;
        const bool ok = read(narrow);
        value = narrow;
        return ok;
    };

    std::uint32_t shapeCount = 0;
    if (!count(shapeCount)) {
        return false;
    }
    for (std::uint32_t shape = 0; shape < shapeCount; ++shape) {
        std::string shapeName;
        if (!text(shapeName) || (!packed && !skip(4))) {
            return false;
        }
        std::uint32_t sliderCount = 0;
        if (!count(sliderCount)) {
            return false;
        }
        for (std::uint32_t slider = 0; slider < sliderCount; ++slider) {
            std::string name;
            if (!text(name)) {
                return false;
            }
            std::uint32_t vertices = 0;
            if (packed) {
                float multiplier = 0.0F;
                if (!read(multiplier) || !count(vertices) || !skip(std::uint64_t{ vertices } * 8)) {
                    return false;
                }
            } else if (!skip(4) || !count(vertices) || !skip(std::uint64_t{ vertices } * 16)) {
                return false;
            }
            if (!name.empty()) {
                shapes[shapeName].push_back(std::move(name));
            }
        }
    }
    return true;
}

}
