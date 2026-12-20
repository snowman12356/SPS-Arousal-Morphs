#include "PCH.h"

#include "menu/MenuPrefs.h"

#include <SimpleIni.h>

namespace SPSArousalMorphs::Menu {
namespace {
constexpr auto kPrefsPath = "Data/SKSE/Plugins/SPSArousalMorphs_Menu.ini";
}

Prefs LoadPrefs()
{
    Prefs prefs;
    CSimpleIniA ini;
    ini.SetUnicode();
    if (ini.LoadFile(kPrefsPath) < SI_OK) {
        return prefs;
    }
    if (std::string_view(ini.GetValue("Menu", "Style", "")) == "classic") {
        prefs.style = "classic";
    }
    const auto scale = static_cast<float>(ini.GetDoubleValue("Menu", "Scale", prefs.uiScale));
    if (std::isfinite(scale)) {
        prefs.uiScale = std::clamp(scale, kMinimumUiScale, kMaximumUiScale);
    }
    prefs.animations = ini.GetBoolValue("Menu", "Animations", prefs.animations);
    prefs.page = ini.GetValue("Menu", "Page", prefs.page.c_str());
    CSimpleIniA::TNamesDepend keys;
    ini.GetAllKeys("OpenSections", keys);
    for (const auto& key : keys) {
        prefs.sections[key.pItem] = ini.GetBoolValue("OpenSections", key.pItem, true);
    }
    return prefs;
}

bool SavePrefs(const Prefs& prefs)
{
    CSimpleIniA ini;
    ini.SetUnicode();
    ini.SetSpaces(false);
    ini.SetValue("Menu", "Style", prefs.style.c_str(),
        "; How the SPS Arousal Morphs menu looks. Safe to delete: the menu goes back to its defaults.\n"
        "; Style: modern (control panel) or classic (the older pages). Read when the game starts.");
    ini.SetDoubleValue("Menu", "Scale", prefs.uiScale);
    ini.SetBoolValue("Menu", "Animations", prefs.animations);
    ini.SetValue("Menu", "Page", prefs.page.c_str());
    for (const auto& [section, open] : prefs.sections) {
        ini.SetBoolValue("OpenSections", section.c_str(), open);
    }
    if (ini.SaveFile(kPrefsPath) < SI_OK) {
        logger::warn("Could not save menu preferences to {}", kPrefsPath);
        return false;
    }
    return true;
}

}
