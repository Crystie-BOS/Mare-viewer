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

#include "kokuainventoryundo.h"

#include "llagent.h"
#include "llbutton.h"
#include "lldraghandle.h"
#include "llfloaterreg.h"
#include "llfolderview.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventorypanel.h"
#include "llpanelobjectinventory.h"
#include "llradiogroup.h"
#include "llscrollcontainer.h"
#include "llscrolllistctrl.h"
#include "llselectmgr.h"
#include "lltooldraganddrop.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "lltextbox.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "lluictrlfactory.h"
#include "llviewerinventory.h"

KokuaFloaterCompareFolders::KokuaFloaterCompareFolders(const LLSD& key)
:   LLFloater(key),
    mModeRadio(nullptr),
    mStatusText(nullptr),
    mObjectList(nullptr),
    mObjectRequestPending(false)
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
    removeVOInventoryListener();
    if (gInventory.containsObserver(this))
    {
        gInventory.removeObserver(this);
    }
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
    mObjectList = getChild<LLScrollListCtrl>("left_object_list");
    mObjectList->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::updateButtons, this));

    getChild<LLButton>("to_right_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onTransfer, this, LEFT));
    getChild<LLButton>("to_left_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onTransfer, this, RIGHT));
    getChild<LLButton>("select_diff_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onSelectDifferences, this));
    getChild<LLButton>("swap_btn")->setCommitCallback(boost::bind(&KokuaFloaterCompareFolders::onSwapSides, this));

    gInventory.addObserver(this);
    updateButtons();
    return true;
}

void KokuaFloaterCompareFolders::setConeOwner(LLView* owner)
{
    mConeOwner = owner ? owner->getHandle() : LLHandle<LLView>();
    mConeTaskPanel = LLHandle<LLPanel>();
}

void KokuaFloaterCompareFolders::setConeOwnerTaskFolder(LLPanel* content_panel, const LLUUID& folder_id)
{
    mConeOwner = LLHandle<LLView>();
    mConeTaskPanel = content_panel ? content_panel->getHandle() : LLHandle<LLPanel>();
    mConeTaskFolderID = folder_id;
}

// Like LLFloater::drawConeToOwner, but the cone ends on the folder's row
// (its icon and name) instead of the whole folder view, which also covers
// its open contents and the full width of the list.
void KokuaFloaterCompareFolders::drawConeToFolderRow(F32 max_opacity, LLFolderViewItem* folder)
{
    LLRect owner_rect;
    bool visible = false;
    if (folder && folder->isInVisibleChain() && hasFocus() && mContextConeOpacity > 0.001f
        && gFocusMgr.childHasKeyboardFocus(this))
    {
        const LLRect& rect = folder->getLocalRect();
        S32 left = llmax(0, folder->getLabelXPos() - 20); // include the folder icon
        S32 right = folder->getLabelXPos() + LLFontGL::getFontSansSerifSmall()->getWidth(folder->getLabel().c_str()) + 4;
        LLRect row(left, rect.mTop, llmin(right, rect.mRight), rect.mTop - folder->getItemHeight());
        folder->localRectToOtherView(row, &owner_rect, this);

        // Keep only the part shown in the list (it may be scrolled)
        visible = true;
        LLScrollContainer* scroller = folder->getParentByType<LLScrollContainer>();
        if (scroller)
        {
            LLRect shown;
            scroller->localRectToOtherView(scroller->getLocalRect(), &shown, this);
            visible = owner_rect.overlaps(shown);
            owner_rect.intersectWith(shown);
        }
    }

    if (visible)
    {
        const F32 in_alpha = CONTEXT_CONE_IN_ALPHA;
        const F32 out_alpha = CONTEXT_CONE_OUT_ALPHA;
        LLRect local_rect = getLocalRect();
        gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
        LLGLEnable cull_face(GL_CULL_FACE);
        gGL.begin(LLRender::TRIANGLE_STRIP);
        {
            gGL.color4f(0.f, 0.f, 0.f, in_alpha * mContextConeOpacity);
            gGL.vertex2i(owner_rect.mLeft, owner_rect.mTop);
            gGL.color4f(0.f, 0.f, 0.f, out_alpha * mContextConeOpacity);
            gGL.vertex2i(local_rect.mLeft, local_rect.mTop);
            gGL.color4f(0.f, 0.f, 0.f, in_alpha * mContextConeOpacity);
            gGL.vertex2i(owner_rect.mRight, owner_rect.mTop);
            gGL.color4f(0.f, 0.f, 0.f, out_alpha * mContextConeOpacity);
            gGL.vertex2i(local_rect.mRight, local_rect.mTop);
            gGL.color4f(0.f, 0.f, 0.f, in_alpha * mContextConeOpacity);
            gGL.vertex2i(owner_rect.mRight, owner_rect.mBottom);
            gGL.color4f(0.f, 0.f, 0.f, out_alpha * mContextConeOpacity);
            gGL.vertex2i(local_rect.mRight, local_rect.mBottom);
            gGL.color4f(0.f, 0.f, 0.f, in_alpha * mContextConeOpacity);
            gGL.vertex2i(owner_rect.mLeft, owner_rect.mBottom);
            gGL.color4f(0.f, 0.f, 0.f, out_alpha * mContextConeOpacity);
            gGL.vertex2i(local_rect.mLeft, local_rect.mBottom);
            gGL.color4f(0.f, 0.f, 0.f, in_alpha * mContextConeOpacity);
            gGL.vertex2i(owner_rect.mLeft, owner_rect.mTop);
            gGL.color4f(0.f, 0.f, 0.f, out_alpha * mContextConeOpacity);
            gGL.vertex2i(local_rect.mLeft, local_rect.mTop);
        }
        gGL.end();
    }

    // Same fade as drawConeToOwner: shown while the floater is being dragged
    if (gFocusMgr.childHasMouseCapture(getDragHandle()))
    {
        mContextConeOpacity = lerp(mContextConeOpacity, max_opacity, LLSmoothInterpolation::getInterpolant(CONTEXT_CONE_FADE_TIME));
    }
    else
    {
        mContextConeOpacity = lerp(mContextConeOpacity, 0.f, LLSmoothInterpolation::getInterpolant(CONTEXT_CONE_FADE_TIME));
    }
}

void KokuaFloaterCompareFolders::fitSides()
{
    // The lists must fill exactly the space under each header, also after resizing the floater:
    // otherwise their bottom goes out of view and so do the scroll bar's lower end and thumb
    const S32 HEADER_SPACE = 22;    // header and the gap under it
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        LLView* holder = mPlaceholder[side]->getParent();
        if (!holder)
        {
            continue;
        }
        const LLRect& holder_rect = holder->getRect();
        const LLRect place_rect(0, llmax(0, holder_rect.getHeight() - HEADER_SPACE), llmax(0, holder_rect.getWidth() - 4), 0);
        if (mPlaceholder[side]->getRect() != place_rect)
        {
            mPlaceholder[side]->setShape(place_rect);
        }
        const LLRect list_rect(0, place_rect.getHeight(), place_rect.getWidth(), 0);
        if (mPanel[side])
        {
            if (mPanel[side]->getRect() != list_rect)
            {
                mPanel[side]->setShape(list_rect);
            }
            LLScrollContainer* scroller = mPanel[side]->getScrollableContainer();
            if (scroller && scroller->getRect() != list_rect)
            {
                scroller->setShape(list_rect);
            }
        }
        if (side == LEFT && mObjectList->getRect() != list_rect)
        {
            mObjectList->setShape(list_rect);
        }
    }
}

void KokuaFloaterCompareFolders::draw()
{
    fitSides();

    // Context cone back to the folder that opened the floater, as the color and texture pickers do
    static LLCachedControl<F32> max_opacity(gSavedSettings, "PickerContextOpacity", 0.4f);
    LLView* cone_owner = mConeOwner.get();
    LLPanelObjectInventory* content_panel = static_cast<LLPanelObjectInventory*>(mConeTaskPanel.get());
    if (!cone_owner && content_panel && content_panel->getRootFolder())
    {
        LLFolderView* root = content_panel->getRootFolder();
        for (auto it = root->getFoldersBegin(); it != root->getFoldersEnd(); ++it)
        {
            LLFolderViewModelItemInventory* model = static_cast<LLFolderViewModelItemInventory*>((*it)->getViewModelItem());
            if (model && model->getUUID() == mConeTaskFolderID)
            {
                cone_owner = *it;
                break;
            }
        }
    }
    drawConeToFolderRow(max_opacity, dynamic_cast<LLFolderViewItem*>(cone_owner));

    // The object only sends its contents when asked: ask again when they changed,
    // the same checks the Content tab of the build floater does
    const F32 OBJECT_CHECK_SECONDS = 0.5f;
    if (leftIsObject() && !mObjectRequestPending && mObjectCheckTimer.getElapsedTimeF32() > OBJECT_CHECK_SECONDS)
    {
        mObjectCheckTimer.reset();
        if (LLViewerObject* object = gObjectList.findObject(mObjectID))
        {
            LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(object);
            if (object->isInventoryDirty()
                || (node && node->mValid && node->mInventorySerial != object->getInventorySerial()))
            {
                mObjectRequestPending = true;
                requestVOInventory();
            }
        }
    }
    // Differences in color: recomputed at most a few times per second while the inventory changes
    const F32 MARKS_CHECK_SECONDS = 0.25f;
    if (mMarksDirty && mMarksTimer.getElapsedTimeF32() > MARKS_CHECK_SECONDS)
    {
        updateMarks();
    }
    // Rows are rebuilt when the inventory changes: mark them again every frame
    applyMarks(true);

    LLFloater::draw();
}

// static
void KokuaFloaterCompareFolders::fillContents(const LLUUID& folder_id, contents_map_t& contents, bool& complete)
{
    if (!gInventory.isCategoryComplete(folder_id))
    {
        complete = false;
    }
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(folder_id, cats, items);
    if (items)
    {
        for (const LLPointer<LLViewerInventoryItem>& item : *items)
        {
            contents.emplace(getCompareKey(item), item.get());
        }
    }
    if (cats)
    {
        for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
        {
            contents.emplace(getCompareKey(cat), cat.get());
        }
    }
}

void KokuaFloaterCompareFolders::markDifferences(contents_map_t contents[2], bool recurse, bool& complete)
{
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        const S32 other = (side == LEFT) ? RIGHT : LEFT;
        for (auto it = contents[side].begin(); it != contents[side].end(); )
        {
            // Objects with the same key on both sides pair up in order; the ones left over are differences
            auto range = contents[side].equal_range(it->first);
            auto other_range = contents[other].equal_range(it->first);
            auto other_it = other_range.first;
            for (auto obj_it = range.first; obj_it != range.second; ++obj_it)
            {
                if (other_it == other_range.second)
                {
                    mMarked[side].insert(obj_it->second->getUUID());
                    continue;
                }
                // Folders on both sides: compare inside them too (once, from the left)
                if (recurse && side == LEFT && obj_it->second->getType() == LLAssetType::AT_CATEGORY
                    && other_it->second->getType() == LLAssetType::AT_CATEGORY)
                {
                    contents_map_t inside[2];
                    fillContents(obj_it->second->getUUID(), inside[LEFT], complete);
                    fillContents(other_it->second->getUUID(), inside[RIGHT], complete);
                    markDifferences(inside, true, complete);
                }
                ++other_it;
            }
            it = range.second;
        }
    }
}

void KokuaFloaterCompareFolders::updateMarks()
{
    mMarksDirty = false;
    mMarksTimer.reset();
    applyMarks(false);
    const bool object_marks = !mMarked[LEFT].empty() && leftIsObject();
    mMarked[LEFT].clear();
    mMarked[RIGHT].clear();
    mMarkedParents[LEFT].clear();
    mMarkedParents[RIGHT].clear();
    if ((mPanel[LEFT] || leftIsObject()) && mPanel[RIGHT])
    {
        contents_map_t contents[2];
        bool complete = true;
        LLInventoryObject::object_list_t object_contents;  // keeps the object's items alive while comparing
        if (leftIsObject())
        {
            if (LLViewerObject* object = gObjectList.findObject(mObjectID))
            {
                object->getInventoryContents(object_contents);
                for (const LLPointer<LLInventoryObject>& inv : object_contents)
                {
                    if (inv && inv->getType() != LLAssetType::AT_CATEGORY)
                    {
                        contents[LEFT].emplace(getCompareKey(inv), inv.get());
                    }
                }
            }
        }
        else
        {
            fillContents(mFolderID[LEFT], contents[LEFT], complete);
        }
        fillContents(mFolderID[RIGHT], contents[RIGHT], complete);
        markDifferences(contents, !leftIsObject(), complete);

        // The folders above each difference, up to the side's folder, show that something inside differs
        for (S32 side = LEFT; side <= RIGHT; ++side)
        {
            if (side == LEFT && leftIsObject())
            {
                continue;
            }
            for (const LLUUID& id : mMarked[side])
            {
                const LLInventoryObject* obj = gInventory.getObject(id);
                LLUUID parent_id = obj ? obj->getParentUUID() : LLUUID::null;
                while (parent_id.notNull() && parent_id != mFolderID[side]
                       && mMarkedParents[side].insert(parent_id).second)
                {
                    const LLViewerInventoryCategory* cat = gInventory.getCategory(parent_id);
                    parent_id = cat ? cat->getParentUUID() : LLUUID::null;
                }
            }
        }
    }
    if (leftIsObject() && (object_marks || !mMarked[LEFT].empty()))
    {
        refreshObjectList();
    }
    applyMarks(true);
}

void KokuaFloaterCompareFolders::applyMarks(bool marked)
{
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        if (!mPanel[side])
        {
            continue;
        }
        for (const LLUUID& id : mMarkedParents[side])
        {
            if (LLFolderViewItem* row = mPanel[side]->getItemByID(id))
            {
                row->setMarkLevel(marked ? LLFolderViewItem::MARK_CONTAINS : LLFolderViewItem::MARK_NONE);
            }
        }
        for (const LLUUID& id : mMarked[side])
        {
            if (LLFolderViewItem* row = mPanel[side]->getItemByID(id))
            {
                row->setMarkLevel(marked ? LLFolderViewItem::MARK_DIFFERS : LLFolderViewItem::MARK_NONE);
            }
        }
    }
}

void KokuaFloaterCompareFolders::onOpen(const LLSD& key)
{
    if (key.isUUID() && key.asUUID().notNull())
    {
        setFolder(LEFT, key.asUUID());
    }
    else if (key.isMap() && key.has("left") && key.has("right"))
    {
        // Two folders selected in the inventory: one on each side
        setFolder(LEFT, key["left"].asUUID());
        setFolder(RIGHT, key["right"].asUUID());
    }
    else if (key.isMap() && key.has("object_id"))
    {
        setObject(key["object_id"].asUUID());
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
bool KokuaFloaterCompareFolders::isFolderPairSelected(LLInventoryPanel* panel)
{
    if (!panel || !panel->getRootFolder())
    {
        return false;
    }
    const std::set<LLFolderViewItem*>& selected = panel->getRootFolder()->getSelectionList();
    if (selected.size() != 2)
    {
        return false;
    }
    for (LLFolderViewItem* view_item : selected)
    {
        LLFolderViewModelItemInventory* model = static_cast<LLFolderViewModelItemInventory*>(view_item->getViewModelItem());
        if (!model || !gInventory.getCategory(model->getUUID()) || !isValidFolder(model->getUUID()))
        {
            return false;
        }
    }
    return true;
}

// static
void KokuaFloaterCompareFolders::showFolderPair(LLFolderView* root)
{
    if (!root)
    {
        return;
    }
    const std::set<LLFolderViewItem*>& selected = root->getSelectionList();
    if (selected.size() != 2)
    {
        return;
    }
    // The one shown higher in the list goes on the left
    std::vector<std::pair<S32, LLUUID> > folders;
    for (LLFolderViewItem* view_item : selected)
    {
        LLFolderViewModelItemInventory* model = static_cast<LLFolderViewModelItemInventory*>(view_item->getViewModelItem());
        if (!model || !gInventory.getCategory(model->getUUID()) || !isValidFolder(model->getUUID()))
        {
            return;
        }
        LLRect rect;
        view_item->localRectToOtherView(view_item->getLocalRect(), &rect, root);
        folders.emplace_back(-rect.mTop, model->getUUID());
    }
    std::sort(folders.begin(), folders.end());
    LLFloaterReg::showInstance("kokua_compare_folders", LLSD().with("left", folders[0].second).with("right", folders[1].second));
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

    if (side == LEFT)
    {
        clearObject();
        mConeOwner = LLHandle<LLView>();
        mConeTaskPanel = LLHandle<LLPanel>();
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
    mMarksDirty = true;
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
        if (!mPanel[side] && !(side == LEFT && leftIsObject()) && mPlaceholder[side]->pointInView(local_x, local_y))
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
        if (side == LEFT)
        {
            // Point the cone to the folder in the inventory window it was dragged from
            // (the top one); no cone when it is not shown there.
            LLInventoryPanel* inventory = LLInventoryPanel::getActiveInventoryPanel(false);
            LLFolderViewItem* row = inventory ? inventory->getItemByID(obj->getUUID()) : nullptr;
            if (row)
            {
                setConeOwner(row);
            }
        }
    }
    return true;
}

void KokuaFloaterCompareFolders::updateButtons()
{
    const bool left_ready = leftIsObject() || mPanel[LEFT];
    const bool left_selected = leftIsObject() ? (mObjectList->getFirstSelected() != nullptr)
                                              : (mPanel[LEFT] && !mPanel[LEFT]->getRootFolder()->getSelectionList().empty());
    bool can_transfer = left_ready && mPanel[RIGHT];
    getChildView("to_right_btn")->setEnabled(can_transfer && left_selected);
    getChildView("to_left_btn")->setEnabled(can_transfer && !mPanel[RIGHT]->getRootFolder()->getSelectionList().empty());
    getChildView("select_diff_btn")->setEnabled(can_transfer);
    // An object's contents can only be on the left
    getChildView("swap_btn")->setEnabled(!leftIsObject() && (mPanel[LEFT] || mPanel[RIGHT]));
}

void KokuaFloaterCompareFolders::onSwapSides()
{
    if (leftIsObject())
    {
        return;
    }
    const LLUUID left_id = mPanel[LEFT] ? mFolderID[LEFT] : LLUUID::null;
    const LLUUID right_id = mPanel[RIGHT] ? mFolderID[RIGHT] : LLUUID::null;
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        if (mPanel[side])
        {
            mPanel[side]->die();
            mPanel[side] = nullptr;
        }
        mFolderID[side].setNull();
        mHeader[side]->setText(getString("drop_header"));
        mHeader[side]->setToolTip(getString("drop_tooltip"));
        mDropHint[side]->setVisible(true);
    }
    // The cone points to the folder that opened the floater, which is no longer on the left
    mConeOwner = LLHandle<LLView>();
    mConeTaskPanel = LLHandle<LLPanel>();
    if (right_id.notNull())
    {
        setFolder(LEFT, right_id);
    }
    if (left_id.notNull())
    {
        setFolder(RIGHT, left_id);
    }
    mMarksDirty = true;
    updateButtons();
}

void KokuaFloaterCompareFolders::onTransfer(ESide from)
{
    if (leftIsObject())
    {
        onTransferObject(from);
        return;
    }
    ESide to = (from == LEFT) ? RIGHT : LEFT;
    if (!mPanel[from] || !mPanel[to] || !isValidFolder(mFolderID[to]))
    {
        return;
    }

    mTransferMove = (mModeRadio->getSelectedIndex() == 1);
    mTransferDone = 0;
    mTransferSkipped = 0;

    // Collect the ids first: moving items rebuilds the views of the selection
    std::set<LLUUID> selected;
    for (LLFolderViewItem* view_item : mPanel[from]->getRootFolder()->getSelectionList())
    {
        LLFolderViewModelItemInventory* model_item = static_cast<LLFolderViewModelItemInventory*>(view_item->getViewModelItem());
        if (model_item)
        {
            selected.insert(model_item->getUUID());
        }
    }

    // Group them by the path of their folder below the side's folder; leave out what goes
    // with a selected folder anyway
    std::map<std::vector<std::string>, uuid_vec_t> groups;
    for (const LLUUID& id : selected)
    {
        bool inside_selected = false;
        for (const LLUUID& other : selected)
        {
            if (other != id && gInventory.isObjectDescendentOf(id, other))
            {
                inside_selected = true;
                break;
            }
        }
        if (inside_selected)
        {
            continue;
        }
        std::vector<std::string> names;
        if (!getRelativePath(id, mFolderID[from], names))
        {
            names.clear();
        }
        groups[names].push_back(id);
    }

    LLHandle<LLFloater> handle = getHandle();
    const bool move = mTransferMove;
    for (const auto& group : groups)
    {
        const uuid_vec_t ids = group.second;
        ensureFolderPath(mFolderID[to], group.first, 0, [handle, ids, move](const LLUUID& dest_id)
        {
            KokuaFloaterCompareFolders* self = static_cast<KokuaFloaterCompareFolders*>(handle.get());
            if (!self)
            {
                return;
            }
            if (dest_id.isNull())
            {
                self->mTransferSkipped += (S32)ids.size();
                self->updateTransferStatus();
                return;
            }
            self->transferIds(ids, dest_id, move);
        });
    }
    updateTransferStatus();
}

void KokuaFloaterCompareFolders::updateTransferStatus()
{
    LLStringUtil::format_map_t args;
    args["[DONE]"] = llformat("%d", mTransferDone);
    args["[SKIPPED]"] = llformat("%d", mTransferSkipped);
    mStatusText->setText(getString(mTransferMove ? "moved_status" : "copied_status", args));
    updateButtons();
}

// static
bool KokuaFloaterCompareFolders::getRelativePath(const LLUUID& id, const LLUUID& base, std::vector<std::string>& names)
{
    const LLInventoryObject* obj = gInventory.getObject(id);
    if (!obj)
    {
        return false;
    }
    LLUUID parent_id = obj->getParentUUID();
    while (parent_id.notNull() && parent_id != base)
    {
        const LLViewerInventoryCategory* cat = gInventory.getCategory(parent_id);
        if (!cat)
        {
            return false;
        }
        names.insert(names.begin(), cat->getName());
        parent_id = cat->getParentUUID();
    }
    return parent_id == base;
}

// static
LLUUID KokuaFloaterCompareFolders::findChildFolder(const LLUUID& parent_id, const std::string& name)
{
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(parent_id, cats, items);
    if (cats)
    {
        for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
        {
            if (cat->getName() == name)
            {
                return cat->getUUID();
            }
        }
    }
    return LLUUID::null;
}

void KokuaFloaterCompareFolders::ensureFolderPath(const LLUUID& base, const std::vector<std::string>& names, size_t index,
                                                  std::function<void(const LLUUID&)> done)
{
    if (base.isNull() || index == names.size())
    {
        done(base);
        return;
    }
    auto next = [this, names, index, done](const LLUUID& folder_id)
    {
        ensureFolderPath(folder_id, names, index + 1, done);
    };
    const LLUUID existing = findChildFolder(base, names[index]);
    if (existing.notNull())
    {
        next(existing);
        return;
    }

    // Several transfers can need the same new folder: create it once
    const auto key = std::make_pair(base, names[index]);
    const bool already_creating = (mCreating.find(key) != mCreating.end());
    mCreating[key].push_back(next);
    if (already_creating)
    {
        return;
    }
    LLHandle<LLFloater> handle = getHandle();
    gInventory.createNewCategory(base, LLFolderType::FT_NONE, names[index], [handle, key](const LLUUID& new_id)
    {
        KokuaFloaterCompareFolders* self = static_cast<KokuaFloaterCompareFolders*>(handle.get());
        if (!self)
        {
            return;
        }
        auto it = self->mCreating.find(key);
        if (it == self->mCreating.end())
        {
            return;
        }
        std::vector<std::function<void(const LLUUID&)> > waiting;
        waiting.swap(it->second);
        self->mCreating.erase(it);
        for (auto& callback : waiting)
        {
            callback(new_id);
        }
    });
}

void KokuaFloaterCompareFolders::transferIds(const uuid_vec_t& ids, const LLUUID& dest_id, bool move)
{
    KokuaInventoryUndo::Scope undo_scope;   // one step to undo per destination folder
    LLViewerInventoryCategory* dest_cat = gInventory.getCategory(dest_id);
    if (!dest_cat || !isValidFolder(dest_id))
    {
        mTransferSkipped += (S32)ids.size();
        updateTransferStatus();
        return;
    }
    S32 done = 0;
    S32 skipped = 0;

    for (const LLUUID& id : ids)
    {
#if 0
//MK
        // Like Paste in the inventory: nothing comes out of a folder locked by RLV into an unlocked one
        if (gRRenabled && !move)
        {
            const LLInventoryObject* obj = gInventory.getObject(id);
            if (obj && !gAgent.mRRInterface.isFolderLocked(dest_cat)
                && gAgent.mRRInterface.isFolderLocked(gInventory.getCategory(obj->getParentUUID())))
            {
                ++skipped;
                continue;
            }
        }
//mk
#endif
        if (LLViewerInventoryItem* item = gInventory.getItem(id))
        {
            if (item->getParentUUID() == dest_id)
            {
                ++skipped;
            }
            else if (move)
            {
                gInventory.changeItemParent(item, dest_id, false);
                // The move can be refused (RLV folder locks): count only what really moved
                if (item->getParentUUID() == dest_id)
                {
                    ++done;
                }
                else
                {
                    ++skipped;
                }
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
                if (cat->getParentUUID() == dest_id)
                {
                    ++done;
                }
                else
                {
                    ++skipped;
                }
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

    mTransferDone += done;
    mTransferSkipped += skipped;
    updateTransferStatus();
}

// static
std::string KokuaFloaterCompareFolders::getCompareKey(const LLInventoryObject* obj)
{
    if (obj->getIsLinkType())
    {
        return "link:" + obj->getLinkedUUID().asString();
    }
    if (obj->getType() == LLAssetType::AT_CATEGORY)
    {
        return "folder:" + obj->getName();
    }
    return llformat("%d:", (S32)obj->getType()) + obj->getName();
}

// static
void KokuaFloaterCompareFolders::collectContents(const LLUUID& folder_id, const std::string& prefix,
                                                 std::vector<std::string>& keys, bool& complete)
{
    if (!gInventory.isCategoryComplete(folder_id))
    {
        complete = false;
    }
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(folder_id, cats, items);
    if (items)
    {
        for (const LLPointer<LLViewerInventoryItem>& item : *items)
        {
            keys.push_back(prefix + getCompareKey(item));
        }
    }
    if (cats)
    {
        for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
        {
            std::string key = prefix + getCompareKey(cat);
            keys.push_back(key);
            collectContents(cat->getUUID(), key + "/", keys, complete);
        }
    }
}

void KokuaFloaterCompareFolders::onSelectDifferences()
{
    if (!(mPanel[LEFT] || leftIsObject()) || !mPanel[RIGHT])
    {
        return;
    }

    // First level of each side: compare key -> objects with that key
    std::multimap<std::string, LLInventoryObject*> contents[2];
    bool complete = true;
    LLInventoryObject::object_list_t object_contents;  // keeps the object's items alive while comparing
    if (leftIsObject())
    {
        if (LLViewerObject* object = gObjectList.findObject(mObjectID))
        {
            object->getInventoryContents(object_contents);
            for (const LLPointer<LLInventoryObject>& inv : object_contents)
            {
                if (inv && inv->getType() != LLAssetType::AT_CATEGORY)
                {
                    contents[LEFT].emplace(getCompareKey(inv), inv.get());
                }
            }
        }
    }
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        if (side == LEFT && leftIsObject())
        {
            continue;
        }
        if (!gInventory.isCategoryComplete(mFolderID[side]))
        {
            complete = false;
        }
        LLInventoryModel::cat_array_t* cats;
        LLInventoryModel::item_array_t* items;
        gInventory.getDirectDescendentsOf(mFolderID[side], cats, items);
        if (items)
        {
            for (const LLPointer<LLViewerInventoryItem>& item : *items)
            {
                contents[side].emplace(getCompareKey(item), item.get());
            }
        }
        if (cats)
        {
            for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
            {
                contents[side].emplace(getCompareKey(cat), cat.get());
            }
        }
    }

    S32 only_count[2] = { 0, 0 };
    S32 differing_folders = 0;
    for (S32 side = LEFT; side <= RIGHT; ++side)
    {
        const S32 other = (side == LEFT) ? RIGHT : LEFT;
        const bool object_side = (side == LEFT && leftIsObject());
        uuid_vec_t object_selection;
        LLFolderView* root = object_side ? nullptr : mPanel[side]->getRootFolder();
        if (object_side)
        {
            mObjectList->deselectAllItems(true);
        }
        else
        {
            root->clearSelection();
        }

        for (auto it = contents[side].begin(); it != contents[side].end(); )
        {
            // Objects with the same key on both sides pair up; the ones left over are differences
            const std::string& key = it->first;
            auto range = contents[side].equal_range(key);
            size_t here = std::distance(range.first, range.second);
            size_t there = contents[other].count(key);
            size_t index = 0;
            for (auto obj_it = range.first; obj_it != range.second; ++obj_it, ++index)
            {
                if (index < there)
                {
                    continue;
                }
                if (object_side)
                {
                    object_selection.push_back(obj_it->second->getUUID());
                }
                else if (LLFolderViewItem* view_item = mPanel[side]->getItemByID(obj_it->second->getUUID()))
                {
                    root->changeSelection(view_item, true);
                }
                ++only_count[side];
            }

            // A folder on both sides may still differ inside; count it once, from the left
            if (side == LEFT && here == 1 && there == 1 && range.first->second->getType() == LLAssetType::AT_CATEGORY)
            {
                std::vector<std::string> keys[2];
                collectContents(range.first->second->getUUID(), std::string(), keys[LEFT], complete);
                collectContents(contents[RIGHT].find(key)->second->getUUID(), std::string(), keys[RIGHT], complete);
                std::sort(keys[LEFT].begin(), keys[LEFT].end());
                std::sort(keys[RIGHT].begin(), keys[RIGHT].end());
                if (keys[LEFT] != keys[RIGHT])
                {
                    ++differing_folders;
                }
            }
            it = range.second;
        }
        if (object_side)
        {
            mObjectList->selectMultiple(object_selection);
        }
    }

    LLStringUtil::format_map_t args;
    args["[LEFT]"] = llformat("%d", only_count[LEFT]);
    args["[RIGHT]"] = llformat("%d", only_count[RIGHT]);
    args["[FOLDERS]"] = llformat("%d", differing_folders);
    std::string status = getString("differences_status", args);
    if (!complete)
    {
        status += " " + getString("still_loading");
    }
    mStatusText->setText(status);
    mStatusText->setToolTip(status);
    updateButtons();
}

void KokuaFloaterCompareFolders::setObject(const LLUUID& object_id)
{
    LLViewerObject* object = gObjectList.findObject(object_id);
    if (!object)
    {
        return;
    }
    if (mPanel[LEFT])
    {
        mPanel[LEFT]->die();
        mPanel[LEFT] = nullptr;
    }
    mFolderID[LEFT].setNull();
    mObjectID = object_id;
    mConeOwner = LLHandle<LLView>();
    mConeTaskPanel = LLHandle<LLPanel>();

    removeVOInventoryListener();
    registerVOInventoryListener(object, nullptr);
    mObjectRequestPending = true;
    requestVOInventory();

    std::string name;
    if (LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(object))
    {
        name = node->mName;
    }
    LLStringUtil::format_map_t args;
    args["[NAME]"] = name;
    const std::string header = getString("object_header", args);
    mHeader[LEFT]->setText(header);
    mHeader[LEFT]->setToolTip(header);
    mDropHint[LEFT]->setVisible(false);
    mObjectList->setVisible(true);
    mStatusText->setText(LLStringUtil::null);
    refreshObjectList();
}

void KokuaFloaterCompareFolders::clearObject()
{
    if (!leftIsObject())
    {
        return;
    }
    removeVOInventoryListener();
    mObjectID.setNull();
    mObjectRequestPending = false;
    mObjectList->deleteAllItems();
    mObjectList->setVisible(false);
}

void KokuaFloaterCompareFolders::inventoryChanged(LLViewerObject* object, LLInventoryObject::object_list_t* inventory,
                                                  S32 serial_num, void* user_data)
{
    mObjectRequestPending = false;
    refreshObjectList();
    mMarksDirty = true;
}

void KokuaFloaterCompareFolders::refreshObjectList()
{
    LLViewerObject* object = gObjectList.findObject(mObjectID);
    if (!object)
    {
        return;
    }
    // Keep the selection across refreshes: the object sends its whole contents after every change
    uuid_vec_t selected;
    for (LLScrollListItem* item : mObjectList->getAllSelected())
    {
        selected.push_back(item->getValue().asUUID());
    }

    mObjectList->deleteAllItems();
    LLInventoryObject::object_list_t contents;
    object->getInventoryContents(contents);
    for (const LLPointer<LLInventoryObject>& inv : contents)
    {
        if (inv && inv->getType() != LLAssetType::AT_CATEGORY)
        {
            LLSD row;
            row["id"] = inv->getUUID();
            row["columns"][0]["column"] = "name";
            row["columns"][0]["value"] = inv->getName();
            if (mMarked[LEFT].count(inv->getUUID()))
            {
                row["columns"][0]["color"] = LLUIColorTable::instance().getColor("InventoryMarkedColor").get().getValue();
            }
            mObjectList->addElement(row);
        }
    }
    mObjectList->sortByColumn("name", true);
    mObjectList->selectMultiple(selected);
    updateButtons();
}

void KokuaFloaterCompareFolders::onTransferObject(ESide from)
{
    LLViewerObject* object = gObjectList.findObject(mObjectID);
    if (!object || !mPanel[RIGHT])
    {
        mStatusText->setText(getString("object_gone"));
        return;
    }
    const LLUUID dest_id = mFolderID[RIGHT];
    const bool move = (mModeRadio->getSelectedIndex() == 1);
    S32 done = 0;
    S32 skipped = 0;

    if (from == LEFT)
    {
        // Object -> inventory folder. The server copies copyable items and moves the others.
        uuid_vec_t ids;
        for (LLScrollListItem* row : mObjectList->getAllSelected())
        {
            ids.push_back(row->getValue().asUUID());
        }
        for (const LLUUID& id : ids)
        {
            LLViewerInventoryItem* item = dynamic_cast<LLViewerInventoryItem*>(object->getInventoryObject(id));
            if (!item)
            {
                ++skipped;
                continue;
            }
            const bool copyable = item->getPermissions().allowCopyBy(gAgent.getID());
            object->moveInventory(dest_id, id);
            if (move && copyable && object->permModify())
            {
                // Never remove before the copy is safe in the inventory: wait for it (see changed())
                mPendingMoves[id] = std::make_pair(dest_id, item->getName());
                mPendingMovesObjectID = mObjectID;
            }
            ++done;
        }
    }
    else
    {
        // Inventory folder -> object. Needs permission to modify the object.
        if (!object->permModify())
        {
            mStatusText->setText(getString("object_no_modify"));
            return;
        }
        uuid_vec_t ids;
        for (LLFolderViewItem* view_item : mPanel[RIGHT]->getRootFolder()->getSelectionList())
        {
            if (LLFolderViewModelItemInventory* model_item = static_cast<LLFolderViewModelItemInventory*>(view_item->getViewModelItem()))
            {
                ids.push_back(model_item->getUUID());
            }
        }
        const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
        for (const LLUUID& id : ids)
        {
            LLViewerInventoryItem* item = gInventory.getItem(id);
            // Folders and links cannot go into an object
            if (!item || item->getIsLinkType())
            {
                ++skipped;
                continue;
            }
            const bool copyable = item->getPermissions().allowCopyBy(gAgent.getID());
            if (item->getType() == LLAssetType::AT_LSL_TEXT)
            {
                LLToolDragAndDrop::dropScript(object, item, true, LLToolDragAndDrop::SOURCE_AGENT, gAgent.getID());
            }
            else
            {
                // No copy items move into the object by themselves
                LLToolDragAndDrop::dropInventory(object, item, LLToolDragAndDrop::SOURCE_AGENT, gAgent.getID());
            }
            if (move && copyable)
            {
                gInventory.changeItemParent(item, trash_id, false);
            }
            ++done;
        }
        gInventory.notifyObservers();
    }

    // The contents changed: get them again (draw() asks as soon as the object is dirty)
    if (done > 0)
    {
        object->dirtyInventory();
    }

    LLStringUtil::format_map_t args;
    args["[DONE]"] = llformat("%d", done);
    args["[SKIPPED]"] = llformat("%d", skipped);
    mStatusText->setText(getString(move ? "moved_status" : "copied_status", args));
}

void KokuaFloaterCompareFolders::changed(U32 mask)
{
    mMarksDirty = true;
    if (!(mask & LLInventoryObserver::ADD) || mPendingMoves.empty())
    {
        return;
    }
    LLViewerObject* object = gObjectList.findObject(mPendingMovesObjectID);
    if (!object)
    {
        mPendingMoves.clear();
        return;
    }
    bool removed = false;
    for (const LLUUID& added_id : gInventory.getAddedIDs())
    {
        LLViewerInventoryItem* added = gInventory.getItem(added_id);
        if (!added)
        {
            continue;
        }
        for (auto it = mPendingMoves.begin(); it != mPendingMoves.end(); ++it)
        {
            if (added->getParentUUID() == it->second.first && added->getName() == it->second.second)
            {
                object->removeInventory(it->first);
                mPendingMoves.erase(it);
                removed = true;
                break;
            }
        }
    }
    if (removed)
    {
        object->dirtyInventory();
    }
}
