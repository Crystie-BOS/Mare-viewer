/**
 * @file kokuafloatercomparefolders.cpp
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

#include "llviewerprecompiledheaders.h"

#include "kokuafloatercomparefolders.h"

#include "llagent.h"
#include "llbutton.h"
#include "llfolderview.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventorypanel.h"
#include "llradiogroup.h"
#include "lltextbox.h"
#include "lltrans.h"
#include "lluictrlfactory.h"
#include "llviewerinventory.h"

KokuaFloaterCompareFolders::KokuaFloaterCompareFolders(const LLSD& key)
:   LLFloater(key),
    mModeRadio(nullptr),
    mStatusText(nullptr)
{
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        mPanel[side] = nullptr;
        mPlaceholder[side] = nullptr;
        mHeader[side] = nullptr;
        mDropHint[side] = nullptr;
    }
}

KokuaFloaterCompareFolders::~KokuaFloaterCompareFolders()
{
}

bool KokuaFloaterCompareFolders::postBuild()
{
    mPlaceholder[LEFT] = getChild<LLView>("left_placeholder");
    mPlaceholder[RIGHT] = getChild<LLView>("right_placeholder");
    mHeader[LEFT] = getChild<LLTextBox>("left_header");
    mHeader[RIGHT] = getChild<LLTextBox>("right_header");
    mDropHint[LEFT] = getChild<LLTextBox>("left_drop_hint");
    mDropHint[RIGHT] = getChild<LLTextBox>("right_drop_hint");
    mModeRadio = getChild<LLRadioGroup>("mode_radio");
    mStatusText = getChild<LLTextBox>("status_text");
    mModeRadio->setSelectedIndex(0);

    getChild<LLButton>("to_right_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onTransfer, this, LEFT));
    getChild<LLButton>("to_left_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onTransfer, this, RIGHT));

    updateButtons();
    return true;
}

void KokuaFloaterCompareFolders::onOpen(const LLSD& key)
{
    if (key.isUUID() && key.asUUID().notNull())
    {
        setFolder(LEFT, key.asUUID());
    }
}

// static
bool KokuaFloaterCompareFolders::isValidFolder(const LLUUID& folder_id)
{
    const LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    if (!cat)
    {
        return false;
    }
    // Only folders of the agent's own inventory, outside the trash and the current outfit
    if (!gInventory.isObjectDescendentOf(folder_id, gInventory.getRootFolderID()))
    {
        return false;
    }
    const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
    if (folder_id == trash_id || gInventory.isObjectDescendentOf(folder_id, trash_id))
    {
        return false;
    }
    if (cat->getPreferredType() == LLFolderType::FT_CURRENT_OUTFIT)
    {
        return false;
    }
    return true;
}

// static
std::string KokuaFloaterCompareFolders::getFolderPath(const LLUUID& folder_id)
{
    std::string path;
    const LLUUID root_id = gInventory.getRootFolderID();
    const LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    while (cat && cat->getUUID() != root_id)
    {
        path = path.empty() ? cat->getName() : cat->getName() + " / " + path;
        cat = gInventory.getCategory(cat->getParentUUID());
    }
    return path;
}

void KokuaFloaterCompareFolders::setFolder(ESide side, const LLUUID& folder_id)
{
    if (!isValidFolder(folder_id))
    {
        return;
    }

    if (mPanel[side])
    {
        mPanel[side]->die();
        mPanel[side] = nullptr;
    }

    mFolderID[side] = folder_id;
    LLInventoryModelBackgroundFetch::instance().start(folder_id);

    LLInventoryPanel::Params p(LLUICtrlFactory::getDefaultParams<LLInventoryPanel>());
    p.name = (side == LEFT) ? "left_inventory" : "right_inventory";
    p.rect = LLRect(0, mPlaceholder[side]->getRect().getHeight(), mPlaceholder[side]->getRect().getWidth(), 0);
    p.follows.flags = FOLLOWS_ALL;
    p.start_folder.id = folder_id;
    p.allow_multi_select = true;
    p.show_item_link_overlays = true;
    p.show_empty_message = false;
    mPanel[side] = LLUICtrlFactory::create<LLInventoryPanel>(p);
    mPlaceholder[side]->addChild(mPanel[side]);
    mPanel[side]->setSelectCallback(boost::bind(&KokuaFloaterCompareFolders::updateButtons, this));

    mHeader[side]->setText(getFolderPath(folder_id));
    mHeader[side]->setToolTip(getFolderPath(folder_id));
    mDropHint[side]->setVisible(false);
    mStatusText->setText(LLStringUtil::null);
    updateButtons();
}

S32 KokuaFloaterCompareFolders::getDropSide(S32 x, S32 y) const
{
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        // The header always accepts a folder; the list area only while it is empty
        S32 local_x, local_y;
        localPointToOtherView(x, y, &local_x, &local_y, mHeader[side]);
        if (mHeader[side]->pointInView(local_x, local_y))
        {
            return side;
        }
        localPointToOtherView(x, y, &local_x, &local_y, mPlaceholder[side]);
        if (!mPanel[side] && mPlaceholder[side]->pointInView(local_x, local_y))
        {
            return side;
        }
    }
    return -1;
}

bool KokuaFloaterCompareFolders::handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                                                   EDragAndDropType cargo_type, void* cargo_data,
                                                   EAcceptance* accept, std::string& tooltip_msg)
{
    S32 side = getDropSide(x, y);
    if (side < 0)
    {
        return LLFloater::handleDragAndDrop(x, y, mask, drop, cargo_type, cargo_data, accept, tooltip_msg);
    }

    LLInventoryObject* obj = static_cast<LLInventoryObject*>(cargo_data);
    if (cargo_type != DAD_CATEGORY || !obj || !isValidFolder(obj->getUUID()))
    {
        *accept = ACCEPT_NO;
        return true;
    }

    *accept = ACCEPT_YES_SINGLE;
    if (drop)
    {
        setFolder((ESide)side, obj->getUUID());
    }
    return true;
}

void KokuaFloaterCompareFolders::updateButtons()
{
    bool can_transfer = mPanel[LEFT] && mPanel[RIGHT];
    getChildView("to_right_btn")->setEnabled(can_transfer && !mPanel[LEFT]->getRootFolder()->getSelectionList().empty());
    getChildView("to_left_btn")->setEnabled(can_transfer && !mPanel[RIGHT]->getRootFolder()->getSelectionList().empty());
}

void KokuaFloaterCompareFolders::onTransfer(ESide from)
{
    ESide to = (from == LEFT) ? RIGHT : LEFT;
    if (!mPanel[from] || !mPanel[to])
    {
        return;
    }

    const LLUUID dest_id = mFolderID[to];
    LLViewerInventoryCategory* dest_cat = gInventory.getCategory(dest_id);
    if (!dest_cat || !isValidFolder(dest_id))
    {
        return;
    }

    const bool move = (mModeRadio->getSelectedIndex() == 1);
    S32 done = 0;
    S32 skipped = 0;

    // Collect the ids first: moving items rebuilds the views of the selection
    uuid_vec_t ids;
    for (LLFolderViewItem* view_item : mPanel[from]->getRootFolder()->getSelectionList())
    {
        LLFolderViewModelItemInventory* model_item = static_cast<LLFolderViewModelItemInventory*>(view_item->getViewModelItem());
        if (model_item)
        {
            ids.push_back(model_item->getUUID());
        }
    }

    for (const LLUUID& id : ids)
    {
        if (LLViewerInventoryItem* item = gInventory.getItem(id))
        {
            if (item->getParentUUID() == dest_id)
            {
                ++skipped;
            }
            else if (move)
            {
                gInventory.changeItemParent(item, dest_id, false);
                ++done;
            }
            else if (item->getIsLinkType())
            {
                link_inventory_object(dest_id, item->getLinkedUUID(), LLPointer<LLInventoryCallback>(nullptr));
                ++done;
            }
            else if (item->getPermissions().allowCopyBy(gAgent.getID()))
            {
                copy_inventory_item(gAgent.getID(), item->getPermissions().getOwner(), item->getUUID(),
                                    dest_id, std::string(), LLPointer<LLInventoryCallback>(nullptr));
                ++done;
            }
            else
            {
                ++skipped;
            }
        }
        else if (LLViewerInventoryCategory* cat = gInventory.getCategory(id))
        {
            // Never put a folder inside itself, and leave system folders where they are
            if (id == dest_id || gInventory.isObjectDescendentOf(dest_id, id)
                || cat->getParentUUID() == dest_id
                || (move && LLFolderType::lookupIsProtectedType(cat->getPreferredType(), id)))
            {
                ++skipped;
            }
            else if (move)
            {
                gInventory.changeCategoryParent(cat, dest_id, false);
                ++done;
            }
            else
            {
                // No copy items inside the folder are left out of the copy
                copy_inventory_category(&gInventory, cat, dest_id);
                ++done;
            }
        }
    }
    gInventory.notifyObservers();

    LLStringUtil::format_map_t args;
    args["[DONE]"] = llformat("%d", done);
    args["[SKIPPED]"] = llformat("%d", skipped);
    mStatusText->setText(getString(move ? "moved_status" : "copied_status", args));
    updateButtons();
}
