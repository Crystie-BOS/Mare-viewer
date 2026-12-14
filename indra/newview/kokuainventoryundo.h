/**
 * @file kokuainventoryundo.h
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

#ifndef KOKUA_KOKUAINVENTORYUNDO_H
#define KOKUA_KOKUAINVENTORYUNDO_H

#include "lluuid.h"

class LLEditMenuHandler;
class LLUICtrl;

#include <deque>
#include <string>
#include <vector>

// The last KokuaInventoryUndoSteps operations of this session, one stack for every inventory window, undone and
// redone with Edit > Undo / Redo (Ctrl+Z / Ctrl+Y) while an inventory list has the focus.
// Only the user's operations count: the moves made while a Scope is open (a drop, a paste, a delete, Create Folder
// From Selected, Compare Folders), and the renames. What the viewer moves on its own is not recorded.
class KokuaInventoryUndo
{
public:
    // Everything moved while the outermost scope is open is one step
    class Scope
    {
    public:
        Scope();
        ~Scope();
    };

    // Called by LLInventoryModel::changeItemParent() / changeCategoryParent() for a move that is going to happen
    static void recordMove(const LLUUID& id, bool is_category, const LLUUID& from, const LLUUID& to);
    // Called by the inventory bridges when the user renames an item or a folder
    static void recordRename(const LLUUID& id, bool is_category, const std::string& from, const std::string& to);

    static bool canUndo();
    static bool canRedo();
    static void undo();
    static void redo();

    // True when the edit menu handler is an inventory list, the one Edit > Undo / Redo reach
    static bool handles(const LLEditMenuHandler* handler);
    // Names the step in an Undo or Redo menu item ("Undo Rename Folder") when named is true,
    // otherwise puts the item's own label back
    static void labelMenuItem(LLUICtrl* ctrl, bool undo, bool named);

private:
    enum EKind { MOVE, RENAME };
    struct Operation
    {
        EKind       mKind = MOVE;
        LLUUID      mID;
        bool        mIsCategory = false;
        LLUUID      mFromParent;
        LLUUID      mToParent;
        std::string mFromName;
        std::string mToName;
    };
    typedef std::vector<Operation> step_t;

    static bool enabled();
    static void install();
    // What the step did, for the menu: "Rename Folder", "Move 3 Items", "Delete Item"...
    static std::string stepName(const step_t& step);
    static void pushStep(const step_t& step);
    // Puts the operations back (undo) or does them again (redo); counts what could not, because it changed meanwhile
    static void apply(const step_t& step, bool undo);

    static std::deque<step_t> sUndoSteps;
    static std::deque<step_t> sRedoSteps;
    static step_t sCurrent;         // the step of the open scope
    static S32 sScopeDepth;
    static bool sApplying;          // while undo() or redo() move things: not recorded again
};

#endif // KOKUA_KOKUAINVENTORYUNDO_H
