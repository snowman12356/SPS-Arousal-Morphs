#pragma once

#include <map>

namespace SPSArousalMorphs::Menu {

inline constexpr float kMinimumUiScale = 0.7F;
inline constexpr float kMaximumUiScale = 1.5F;

// How the menu looks and where the player left it. Kept in its own file so
// SPSArousalMorphs.ini only holds what changes the mod.
struct Prefs {
    // Which menu the game shows: "modern" (the control panel) or "classic"
    // (the pages of 1.3.x). Read once at startup; the installer may set it.
    std::string style{ "modern" };
    float uiScale{ 1.0F };
    bool animations{ true };
    std::string page{ "dashboard" };
    std::map<std::string, bool> sections;  // Section id -> open.

    bool operator==(const Prefs&) const = default;
    [[nodiscard]] bool Classic() const { return style == "classic"; }
};

// Missing files, keys and unusable values give the defaults.
Prefs LoadPrefs();
bool SavePrefs(const Prefs& prefs);

}
