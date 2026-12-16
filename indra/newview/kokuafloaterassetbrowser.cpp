/**
 * @file kokuafloaterassetbrowser.cpp
 * @author Kentron Katana, after Imprudence's Asset Browser
 * @brief Every texture in the inventory as a page of thumbnails, with its name and size
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "kokuafloaterassetbrowser.h"

#include "kokuaregextext.h"
#include "llfiltereditor.h"
#include "llfocusmgr.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorypanel.h"
#include "llfolderview.h"
#include "lllineeditor.h"
#include "llmenugl.h"
#include "llpanel.h"
#include "lltextbox.h"
#include "llthumbnailctrl.h"
#include "lltooldraganddrop.h"
#include "lluictrlfactory.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewermenu.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "llviewerwindow.h"
#include "llwindow.h"
//MK
#include "llagent.h" // RLV @viewtexture and @showinv
//mk

#include <boost/regex.hpp>

namespace
{
    const S32 THUMBNAIL_SIZE = 128;
    const S32 CELL_PAD = 4;
    const S32 TEXT_HEIGHT = 14;
    const S32 CELL_WIDTH = THUMBNAIL_SIZE + 2 * CELL_PAD;
    const S32 CELL_HEIGHT = THUMBNAIL_SIZE + 2 * TEXT_HEIGHT + 3 * CELL_PAD;

    enum ESortOrder
    {
        SORT_BY_NAME = 0,
        SORT_BY_DATE = 1    // newest first
    };
}

// One texture: its thumbnail, with its name and size below. The cell takes the mouse for its texture,
// as an inventory item does: click to select, drag to give or apply it, double click to open it.
class KokuaAssetBrowserCell : public LLPanel
{
public:
    KokuaAssetBrowserCell(KokuaFloaterAssetBrowser* floater, const LLRect& rect);

    void setAsset(const LLUUID& item_id, const LLUUID& asset_id, const std::string& name);
    const LLUUID& getItemID() const { return mItemID; }

    void draw() override;
    bool handleMouseDown(S32 x, S32 y, MASK mask) override;
    bool handleHover(S32 x, S32 y, MASK mask) override;
    bool handleMouseUp(S32 x, S32 y, MASK mask) override;
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override;
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override;

private:
    KokuaFloaterAssetBrowser*   mFloater;
    LLUUID                      mItemID;
    LLUUID                      mAssetID;
    LLThumbnailCtrl*            mThumbnail = nullptr;
    LLTextBox*                  mNameText = nullptr;
    LLTextBox*                  mSizeText = nullptr;
    S32                         mShownWidth = 0;
    S32                         mShownHeight = 0;
};

KokuaAssetBrowserCell::KokuaAssetBrowserCell(KokuaFloaterAssetBrowser* floater, const LLRect& rect)
:   LLPanel(),
    mFloater(floater)
{
    setRect(rect);
    setBackgroundColor(LLUIColorTable::instance().getColor("ScrollSelectedBGColor"));
    setBackgroundOpaque(true);

    LLThumbnailCtrl::Params thumbnail;
    thumbnail.name("thumbnail");
    thumbnail.rect(LLRect(CELL_PAD, rect.getHeight() - CELL_PAD,
                          CELL_PAD + THUMBNAIL_SIZE, rect.getHeight() - CELL_PAD - THUMBNAIL_SIZE));
    thumbnail.border_visible(true);
    thumbnail.interactable(false);
    thumbnail.show_loading(true);
    thumbnail.mouse_opaque(false);
    mThumbnail = LLUICtrlFactory::create<LLThumbnailCtrl>(thumbnail);
    mThumbnail->setInitImmediately(true);
    mThumbnail->setCheckerboard(true);
    addChild(mThumbnail);

    LLTextBox::Params text;
    text.font(LLFontGL::getFontSansSerifSmall());
    text.use_ellipses(true);
    text.mouse_opaque(false);
    text.h_pad(0);
    text.v_pad(0);
    S32 top = rect.getHeight() - 2 * CELL_PAD - THUMBNAIL_SIZE;
    text.name("name");
    text.rect(LLRect(CELL_PAD, top, CELL_PAD + THUMBNAIL_SIZE, top - TEXT_HEIGHT));
    mNameText = LLUICtrlFactory::create<LLTextBox>(text);
    addChild(mNameText);

    top -= TEXT_HEIGHT;
    text.name("size");
    text.rect(LLRect(CELL_PAD, top, CELL_PAD + THUMBNAIL_SIZE, top - TEXT_HEIGHT));
    text.text_color(LLUIColorTable::instance().getColor("LabelDisabledColor"));
    mSizeText = LLUICtrlFactory::create<LLTextBox>(text);
    addChild(mSizeText);
}

void KokuaAssetBrowserCell::setAsset(const LLUUID& item_id, const LLUUID& asset_id, const std::string& name)
{
    mItemID = item_id;
    mNameText->setText(name);
    setToolTip(name);
    if (asset_id != mAssetID)
    {
        mAssetID = asset_id;
        mThumbnail->setValue(asset_id);
        mSizeText->setText(LLStringUtil::null);
        mShownWidth = mShownHeight = 0;
    }
}

void KokuaAssetBrowserCell::draw()
{
    // The size is known once the texture has been decoded
    LLViewerFetchedTexture* texture = LLViewerTextureManager::findFetchedTexture(mAssetID, TEX_LIST_STANDARD);
    if (texture && texture->getFullWidth() > 0 &&
        (texture->getFullWidth() != mShownWidth || texture->getFullHeight() != mShownHeight))
    {
        mShownWidth = texture->getFullWidth();
        mShownHeight = texture->getFullHeight();
        mSizeText->setText(llformat("%d x %d", mShownWidth, mShownHeight));
    }

    setBackgroundVisible(mItemID.notNull() && mItemID == mFloater->getSelectedItem());
    LLPanel::draw();
}

bool KokuaAssetBrowserCell::handleMouseDown(S32 x, S32 y, MASK mask)
{
    mFloater->selectItem(mItemID);
    gFocusMgr.setMouseCapture(this);
    S32 screen_x;
    S32 screen_y;
    localPointToScreen(x, y, &screen_x, &screen_y);
    LLToolDragAndDrop::getInstance()->setDragStart(screen_x, screen_y);
    return true;
}

bool KokuaAssetBrowserCell::handleHover(S32 x, S32 y, MASK mask)
{
    if (hasMouseCapture())
    {
        S32 screen_x;
        S32 screen_y;
        localPointToScreen(x, y, &screen_x, &screen_y);
        if (LLToolDragAndDrop::getInstance()->isOverThreshold(screen_x, screen_y) && gInventory.getItem(mItemID))
        {
            gFocusMgr.setMouseCapture(nullptr);
            LLToolDragAndDrop::getInstance()->beginDrag(DAD_TEXTURE, mItemID, LLToolDragAndDrop::SOURCE_AGENT);
            return LLToolDragAndDrop::getInstance()->handleHover(x, y, mask);
        }
    }
    return LLPanel::handleHover(x, y, mask);
}

bool KokuaAssetBrowserCell::handleMouseUp(S32 x, S32 y, MASK mask)
{
    if (hasMouseCapture())
    {
        gFocusMgr.setMouseCapture(nullptr);
        return true;
    }
    return LLPanel::handleMouseUp(x, y, mask);
}

bool KokuaAssetBrowserCell::handleDoubleClick(S32 x, S32 y, MASK mask)
{
    mFloater->openItem(mItemID);
    return true;
}

bool KokuaAssetBrowserCell::handleRightMouseDown(S32 x, S32 y, MASK mask)
{
    mFloater->selectItem(mItemID);
    mFloater->showContextMenu(this, x, y);
    return true;
}

KokuaFloaterAssetBrowser::KokuaFloaterAssetBrowser(const LLSD& key)
:   LLFloater(key)
{
    mCommitCallbackRegistrar.add("AssetBrowser.Previous", boost::bind(&KokuaFloaterAssetBrowser::onClickPrevious, this));
    mCommitCallbackRegistrar.add("AssetBrowser.Next", boost::bind(&KokuaFloaterAssetBrowser::onClickNext, this));
    mCommitCallbackRegistrar.add("AssetBrowser.Refresh", [this](LLUICtrl*, const LLSD&)
    {
        collectTextures();
        applyFilter();
        showPage();
    });
    mCommitCallbackRegistrar.add("AssetBrowser.Filter", boost::bind(&KokuaFloaterAssetBrowser::onFilterChanged, this));
    mCommitCallbackRegistrar.add("AssetBrowser.Folders", boost::bind(&KokuaFloaterAssetBrowser::showFolders, this));
    mCommitCallbackRegistrar.add("AssetBrowser.UpFolder", boost::bind(&KokuaFloaterAssetBrowser::onClickUpFolder, this));
}

KokuaFloaterAssetBrowser::~KokuaFloaterAssetBrowser()
{
    if (LLContextMenu* menu = mContextMenu.get())
    {
        menu->die();
    }
}

bool KokuaFloaterAssetBrowser::postBuild()
{
    mFilterEditor = getChild<LLFilterEditor>("filter");
    mFilterEditor->setCommitCallback(boost::bind(&KokuaFloaterAssetBrowser::onFilterChanged, this));
    mGrid = getChild<LLPanel>("grid");
    mPageText = getChild<LLTextBox>("page_text");
    mFolders = getChild<LLInventoryPanel>("folders");
    mFolders->setShowFolderState(LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
    mFolders->getRootFolder()->setAutoSelectOverride(true);
    mFolders->setSelectCallback(boost::bind(&KokuaFloaterAssetBrowser::onFolderSelected, this, _1, _2));
    showFolders();
    return true;
}

void KokuaFloaterAssetBrowser::onOpen(const LLSD& key)
{
//MK
    // RLV @viewtexture: no texture thumbnails either; @showinv: no inventory either
    if (gRRenabled && (gAgent.mRRInterface.mContainsViewTexture || gAgent.mRRInterface.mContainsShowinv))
    {
        closeFloater();
        return;
    }
//mk
    collectTextures();
    applyFilter();
    layoutCells();
    showPage();
}

void KokuaFloaterAssetBrowser::draw()
{
//MK
    // RLV @viewtexture or @showinv arrived while the window was open
    if (gRRenabled && (gAgent.mRRInterface.mContainsViewTexture || gAgent.mRRInterface.mContainsShowinv))
    {
        closeFloater();
        return;
    }
//mk
    // The bar between the folders and the thumbnails, or the Folders button, changed the grid's size
    if (mGrid && mGrid->getRect().getWidth() != mGridWidth)
    {
        mGridWidth = mGrid->getRect().getWidth();
        layoutCells();
        showPage();
    }
    LLFloater::draw();
}

void KokuaFloaterAssetBrowser::reshape(S32 width, S32 height, bool called_from_parent)
{
    LLFloater::reshape(width, height, called_from_parent);
    if (mGrid)
    {
        layoutCells();
        showPage();
    }
}

void KokuaFloaterAssetBrowser::collectTextures()
{
    static LLCachedControl<bool> include_trash(gSavedSettings, "KokuaAssetBrowserTrash", false);

    mAll.clear();
    mShown.clear();
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLIsType is_texture(LLAssetType::AT_TEXTURE);
    gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items,
                                    include_trash ? LLInventoryModel::INCLUDE_TRASH : LLInventoryModel::EXCLUDE_TRASH,
                                    is_texture);
    mAll.reserve(items.size());
    for (const LLViewerInventoryItem* item : items)
    {
        Asset asset;
        asset.mItemID = item->getUUID();
        asset.mAssetID = item->getAssetUUID();
        asset.mName = item->getName();
        asset.mDate = item->getCreationDate();
        mAll.push_back(asset);
    }
}

void KokuaFloaterAssetBrowser::applyFilter()
{
    static LLCachedControl<bool> use_regex(gSavedSettings, "KokuaAssetBrowserRegex", false);
    static LLCachedControl<S32> sort_order(gSavedSettings, "KokuaAssetBrowserSort", SORT_BY_NAME);

    const std::string filter = mFilterEditor->getText();
    KokuaRegex::EState state = KokuaRegex::STATE_OK;
    std::string error;
    boost::wregex regex;
    bool by_regex = false;
    if (use_regex && !filter.empty())
    {
        try
        {
            regex.assign(KokuaRegex::toWide(filter), boost::wregex::perl | boost::wregex::icase);
            by_regex = true;
        }
        catch (const boost::regex_error& e)
        {
            // An invalid pattern filters nothing, as an empty one
            state = KokuaRegex::STATE_INVALID;
            error = e.what();
        }
    }
    std::string upper_filter = use_regex ? LLStringUtil::null : filter;
    LLStringUtil::toUpper(upper_filter);

    mShown.clear();
    for (const Asset& asset : mAll)
    {
        if (mFolder.notNull() && !gInventory.isObjectDescendentOf(asset.mItemID, mFolder))
        {
            continue;
        }
        bool shown = true;
        if (by_regex)
        {
            try
            {
                shown = boost::regex_search(KokuaRegex::toWide(asset.mName), regex);
            }
            catch (const std::runtime_error&)
            {
                // boost gave up on this name
                shown = false;
                state = KokuaRegex::STATE_TOO_COMPLEX;
            }
        }
        else if (!upper_filter.empty())
        {
            std::string upper_name = asset.mName;
            LLStringUtil::toUpper(upper_name);
            shown = upper_name.find(upper_filter) != std::string::npos;
        }
        if (shown)
        {
            mShown.push_back(&asset);
        }
    }

    if (sort_order == SORT_BY_DATE)
    {
        std::stable_sort(mShown.begin(), mShown.end(), [](const Asset* a, const Asset* b)
        {
            return a->mDate > b->mDate;
        });
    }
    else
    {
        std::stable_sort(mShown.begin(), mShown.end(), [](const Asset* a, const Asset* b)
        {
            return LLStringUtil::compareDict(a->mName, b->mName) < 0;
        });
    }

    updateRegexState(state, error);
}

void KokuaFloaterAssetBrowser::layoutCells()
{
    const LLRect grid = mGrid->getLocalRect();
    const S32 columns = llmax(1, grid.getWidth() / CELL_WIDTH);
    const S32 rows = llmax(1, grid.getHeight() / CELL_HEIGHT);
    if (columns == mColumns && rows == mRows)
    {
        return;
    }

    // Keep the first texture of the page on the new page
    const size_t first = mCells.empty() ? 0 : (size_t)mPage * mCells.size();
    for (KokuaAssetBrowserCell* cell : mCells)
    {
        mGrid->removeChild(cell);
        delete cell;
    }
    mCells.clear();

    mColumns = columns;
    mRows = rows;
    const S32 column_width = grid.getWidth() / columns;
    for (S32 row = 0; row < rows; ++row)
    {
        for (S32 column = 0; column < columns; ++column)
        {
            const S32 left = column * column_width + (column_width - CELL_WIDTH) / 2;
            const S32 top = grid.getHeight() - row * CELL_HEIGHT;
            KokuaAssetBrowserCell* cell =
                new KokuaAssetBrowserCell(this, LLRect(left, top, left + CELL_WIDTH, top - CELL_HEIGHT));
            mGrid->addChild(cell);
            mCells.push_back(cell);
        }
    }
    mPage = (S32)(first / mCells.size());
}

void KokuaFloaterAssetBrowser::showPage()
{
    if (mCells.empty())
    {
        return;
    }
    const size_t per_page = mCells.size();
    const S32 pages = llmax(1, (S32)((mShown.size() + per_page - 1) / per_page));
    mPage = llclamp(mPage, 0, pages - 1);

    for (size_t i = 0; i < per_page; ++i)
    {
        const size_t index = (size_t)mPage * per_page + i;
        KokuaAssetBrowserCell* cell = mCells[i];
        if (index < mShown.size())
        {
            const Asset* asset = mShown[index];
            cell->setAsset(asset->mItemID, asset->mAssetID, asset->mName);
            cell->setVisible(true);
        }
        else
        {
            cell->setVisible(false);
        }
    }

    LLStringUtil::format_map_t args;
    args["[PAGE]"] = llformat("%d", mPage + 1);
    args["[PAGES]"] = llformat("%d", pages);
    args["[COUNT]"] = llformat("%d", (S32)mShown.size());
    const LLViewerInventoryCategory* folder = mFolder.notNull() ? gInventory.getCategory(mFolder) : nullptr;
    if (folder)
    {
        args["[FOLDER]"] = folder->getName();
    }
    mPageText->setText(getString(folder ? "page_text_folder" : "page_text", args));
    getChildView("previous")->setEnabled(mPage > 0);
    getChildView("up_folder")->setEnabled(mFolder.notNull());
    getChildView("next")->setEnabled(mPage < pages - 1);
}

// Red filter text for an invalid pattern, orange when boost gave up on some names, with the reason in the tooltip
void KokuaFloaterAssetBrowser::updateRegexState(KokuaRegex::EState state, const std::string& error)
{
    LLLineEditor* line_editor = mFilterEditor->findChild<LLLineEditor>("filter edit box");
    if (!line_editor)
    {
        return;
    }
    line_editor->setFgColor(KokuaRegex::stateColor(state, "TextFgColor"));
    line_editor->setToolTip(state == KokuaRegex::STATE_OK ? mFilterEditor->getToolTip()
                                                          : KokuaRegex::stateToolTip(state, error, getString("regex_too_complex")));
}

void KokuaFloaterAssetBrowser::onFilterChanged()
{
    // The folders show those with matching textures; a regular expression is for the thumbnails only
    static LLCachedControl<bool> use_regex(gSavedSettings, "KokuaAssetBrowserRegex", false);
    mFolders->setFilterSubString(use_regex ? LLStringUtil::null : mFilterEditor->getText());
    mPage = 0;
    applyFilter();
    showPage();
}

void KokuaFloaterAssetBrowser::showFolders()
{
    static LLCachedControl<bool> show_folders(gSavedSettings, "KokuaAssetBrowserFolders", true);
    getChildView("folders_panel")->setVisible(show_folders);
    // The folders need room; without them the window gets as narrow as the top row allows
    static const S32 MIN_WIDTH_FOLDERS = 700;
    static const S32 MIN_WIDTH_GRID_ONLY = 590;
    setResizeLimits(show_folders ? MIN_WIDTH_FOLDERS : MIN_WIDTH_GRID_ONLY, getMinHeight());
    if (getRect().getWidth() < getMinWidth())
    {
        reshape(getMinWidth(), getRect().getHeight());
    }
}

// The folder above, or every texture from a top folder; the folders follow, shown or not
void KokuaFloaterAssetBrowser::onClickUpFolder()
{
    const LLViewerInventoryCategory* folder = mFolder.notNull() ? gInventory.getCategory(mFolder) : nullptr;
    LLUUID parent = folder ? folder->getParentUUID() : LLUUID::null;
    if (parent == gInventory.getRootFolderID())
    {
        parent.setNull();
    }
    mFolder = parent;
    mPage = 0;
    if (mFolder.notNull())
    {
        mFolders->setSelection(mFolder, TAKE_FOCUS_NO);
    }
    else
    {
        mFolders->getRootFolder()->clearSelection();
    }
    applyFilter();
    showPage();
}

// A folder shows only its textures; a texture shows its folder, with it selected; nothing shows them all
void KokuaFloaterAssetBrowser::onFolderSelected(const std::deque<LLFolderViewItem*>& items, bool user_action)
{
    LLUUID folder;
    LLUUID item;
    if (!items.empty())
    {
        const LLUUID id = static_cast<LLFolderViewModelItemInventory*>(items.front()->getViewModelItem())->getUUID();
        if (id == gInventory.getRootFolderID())
        {
            // My Inventory: every texture
        }
        else if (gInventory.getCategory(id))
        {
            folder = id;
        }
        else if (const LLViewerInventoryItem* inv_item = gInventory.getItem(id))
        {
            folder = inv_item->getParentUUID();
            item = id;
        }
    }
    if (folder == mFolder && item.isNull())
    {
        return;
    }
    mFolder = folder;
    mPage = 0;
    applyFilter();
    if (item.notNull())
    {
        mSelectedItem = item;
        for (size_t i = 0; i < mShown.size(); ++i)
        {
            if (mShown[i]->mItemID == item && !mCells.empty())
            {
                mPage = (S32)(i / mCells.size());
                break;
            }
        }
    }
    showPage();
}

void KokuaFloaterAssetBrowser::onClickPrevious()
{
    --mPage;
    showPage();
}

void KokuaFloaterAssetBrowser::onClickNext()
{
    ++mPage;
    showPage();
}

void KokuaFloaterAssetBrowser::selectItem(const LLUUID& item_id)
{
    mSelectedItem = item_id;
}

void KokuaFloaterAssetBrowser::openItem(const LLUUID& item_id)
{
    if (const LLViewerInventoryItem* item = gInventory.getItem(item_id))
    {
        LLInvFVBridgeAction::doAction(item->getType(), item_id, &gInventory);
    }
}

void KokuaFloaterAssetBrowser::showContextMenu(LLView* cell, S32 x, S32 y)
{
    LLContextMenu* menu = mContextMenu.get();
    if (!menu)
    {
        LLUICtrl::CommitCallbackRegistry::ScopedRegistrar registrar;
        registrar.add("AssetBrowser.Action", boost::bind(&KokuaFloaterAssetBrowser::onMenuAction, this, _2));
        LLUICtrl::EnableCallbackRegistry::ScopedRegistrar enable_registrar;
        enable_registrar.add("AssetBrowser.Enable", boost::bind(&KokuaFloaterAssetBrowser::onMenuEnable, this, _2));
        menu = LLUICtrlFactory::getInstance()->createFromFile<LLContextMenu>(
            "menu_asset_browser.xml", LLMenuGL::sMenuContainer, LLViewerMenuHolderGL::child_registry_t::instance());
        if (!menu)
        {
            return;
        }
        mContextMenu = menu->getHandle();
    }
    menu->show(x, y);
    LLMenuGL::showPopup(cell, menu, x, y);
}

void KokuaFloaterAssetBrowser::onMenuAction(const LLSD& param)
{
    const LLViewerInventoryItem* item = gInventory.getItem(mSelectedItem);
    if (!item)
    {
        return;
    }
    const std::string action = param.asString();
    if (action == "open")
    {
        openItem(mSelectedItem);
    }
    else if (action == "show")
    {
        show_item_original(mSelectedItem);
    }
    else if (action == "copy_uuid")
    {
        // Only full permission textures give their UUID, as in the inventory
        const LLUUID& asset_id = item->getProtectedAssetUUID();
        if (asset_id.notNull())
        {
            gViewerWindow->getWindow()->copyTextToClipboard(utf8str_to_wstring(asset_id.asString()));
        }
    }
}

bool KokuaFloaterAssetBrowser::onMenuEnable(const LLSD& param)
{
    const LLViewerInventoryItem* item = gInventory.getItem(mSelectedItem);
    if (!item)
    {
        return false;
    }
    if (param.asString() == "copy_uuid")
    {
        return item->getProtectedAssetUUID().notNull();
    }
    return true;
}
