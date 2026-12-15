/**
 * @file kokuafloaterassetbrowser.h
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

#ifndef KOKUA_FLOATERASSETBROWSER_H
#define KOKUA_FLOATERASSETBROWSER_H

#include "llfloater.h"
#include "llhandle.h"
#include "kokuaregexstate.h"

class KokuaAssetBrowserCell;
class LLContextMenu;
class LLFilterEditor;
class LLFolderViewItem;
class LLInventoryPanel;
class LLPanel;
class LLTextBox;

class KokuaFloaterAssetBrowser : public LLFloater
{
    friend class LLFloaterReg;
public:
    bool postBuild() override;
    void onOpen(const LLSD& key) override;
    void draw() override;   // the thumbnails follow the size of the grid
    void reshape(S32 width, S32 height, bool called_from_parent = true) override;

    // Called by the cells
    void selectItem(const LLUUID& item_id);
    const LLUUID& getSelectedItem() const { return mSelectedItem; }
    void openItem(const LLUUID& item_id);
    void showContextMenu(LLView* cell, S32 x, S32 y);

private:
    KokuaFloaterAssetBrowser(const LLSD& key);
    ~KokuaFloaterAssetBrowser();

    struct Asset
    {
        LLUUID      mItemID;
        LLUUID      mAssetID;
        std::string mName;
        time_t      mDate = 0;
    };

    void collectTextures();     // every texture of the inventory, from scratch
    void applyFilter();         // mShown: the textures that pass the filter, sorted
    void layoutCells();         // as many cells as the grid has room for
    void showPage();
    void updateRegexState(KokuaRegex::EState state, const std::string& error);

    void onFilterChanged();
    void showFolders();     // the folders on the left, or the grid alone over the whole width
    void onClickUpFolder(); // the folder above, or every texture
    void onFolderSelected(const std::deque<LLFolderViewItem*>& items, bool user_action);
    void onClickPrevious();
    void onClickNext();
    void onMenuAction(const LLSD& param);
    bool onMenuEnable(const LLSD& param);

    std::vector<Asset>                  mAll;
    std::vector<const Asset*>           mShown;
    std::vector<KokuaAssetBrowserCell*> mCells;
    S32                                 mPage = 0;
    S32                                 mColumns = 0;
    S32                                 mRows = 0;
    LLUUID                              mSelectedItem;
    LLUUID                              mFolder;    // only the textures in this folder, or all when null

    LLFilterEditor*                     mFilterEditor = nullptr;
    LLPanel*                            mGrid = nullptr;
    LLInventoryPanel*                   mFolders = nullptr;
    S32                                 mGridWidth = 0;   // to lay out the thumbnails again when it changes
    LLTextBox*                          mPageText = nullptr;
    LLHandle<LLContextMenu>             mContextMenu;
};

#endif // KOKUA_FLOATERASSETBROWSER_H
