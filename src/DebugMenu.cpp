#include "PCH.h"

#include "DebugMenu.h"

#include "LengthController.h"
#include "NpcController.h"
#include "NpcList.h"

// Game-side menu actions. Everything here runs on the SKSE task thread.
namespace SPSArousalMorphs {

void DebugMenu::RefreshAfterLoad()
{
    if (classicActive_) {
        classic_.QueueSyncNpcPages();
        return;
    }
    draftStale_ = true;
    npcDraftsStale_ = true;
    undoStale_ = true;
}

void DebugMenu::SetNpcMessage(std::string message)
{
    std::scoped_lock guard(sharedLock_);
    lastAction_ = message;
    npcMessage_ = std::move(message);
}

void DebugMenu::AcceptNpcChange(NpcListChange change, bool select)
{
    if (change.saved) {
        controller_.OnSettingsChanged();
    }
    if (!change.message.empty()) {
        SetNpcMessage(std::move(change.message));
    }
    if (select && !change.key.empty()) {
        std::scoped_lock guard(sharedLock_);
        selectNpc_ = std::move(change.key);
    }
}
}
