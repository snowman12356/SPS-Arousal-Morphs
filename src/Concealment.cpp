#include "PCH.h"

#include "Concealment.h"

namespace SPSArousalMorphs {
bool IsConcealed(RE::Actor* actor)
{
    using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
    auto* changes = actor ? actor->GetInventoryChanges(true) : nullptr;
    if (!changes || !changes->entryList) {
        return false;
    }
    for (const auto* entry : *changes->entryList) {
        const auto* armor = entry && entry->object ? entry->object->As<RE::TESObjectARMO>() : nullptr;
        // SOS turns its whole decision (plugin list, keywords, Set Concealing /
        // Set Revealing) into this one bit: a concealing body armor has slot 52.
        // The keywords alone are not on every armor it hides the penis under.
        if (!armor || !armor->HasPartOf(Slot::kModPelvisSecondary)) {
            continue;
        }
        // Slot 52 without the body slot may be the genitals, a condom or a piercing.
        if (!armor->HasPartOf(Slot::kBody) && !armor->HasKeywordString("SOS_Underwear") &&
            !armor->HasKeywordString("SOS_Concealing")) {
            continue;
        }
        if (entry->IsWorn()) {
            return true;
        }
    }
    return false;
}
}
