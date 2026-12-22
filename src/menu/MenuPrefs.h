#pragma once

#include <map>

namespace SPSArousalMorphs::Menu {

inline constexpr float kMinimumUiScale = 0.7F;
inline constexpr float kMaximumUiScale = 1.5F;

struct Prefs {
    std::string style{ "modern" };
    float uiScale{ 1.0F };
    bool animations{ true };
    std::string page{ "dashboard" };
    std::map<std::string, bool> sections;

    bool operator==(const Prefs&) const = default;
    [[nodiscard]] bool Classic() const { return style == "classic"; }
};

Prefs LoadPrefs();
bool SavePrefs(const Prefs& prefs);

}
