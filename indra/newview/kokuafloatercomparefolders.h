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
#include <functional>
#include "llframetimer.h"
#include "llinventoryobserver.h"
#include "llvoinventorylistener.h"

class LLFolderView;
class LLFolderViewItem;
class LLInventoryObject;
class LLInventoryPanel;
class LLRadioGroup;
class LLScrollListCtrl;
class LLTextBox;

class KokuaFloaterCompareFolders : public LLFloater, public LLVOInventoryListener, public LLInventoryObserver
{
    friend class LLFloaterReg;
public:
    enum ESide { LEFT = 0, RIGHT = 1 };

    bool postBuild() override;
    void draw() override;
    void drawConeToFolderRow(F32 max_opacity, LLFolderViewItem* folder);
    void onOpen(const LLSD& key) override;
    bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                           EDragAndDropType cargo_type, void* cargo_data,
                           EAcceptance* accept, std::string& tooltip_msg) override;

    void setFolder(ESide side, const LLUUID& folder_id);
    // True when the panel's selection is exactly two folders that can be compared
    static bool isFolderPairSelected(LLInventoryPanel* panel);
    // Opens the floater with the two folders selected in the folder view, the upper one on the left
    static void showFolderPair(LLFolderView* root);
    // The row that opened the floater (inventory or Edit > Content folder): the context cone points to it
    void setConeOwner(LLView* owner);
    // Same for a folder of an object's contents: the Content tab rebuilds its rows whenever the
    // contents arrive, so the row is looked up again every frame
    void setConeOwnerTaskFolder(LLPanel* content_panel, const LLUUID& folder_id);
    // Shows the contents of an object (Edit > Content) on the left side
    void setObject(const LLUUID& object_id);

    void inventoryChanged(LLViewerObject* object, LLInventoryObject::object_list_t* inventory,
                          S32 serial_num, void* user_data) override;
    // LLInventoryObserver: removes items moved out of the object once their copy arrived
    void changed(U32 mask) override;

private:
    KokuaFloaterCompareFolders(const LLSD& key);
    ~KokuaFloaterCompareFolders();

    static bool isValidFolder(const LLUUID& folder_id);
    static std::string getFolderPath(const LLUUID& folder_id);
    // What makes two inventory objects "the same": name and type; links by the object they point to
    static std::string getCompareKey(const LLInventoryObject* obj);
    // Sorted keys of everything under a folder, with relative paths, to tell whether two folders differ inside
    static void collectContents(const LLUUID& folder_id, const std::string& prefix, std::vector<std::string>& keys, bool& complete);

    typedef std::multimap<std::string, LLInventoryObject*> contents_map_t;
    // First level of a folder by compare key
    static void fillContents(const LLUUID& folder_id, contents_map_t& contents, bool& complete);
    // Adds to mMarked what one side has and the other not, and goes into the folders both sides have
    void markDifferences(contents_map_t contents[2], bool recurse, bool& complete);
    // Recomputes mMarked and colors the rows
    void updateMarks();
    void applyMarks(bool marked);

    // Names of the folders between base and the object's parent; false when the object is not under base
    static bool getRelativePath(const LLUUID& id, const LLUUID& base, std::vector<std::string>& names);
    static LLUUID findChildFolder(const LLUUID& parent_id, const std::string& name);
    // Calls done with the folder at the names under base, creating the missing ones (null on failure)
    void ensureFolderPath(const LLUUID& base, const std::vector<std::string>& names, size_t index,
                          std::function<void(const LLUUID&)> done);
    // Copies or moves the objects into dest_id, adding to mTransferDone/mTransferSkipped
    void transferIds(const uuid_vec_t& ids, const LLUUID& dest_id, bool move);
    void updateTransferStatus();

    // Side whose folder drop zone contains the point, or -1
    S32 getDropSide(S32 x, S32 y) const;

    // Copies or moves the items selected on one side into the other side's folder,
    // each one into the folder with the same path of names (created when missing)
    void onTransfer(ESide from);
    // Selects on each side the items of the first level the other side does not have
    void onSelectDifferences();
    void updateButtons();
    // Sizes each side's list to the space under its header
    void fitSides();
    // Puts each side's folder on the other side
    void onSwapSides();
    bool leftIsObject() const { return mObjectID.notNull(); }
    void clearObject();
    void refreshObjectList();
    // Copies or moves between the object on the left and the folder on the right
    void onTransferObject(ESide from);

    LLUUID              mFolderID[2];
    LLInventoryPanel*   mPanel[2];
    LLView*             mPlaceholder[2];
    LLTextBox*          mHeader[2];
    LLTextBox*          mDropHint[2];
    LLRadioGroup*       mModeRadio;
    LLTextBox*          mStatusText;
    LLUUID              mObjectID;      // object shown on the left instead of a folder
    LLScrollListCtrl*   mObjectList;
    LLFrameTimer        mObjectCheckTimer;      // how often to look for changes in the object contents
    bool                mObjectRequestPending;
    // Items moved from the object, removed from it only when their copy shows up in the folder:
    // object item id -> (destination folder, item name)
    std::map<LLUUID, std::pair<LLUUID, std::string> > mPendingMoves;
    LLUUID              mPendingMovesObjectID;
    LLHandle<LLView>    mConeOwner;
    LLHandle<LLPanel>   mConeTaskPanel;
    LLUUID              mConeTaskFolderID;
    F32                 mContextConeOpacity = 0.f;
    // Differences shown in color on each side, kept up to date while the inventory changes
    std::set<LLUUID>    mMarked[2];
    std::set<LLUUID>    mMarkedParents[2];  // folders with a difference somewhere inside
    bool                mMarksDirty = false;
    LLFrameTimer        mMarksTimer;    // how often to recompute them while the inventory changes
    // Folders being created for a transfer: (parent, name) -> who waits for them
    std::map<std::pair<LLUUID, std::string>, std::vector<std::function<void(const LLUUID&)> > > mCreating;
    S32                 mTransferDone = 0;
    S32                 mTransferSkipped = 0;
    bool                mTransferMove = false;
};

#endif // KOKUA_KOKUAFLOATERCOMPAREFOLDERS_H
