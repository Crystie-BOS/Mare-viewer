/**
 * @file kokuainventoryundo.cpp
 * @author Kentron Katana
 * @brief Undo and redo of the user's inventory operations: moves, deletions to the trash and renames
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#include "llviewerprecompiledheaders.h"

#include "kokuainventoryundo.h"

#include "llfolderview.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorypanel.h"
#include "llnotificationsutil.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"

std::deque<KokuaInventoryUndo::step_t> KokuaInventoryUndo::sUndoSteps;
std::deque<KokuaInventoryUndo::step_t> KokuaInventoryUndo::sRedoSteps;
KokuaInventoryUndo::step_t KokuaInventoryUndo::sCurrent;
S32 KokuaInventoryUndo::sScopeDepth = 0;
bool KokuaInventoryUndo::sApplying = false;

KokuaInventoryUndo::Scope::Scope()
{
    ++sScopeDepth;
}

KokuaInventoryUndo::Scope::~Scope()
{
    if (--sScopeDepth == 0 && !sCurrent.empty())
    {
        pushStep(sCurrent);
        sCurrent.clear();
    }
}

//static
bool KokuaInventoryUndo::enabled()
{
    static LLCachedControl<bool> inventory_undo(gSavedSettings, "KokuaInventoryUndo", true);
    return inventory_undo;
}

// Edit > Undo / Redo reach this through the inventory list that has the focus
//static
void KokuaInventoryUndo::install()
{
    if (!LLFolderView::sUndoHandler)
    {
        LLFolderView::sUndoHandler = [](const LLFolderView* folder_view, LLFolderView::EUndoAction action) -> bool
        {
            // Only an inventory list: not the conversations, not an object's contents
            const LLInventoryPanel* panel = folder_view ? folder_view->getParentByType<LLInventoryPanel>() : nullptr;
            if (!panel)
            {
                return false;
            }
            switch (action)
            {
            case LLFolderView::UNDO_CHECK:  return canUndo();
            case LLFolderView::REDO_CHECK:  return canRedo();
            case LLFolderView::UNDO:        undo(); return true;
            case LLFolderView::REDO:        redo(); return true;
            }
            return false;
        };
    }
}

//static
void KokuaInventoryUndo::recordMove(const LLUUID& id, bool is_category, const LLUUID& from, const LLUUID& to)
{
    if (sApplying || sScopeDepth == 0 || from == to || !enabled())
    {
        return;     // not the user's, or undo() / redo() itself
    }
    Operation operation;
    operation.mKind = MOVE;
    operation.mID = id;
    operation.mIsCategory = is_category;
    operation.mFromParent = from;
    operation.mToParent = to;
    sCurrent.push_back(operation);
}

//static
void KokuaInventoryUndo::recordRename(const LLUUID& id, bool is_category, const std::string& from, const std::string& to)
{
    if (sApplying || from == to || !enabled())
    {
        return;
    }
    Operation operation;
    operation.mKind = RENAME;
    operation.mID = id;
    operation.mIsCategory = is_category;
    operation.mFromName = from;
    operation.mToName = to;
    if (sScopeDepth > 0)
    {
        sCurrent.push_back(operation);
    }
    else
    {
        pushStep(step_t(1, operation));
    }
}

//static
void KokuaInventoryUndo::pushStep(const step_t& step)
{
    static LLCachedControl<U32> max_steps(gSavedSettings, "KokuaInventoryUndoSteps", 20);
    install();
    sUndoSteps.push_back(step);
    while (sUndoSteps.size() > llmax((U32)1, (U32)max_steps))
    {
        sUndoSteps.pop_front();
    }
    sRedoSteps.clear();     // a new operation: what was undone can no longer be redone
}

//static
bool KokuaInventoryUndo::canUndo()
{
    return enabled() && !sUndoSteps.empty();
}

//static
bool KokuaInventoryUndo::canRedo()
{
    return enabled() && !sRedoSteps.empty();
}

//static
void KokuaInventoryUndo::undo()
{
    if (!canUndo())
    {
        return;
    }
    const step_t step = sUndoSteps.back();
    sUndoSteps.pop_back();
    apply(step, true);
    sRedoSteps.push_back(step);
}

//static
void KokuaInventoryUndo::redo()
{
    if (!canRedo())
    {
        return;
    }
    const step_t step = sRedoSteps.back();
    sRedoSteps.pop_back();
    apply(step, false);
    sUndoSteps.push_back(step);
}

//static
void KokuaInventoryUndo::apply(const step_t& step, bool undo)
{
    S32 done = 0;
    S32 skipped = 0;
    sApplying = true;
    // Undo goes back from the last operation of the step, redo forward from the first
    for (size_t i = 0; i < step.size(); ++i)
    {
        const Operation& operation = undo ? step[step.size() - 1 - i] : step[i];
        if (operation.mKind == MOVE)
        {
            const LLUUID& expected = undo ? operation.mToParent : operation.mFromParent;
            const LLUUID& target = undo ? operation.mFromParent : operation.mToParent;
            // Only what is still where the operation left it, into a folder that still exists
            if (!gInventory.getCategory(target))
            {
                ++skipped;
                continue;
            }
            if (operation.mIsCategory)
            {
                LLViewerInventoryCategory* cat = gInventory.getCategory(operation.mID);
                if (!cat || cat->getParentUUID() != expected)
                {
                    ++skipped;
                    continue;
                }
                gInventory.changeCategoryParent(cat, target, false);
            }
            else
            {
                LLViewerInventoryItem* item = gInventory.getItem(operation.mID);
                if (!item || item->getParentUUID() != expected)
                {
                    ++skipped;
                    continue;
                }
                gInventory.changeItemParent(item, target, false);
            }
            ++done;
        }
        else
        {
            const std::string& expected = undo ? operation.mToName : operation.mFromName;
            const std::string& target = undo ? operation.mFromName : operation.mToName;
            if (operation.mIsCategory)
            {
                LLViewerInventoryCategory* cat = gInventory.getCategory(operation.mID);
                if (!cat || cat->getName() != expected)
                {
                    ++skipped;
                    continue;
                }
                rename_category(&gInventory, operation.mID, target);
            }
            else
            {
                LLViewerInventoryItem* item = gInventory.getItem(operation.mID);
                if (!item || item->getName() != expected)
                {
                    ++skipped;
                    continue;
                }
                LLSD updates;
                updates["name"] = target;
                update_inventory_item(operation.mID, updates, nullptr);
            }
            ++done;
        }
    }
    sApplying = false;
    gInventory.notifyObservers();

    LLStringUtil::format_map_t args;
    args["[DONE]"] = llformat("%d", done);
    args["[SKIPPED]"] = llformat("%d", skipped);
    std::string message = LLTrans::getString(undo ? "KokuaInventoryUndone" : "KokuaInventoryRedone", args);
    if (skipped > 0)
    {
        message += " " + LLTrans::getString("KokuaInventoryUndoSkipped", args);
    }
    LLNotificationsUtil::add("SystemMessageTip", LLSD().with("MESSAGE", message));
}
