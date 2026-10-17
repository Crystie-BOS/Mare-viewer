/**
 * @file kokuafloatercomparefolders.h
 * @author Kentron Katana
 * @brief A floater showing two inventory folders side by side, to compare them and copy or move items between them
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

#ifndef KOKUA_KOKUAFLOATERCOMPAREFOLDERS_H
#define KOKUA_KOKUAFLOATERCOMPAREFOLDERS_H

#include "llfloater.h"

class LLInventoryObject;
class LLInventoryPanel;
class LLRadioGroup;
class LLTextBox;

class KokuaFloaterCompareFolders : public LLFloater
{
    friend class LLFloaterReg;
public:
    enum ESide { LEFT = 0, RIGHT = 1 };

    bool postBuild() override;
    void onOpen(const LLSD& key) override;
    bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                           EDragAndDropType cargo_type, void* cargo_data,
                           EAcceptance* accept, std::string& tooltip_msg) override;

    void setFolder(ESide side, const LLUUID& folder_id);

private:
    KokuaFloaterCompareFolders(const LLSD& key);
    ~KokuaFloaterCompareFolders();

    static bool isValidFolder(const LLUUID& folder_id);
    static std::string getFolderPath(const LLUUID& folder_id);
    // What makes two inventory objects "the same": name and type; links by the object they point to
    static std::string getCompareKey(const LLInventoryObject* obj);
    // Sorted keys of everything under a folder, with relative paths, to tell whether two folders differ inside
    static void collectContents(const LLUUID& folder_id, const std::string& prefix, std::vector<std::string>& keys, bool& complete);

    // Side whose folder drop zone contains the point, or -1
    S32 getDropSide(S32 x, S32 y) const;

    // Copies or moves the items selected on one side into the other side's folder
    void onTransfer(ESide from);
    // Selects on each side the items of the first level the other side does not have
    void onSelectDifferences();
    void updateButtons();

    LLUUID              mFolderID[2];
    LLInventoryPanel*   mPanel[2];
    LLView*             mPlaceholder[2];
    LLTextBox*          mHeader[2];
    LLTextBox*          mDropHint[2];
    LLRadioGroup*       mModeRadio;
    LLTextBox*          mStatusText;
};

#endif // KOKUA_KOKUAFLOATERCOMPAREFOLDERS_H
