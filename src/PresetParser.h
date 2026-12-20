#pragma once

// Reads BodySlide preset XML (CalienteTools/BodySlide/SliderPresets/*.xml).
// Standard library only, so tools/preset-test can check it against real files.
// The files are written by BodySlide, so only elements, attributes, comments
// and the standard character references are handled.

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace SPSArousalMorphs::Presets {

// One slider of a preset, in BodySlide's percent: Low weight and High weight.
struct SliderValue {
    float low{ 0.0F };   // BodySlide's "small" value.
    float high{ 0.0F };  // BodySlide's "big" value.

    bool operator==(const SliderValue&) const = default;
};

namespace Parser {

struct PresetData {
    std::string set;
    std::unordered_map<std::string, SliderValue> sliders;
};

inline void AppendUtf8(std::string& out, std::uint32_t code)
{
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x110000) {
        out.push_back(static_cast<char>(0xF0 | (code >> 18)));
        out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

inline std::string Decode(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '&') {
            out.push_back(raw[i]);
            continue;
        }
        const auto end = raw.find(';', i);
        if (end == std::string_view::npos) {
            out.append(raw.substr(i));
            break;
        }
        const auto entity = raw.substr(i + 1, end - i - 1);
        if (entity == "amp") {
            out.push_back('&');
        } else if (entity == "lt") {
            out.push_back('<');
        } else if (entity == "gt") {
            out.push_back('>');
        } else if (entity == "quot") {
            out.push_back('"');
        } else if (entity == "apos") {
            out.push_back('\'');
        } else if (entity.size() > 1 && entity[0] == '#') {
            const bool hex = entity[1] == 'x' || entity[1] == 'X';
            const auto digits = entity.substr(hex ? 2 : 1);
            std::uint32_t code = 0;
            const auto [ptr, error] =
                std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
            if (error == std::errc{} && ptr == digits.data() + digits.size()) {
                AppendUtf8(out, code);
            }
        } else {
            out.append(raw.substr(i, end - i + 1));
        }
        i = end;
    }
    return out;
}

struct Tag {
    std::string_view name;
    std::vector<std::pair<std::string_view, std::string>> attributes;
    bool closing{ false };      // </Name>
    bool selfClosing{ false };  // <Name ... />

    [[nodiscard]] const std::string* Find(std::string_view key) const
    {
        for (const auto& [attribute, value] : attributes) {
            if (attribute == key) {
                return &value;
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::string Attribute(std::string_view key) const
    {
        for (const auto& [attribute, value] : attributes) {
            if (attribute == key) {
                return value;
            }
        }
        return {};
    }
};

inline bool IsSpace(char c)
{
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

template <class Visitor>
void VisitTags(std::string_view text, Visitor&& visit)
{
    std::size_t i = 0;
    while ((i = text.find('<', i)) != std::string_view::npos) {
        if (text.substr(i, 4) == "<!--") {
            const auto end = text.find("-->", i + 4);
            if (end == std::string_view::npos) {
                return;
            }
            i = end + 3;
            continue;
        }
        if (i + 1 < text.size() && (text[i + 1] == '?' || text[i + 1] == '!')) {
            const auto end = text.find('>', i);
            if (end == std::string_view::npos) {
                return;
            }
            i = end + 1;
            continue;
        }
        Tag tag;
        std::size_t p = i + 1;
        if (p < text.size() && text[p] == '/') {
            tag.closing = true;
            ++p;
        }
        const auto nameStart = p;
        while (p < text.size() && !IsSpace(text[p]) && text[p] != '>' && text[p] != '/') {
            ++p;
        }
        tag.name = text.substr(nameStart, p - nameStart);
        while (p < text.size()) {
            while (p < text.size() && IsSpace(text[p])) {
                ++p;
            }
            if (p >= text.size()) {
                return;
            }
            if (text[p] == '>') {
                break;
            }
            if (text[p] == '/') {
                tag.selfClosing = true;
                ++p;
                continue;
            }
            const auto keyStart = p;
            while (p < text.size() && text[p] != '=' && !IsSpace(text[p]) && text[p] != '>') {
                ++p;
            }
            const auto key = text.substr(keyStart, p - keyStart);
            while (p < text.size() && IsSpace(text[p])) {
                ++p;
            }
            if (p >= text.size() || text[p] != '=') {
                continue;  // An attribute without a value: skip it.
            }
            ++p;
            while (p < text.size() && IsSpace(text[p])) {
                ++p;
            }
            if (p >= text.size() || (text[p] != '"' && text[p] != '\'')) {
                return;
            }
            const char quote = text[p++];
            const auto valueEnd = text.find(quote, p);
            if (valueEnd == std::string_view::npos) {
                return;
            }
            tag.attributes.emplace_back(key, Decode(text.substr(p, valueEnd - p)));
            p = valueEnd + 1;
        }
        i = p + 1;
        visit(tag);
    }
}

inline bool ParseFloat(const std::string& text, float& value)
{
    const auto* begin = text.data();
    const auto* end = text.data() + text.size();
    while (begin < end && IsSpace(*begin)) {
        ++begin;
    }
    const auto [ptr, error] = std::from_chars(begin, end, value);
    return error == std::errc{} && std::isfinite(value);
}

inline void ParseFile(std::string_view text, std::map<std::string, PresetData>& out)
{
    PresetData* current = nullptr;
    VisitTags(text, [&](const Tag& tag) {
        if (tag.name == "Preset") {
            if (tag.closing) {
                current = nullptr;
                return;
            }
            const auto name = tag.Attribute("name");
            current = nullptr;
            if (!name.empty()) {
                const auto [found, added] = out.try_emplace(name);
                if (added) {
                    found->second.set = tag.Attribute("set");
                    current = &found->second;
                }
            }
            if (tag.selfClosing) {
                current = nullptr;
            }
        } else if (tag.name == "SetSlider" && current && !tag.closing) {
            const auto name = tag.Attribute("name");
            const auto size = tag.Attribute("size");
            float value = 0.0F;
            if (name.empty() || !ParseFloat(tag.Attribute("value"), value)) {
                return;
            }
            auto& slider = current->sliders[name];
            if (size == "small") {
                slider.low = value;
            } else if (size == "big") {
                slider.high = value;
            }
        }
    });
}


// ---- Slider sets (CalienteTools/BodySlide/SliderSets/*.osp) --------------------

// How BodySlide defines a slider: whether it is inverted, and the value it has
// when a preset does not list it.
struct SliderDefinition {
    bool invert{ false };
    SliderValue defaults;  // Percent, like preset values.
};

struct SliderSetData {
    std::unordered_map<std::string, SliderDefinition> sliders;
};

// Reads a slider's definition from its <Slider> attributes.
inline SliderDefinition ReadDefinition(const Tag& tag)
{
    SliderDefinition definition;
    // BodySlide compares the first four letters without case.
    const auto invert = tag.Attribute("invert");
    definition.invert = invert.size() >= 4 &&
        std::equal(invert.begin(), invert.begin() + 4, "true", [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == b;
        });
    float value = 0.0F;
    const auto* lowText = tag.Find("small");
    const auto* highText = tag.Find("big");
    if (lowText || highText) {
        if (lowText && ParseFloat(*lowText, value)) {
            definition.defaults.low = value;
        }
        if (highText && ParseFloat(*highText, value)) {
            definition.defaults.high = value;
        }
    } else if (const auto* single = tag.Find("default"); single && ParseFloat(*single, value)) {
        // A set without weights stores one default for both.
        definition.defaults.low = value;
        definition.defaults.high = value;
    }
    return definition;
}

// Reads from one slider set file the <SliderSet> elements named in `wanted`
// into `sets`, and the <SliderSetAddOn> elements whose first <BaseProject>
// names a wanted set into `addOns` (by that base set's name). Add-on sliders
// marked inherited take the base set's properties, so they are skipped.
inline void ParseSliderSets(std::string_view text, const std::unordered_set<std::string>& wanted,
    std::map<std::string, SliderSetData>& sets, std::map<std::string, SliderSetData>& addOns)
{
    SliderSetData* current = nullptr;
    bool inAddOn = false;
    bool baseSeen = false;
    VisitTags(text, [&](const Tag& tag) {
        if (tag.name == "SliderSet") {
            current = nullptr;
            inAddOn = false;
            if (tag.closing) {
                return;
            }
            const auto name = tag.Attribute("name");
            if (wanted.contains(name)) {
                const auto [found, added] = sets.try_emplace(name);
                if (added) {
                    current = &found->second;
                }
            }
            if (tag.selfClosing) {
                current = nullptr;
            }
        } else if (tag.name == "SliderSetAddOn") {
            current = nullptr;
            inAddOn = !tag.closing && !tag.selfClosing;
            baseSeen = false;
        } else if (tag.name == "BaseProject" && inAddOn && !tag.closing && !baseSeen) {
            // Add-ons are only built with their first base project.
            baseSeen = true;
            const auto base = tag.Attribute("ProjectName");
            if (wanted.contains(base)) {
                current = &addOns[base];
            }
        } else if (tag.name == "Slider" && current && !tag.closing) {
            const auto name = tag.Attribute("name");
            if (name.empty()) {
                return;
            }
            if (inAddOn) {
                const auto inherited = tag.Attribute("inherited");
                if (inherited.size() >= 4 && std::tolower(static_cast<unsigned char>(inherited[0])) == 't') {
                    return;
                }
            }
            current->sliders.try_emplace(name, ReadDefinition(tag));
        }
    });
}

// Whether a slider set file may hold one of these sets or an add-on, judged by
// a text search so that files holding neither are not parsed at all.
inline bool MayHold(std::string_view text, const std::vector<std::string>& quotedNames)
{
    if (text.find("SliderSetAddOn") != std::string_view::npos) {
        return true;
    }
    return std::any_of(quotedNames.begin(), quotedNames.end(),
        [text](const std::string& name) { return text.find(name) != std::string_view::npos; });
}

// A set name as it appears in an attribute: escaped and in quotes.
inline std::string Quoted(std::string_view name)
{
    std::string out = "\"";
    for (const char c : name) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

// Adds add-on sliders to their base sets. The base set's own definition wins.
inline void MergeAddOns(std::map<std::string, SliderSetData>& sets, const std::map<std::string, SliderSetData>& addOns)
{
    for (const auto& [base, addOn] : addOns) {
        auto& set = sets[base];
        for (const auto& [name, definition] : addOn.sliders) {
            set.sliders.try_emplace(name, definition);
        }
    }
}

// ---- Soft against erect -------------------------------------------------------------

// A slider that differs between the soft and the erect preset. Values are what
// BodySlide shows: the preset's value, or the set's default when it is unlisted.
struct Difference {
    std::string name;
    SliderValue soft;
    SliderValue erect;
    bool inverted{ false };
    bool defined{ false };  // A slider set defines it; else normal with default 0.
};

inline bool Differs(const SliderValue& a, const SliderValue& b)
{
    return std::abs(a.low - b.low) > 0.001F || std::abs(a.high - b.high) > 0.001F;
}

// Every slider either preset changes, sorted by name. A slider's definition
// comes from `primary`, else `secondary`; with neither it is normal with
// default 0. Either set may be null.
inline std::vector<Difference> CompareSliders(const PresetData& soft, const PresetData& erect,
    const SliderSetData* primary, const SliderSetData* secondary)
{
    std::map<std::string, Difference> sliders;
    for (const auto& item : soft.sliders) {
        sliders[item.first];
    }
    for (const auto& item : erect.sliders) {
        sliders[item.first];
    }
    std::vector<Difference> result;
    for (auto& [name, difference] : sliders) {
        const SliderDefinition* definition = nullptr;
        for (const auto* set : { primary, secondary }) {
            if (set && !definition) {
                if (const auto found = set->sliders.find(name); found != set->sliders.end()) {
                    definition = &found->second;
                }
            }
        }
        difference.defined = definition != nullptr;
        const SliderValue fallback = definition ? definition->defaults : SliderValue{};
        const auto softValue = soft.sliders.find(name);
        const auto erectValue = erect.sliders.find(name);
        difference.soft = softValue != soft.sliders.end() ? softValue->second : fallback;
        difference.erect = erectValue != erect.sliders.end() ? erectValue->second : fallback;
        difference.inverted = definition && definition->invert;
        if (Differs(difference.soft, difference.erect)) {
            difference.name = name;
            result.push_back(std::move(difference));
        }
    }
    return result;
}

// The RaceMenu morph value that turns the built erect shape into the soft one,
// for an actor of this weight (0 to 100).
//
// BodySlide bakes a slider into the mesh at strength value/100, or 1 - value/100
// when the slider is inverted, and writes the slider's full diff into the .tri
// that RaceMenu morphs with. So the morph needed is strength(soft) minus
// strength(erect), which flips sign for an inverted slider. Low and High weight
// are blended like BodySlide blends the two meshes.
inline float OffsetFor(const Difference& difference, float weight)
{
    const float toHigh = std::clamp(weight / 100.0F, 0.0F, 1.0F);
    const float soft = difference.soft.low + (difference.soft.high - difference.soft.low) * toHigh;
    const float erect = difference.erect.low + (difference.erect.high - difference.erect.low) * toHigh;
    const float offset = (soft - erect) / 100.0F;
    return std::clamp(difference.inverted ? -offset : offset, -3.0F, 3.0F);
}

}
}
