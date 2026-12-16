/**
 * @file llpanelmaininventory.h
 * @brief llpanelmaininventory.h
 * class definition
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#ifndef LL_LLPANELMAININVENTORY_H
#define LL_LLPANELMAININVENTORY_H

#include "llpanel.h"
#include "llinventoryfilter.h"
#include "llinventoryobserver.h"
#include "llinventorypanel.h"
#include "lldndbutton.h"

#include "llfolderview.h"

class LLComboBox;
class LLContextMenu;     // <Kokua/> saved searches
class LLFolderViewItem;
class LLInventoryPanel;
class LLInventoryGallery;
class LLSaveFolderState;
class LLFilterEditor;
class LLTabContainer;
class LLFloaterInventoryFinder;
class LLMenuButton;
class LLMenuGL;
class LLSidepanelInventory;
class LLToggleableMenu;
class LLFloater;
class LLFloaterSidePanelContainer;
class LLSidepanelInventory;
class LLPanelMarketplaceInbox;

//~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Class LLPanelMainInventory
//
// This is a panel used to view and control an agent's inventory,
// including all the fixin's (e.g. AllItems/RecentItems tabs, filter floaters).
//
//~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
class LLPanelMainInventory : public LLPanel, LLInventoryObserver
{
public:
    friend class LLFloaterInventoryFinder;

    LLPanelMainInventory(const LLPanel::Params& p = getDefaultParams());
    ~LLPanelMainInventory();

    bool postBuild();

    enum EViewModeType
    {
        MODE_LIST,
        MODE_GALLERY,
        MODE_COMBINATION
    };

    virtual bool handleKeyHere(KEY key, MASK mask);

    // Inherited functionality
    /*virtual*/ bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                                       EDragAndDropType cargo_type,
                                       void* cargo_data,
                                       EAcceptance* accept,
                                       std::string& tooltip_msg);
    /*virtual*/ void changed(U32);
    /*virtual*/ void draw();
    /*virtual*/ void    onVisibilityChange ( bool new_visibility );

    LLInventoryPanel* getPanel() { return mActivePanel; }
    LLInventoryPanel* getActivePanel() { return mActivePanel; }
    LLInventoryPanel* getAllItemsPanel();
    void selectAllItemsPanel();
    const LLInventoryPanel* getActivePanel() const { return mActivePanel; }
    void setActivePanel();
    void resetFilters();

    bool isRecentItemsPanelSelected();

    const std::string& getFilterText() const { return mFilterText; }

    void setSelectCallback(const LLFolderView::signal_t::slot_type& cb);

    void onFilterEdit(const std::string& search_string );
// [SL:KB] - Patch: Inventory-UserProtectedFolders | Checked: Catznip-5.2
    void onChangeUserProtectedFolders();
// [/SL:KB]

    void setFocusOnFilterEditor();

    static LLFloaterSidePanelContainer* newWindow();
    static void newFolderWindow(LLUUID folder_id = LLUUID(), LLUUID item_to_select = LLUUID());

    void toggleFindOptions();

    //void resetFilters();
    void resetAllItemsFilters();

    void findLinks(const LLUUID& item_id, const std::string& item_name);

    void onViewModeClick();
    void toggleViewMode();
    void initSingleFolderRoot(const LLUUID& start_folder_id = LLUUID::null);
    void initInventoryViews();
    void onUpFolderClicked();
    void onBackFolderClicked();
    void onForwardFolderClicked();
    void setSingleFolderViewRoot(const LLUUID& folder_id, bool clear_nav_history = true);
    void setGallerySelection(const LLUUID& item_id, bool new_window = false);
    LLUUID getSingleFolderViewRoot();
    bool isSingleFolderMode() { return mSingleFolderMode; }

    void scrollToGallerySelection();
    void scrollToInvPanelSelection();

    void setViewMode(EViewModeType mode);
    bool isListViewMode() { return (mViewMode == MODE_LIST); }
    bool isGalleryViewMode() { return (mViewMode == MODE_GALLERY); }
    bool isCombinationViewMode() { return (mViewMode == MODE_COMBINATION); }
    LLUUID getCurrentSFVRoot();
    std::string getLocalizedRootName();

    LLInventoryFilter& getCurrentFilter();
    bool isActionVisible(const LLSD& userdata);

    void setParentSidepanel(LLSidepanelInventory* parent_sidepanel) { mParentSidepanel = parent_sidepanel; }
    void setInboxPanel(LLPanelMarketplaceInbox* inbox_panel) { mInboxPanel = inbox_panel; }

protected:
    //
    // Misc functions
    //
    void setFilterTextFromFilter();
    void startSearch();

    void onSelectionChange(LLInventoryPanel *panel, const std::deque<LLFolderViewItem*>& items, bool user_action);

    static bool filtersVisible(void* user_data);
    void onClearSearch();
    static void onFoldersByName(void *user_data);
    static bool checkFoldersByName(void *user_data);

    static bool incrementalFind(LLFolderViewItem* first_item, const char *find_text, bool backward);
    void onFilterSelected();

    const std::string getFilterSubString();
    void setFilterSubString(const std::string& string);
    void updateRegexState();    // <Kokua/> regular expression search

    // <Kokua> Finder-like search criteria, in a strip under the search field
    void toggleSearchCriteria();
    void addCriterionRow(LLPanel* after, const LLSD& values = LLSD());  // values: those of a saved row
    void clearCriterionRows();
    void showSearchCriteria(bool show);
    bool canSaveSearch() const;
    void removeCriterionRow(LLPanel* row);
    void updateCriterionRow(LLPanel* row);
    void layoutSearchCriteria();
    void applySearchCriteria();
    // </Kokua>

    // <Kokua> searches saved as tabs, like the Finder's saved searches: the search field starts empty and searches in
    // their results, the + button shows their criteria, and Save saves it all as another tab, or again under its name.
    // Changes that are not saved are dropped on leaving the tab.
    void onSaveSearch();
    void onSaveSearchName(const LLSD& notification, const LLSD& response);
    void syncSavedSearchTabs();                         // the tabs follow KokuaSavedSearches, in every inventory window
    void closeSavedSearch(const std::string& name);
    void showSavedSearchMenu(const std::string& name, LLUICtrl* tab_button, S32 x, S32 y);
    void applySavedSearch(LLInventoryPanel* panel, const LLSD& search);
    void updateSavedSearchMode(bool reload = false);    // each saved search tab has its own text and criteria
    bool isSavedSearchPanel(const LLPanel* panel) const;
    // Folder tabs (KokuaInventoryFolderTabs): a folder dropped on the empty part of the tab bar becomes a tab that
    // shows that folder as its root. They are saved searches with a "folder": the tab follows the folder when it
    // moves, and closes when it is deleted.
    bool isOnEmptyTabBar(S32 x, S32 y);
    void onFolderTabDrop(const LLUUID& folder_id);
    void onFolderTabName(const LLUUID& folder_id, const LLSD& notification, const LLSD& response);
    // </Kokua>

    void updateWornItemsPanel();

    // menu callbacks
    void doToSelected(const LLSD& userdata);
    void closeAllFolders();
    void doCreate(const LLSD& userdata);
    void setSortBy(const LLSD& userdata);
    void saveTexture(const LLSD& userdata);
    bool isSaveTextureEnabled(const LLSD& userdata);
    void updateItemcountText();

    void updatePanelVisibility();
    void updateCombinationVisibility();

    void onFocusReceived();
    void onSelectSearchType();
    void updateSearchTypeCombo();
    void setSearchType(LLInventoryFilter::ESearchType type);

    LLSidepanelInventory* getParentSidepanelInventory();

private:
    enum class EFetchState
    {
        Unknown,
        Fetching,
        Complete
    };

    LLFloaterInventoryFinder* getFinder();

    LLFilterEditor*             mFilterEditor;
    LLTabContainer*             mFilterTabs;
    LLUICtrl*                   mCounterCtrl;
    LLHandle<LLFloater>         mFinderHandle;
    LLInventoryPanel*           mActivePanel;
    LLInventoryPanel*           mAllItemsPanel = nullptr;
    LLInventoryPanel*           mRecentPanel = nullptr;
    LLInventoryPanel*           mWornItemsPanel = nullptr;
    LLInventoryPanel*           mFavoritesPanel = nullptr;
    bool                        mResortActivePanel;
    LLSaveFolderState*          mSavedFolderState;
    std::string                 mFilterText;
    std::string                 mFilterSubString;
    S32                         mShownRegexState = KokuaRegex::STATE_OK;           // <Kokua/> regular expression search
    std::string                 mShownRegexError;                                 // <Kokua/>
    S32                         mItemCount = 0;
    std::string                 mLastFilterText;
    std::string                 mItemCountString;
    S32                         mCategoryCount = 0;
    std::string                 mCategoryCountString;
    LLComboBox*                 mSearchTypeCombo;
    EFetchState                 mLastFetchState{ EFetchState::Unknown };
    LLFrameTimer                mUpdateWornTimer;

    LLButton* mBackBtn;
    LLButton* mForwardBtn;
    LLButton* mUpBtn;
    LLButton* mViewModeBtn;
    LLLayoutPanel* mNavigationBtnsPanel;
    LLPanel* mSFDropZone;          // <Kokua/> strip under the toolbar that takes drops into the open folder
    U32 mSFDropZoneHoverFrame;     // <Kokua/> last frame a drag was over the strip
    U32 mSFOpenFolderDropFrame;    // <Kokua/> last frame a drag would drop into the open folder

    LLPanel* mDefaultViewPanel;
    // <Kokua> Finder-like search criteria
    LLPanel*                mSearchCriteriaPanel = nullptr;
    std::vector<LLPanel*>   mCriterionRows;
    std::vector<std::pair<LLView*, S32> > mCriteriaMovedViews;   // views under the strip, with their distance from the top
    std::string             mCriteriaStateSignature;    // what is worn or locked, to filter again when it changes
    void                    checkSearchCriteriaState();
    void                    forEachCriteriaFilter(const std::function<void(LLInventoryFilter&)>& func);
    void                    updateSearchCriteriaEnabled();          // KokuaInventorySearchFilters on or off
    boost::signals2::scoped_connection mSearchCriteriaEnabledConn;
    LLButton*               mSearchCriteriaBtn = nullptr;           // the + button beside the search field
    static const size_t     MAX_CRITERION_ROWS = 10;                // more would push the inventory out of the floater
    S32                     mSearchEditorPastButton = 0;            // LL's search field right edge, past the + button's
    LLButton*               mSaveSearchBtn = nullptr;               // Save, beside the + button while the criteria show
    std::map<std::string, std::pair<LLInventoryPanel*, LLSD> > mSavedSearchPanels;  // the saved search tabs and their searches, by name
    boost::signals2::scoped_connection mSavedSearchesConn;
    boost::signals2::scoped_connection mFolderTabsEnabledConn;     // <Kokua/> KokuaInventoryFolderTabs on or off
    LLInventoryObserver*    mFolderTabsObserver = nullptr;          // <Kokua/> closes the tabs of deleted folders
    LLHandle<LLContextMenu> mSavedSearchMenuHandle;
    std::string             mSavedSearchMenuName;                   // the tab the right-click menu is for
    std::string             mSavedSearchShown;                      // the saved search whose tab is the active one
    LLSD                    mMainCriterionRows;                     // of the other tabs, while a saved one is shown
    std::string             mMainFilterSubString;
    bool                    mMainCriteriaVisible = false;
    // </Kokua>
    LLPanel* mCombinationViewPanel;

    bool mSingleFolderMode;
    EViewModeType mViewMode;

    LLInventorySingleFolderPanel* mCombinationInventoryPanel;
    LLInventoryGallery* mCombinationGalleryPanel;
    LLPanel* mCombinationGalleryLayoutPanel;
    LLLayoutPanel* mCombinationListLayoutPanel;
    LLLayoutStack* mCombinationLayoutStack;

    boost::signals2::connection mListViewRootUpdatedConnection;
    boost::signals2::connection mGalleryRootUpdatedConnection;

    //////////////////////////////////////////////////////////////////////////////////
    // List Commands                                                                //
protected:
    void initListCommandsHandlers();
    void updateListCommands();
    void onAddButtonClick();
    void showActionMenu(LLMenuGL* menu, std::string spawning_view_name);
    void onTrashButtonClick();
    void onClipboardAction(const LLSD& userdata);
    bool isActionEnabled(const LLSD& command_name);
    bool isActionChecked(const LLSD& userdata);
    void onCustomAction(const LLSD& command_name);

    // ## Zi: Filter Links Menu
    bool isFilterLinksChecked(const LLSD& userdata);
    void onFilterLinksChecked(const LLSD& userdata);
    // ## Zi: Filter Links Menu

    // ## Zi: Extended Inventory Search
    bool isSearchTargetChecked(const LLSD& userdata);
    void onSearchTargetChecked(const LLSD& userdata);
    LLInventoryFilter::EFilterSubstringTarget getSearchTarget() const;
    // ## Zi: Extended Inventory Search

    bool handleDragAndDropToTrash(BOOL drop, EDragAndDropType cargo_type, EAcceptance* accept);
    static bool hasSettingsInventory();
    static bool hasMaterialsInventory();
    void updateTitle();
    void updateNavButtons();

    void onCombinationRootChanged(bool gallery_clicked);
    void onCombinationGallerySelectionChanged(const LLUUID& category_id);
    void onCombinationInventorySelectionChanged(const std::deque<LLFolderViewItem*>& items, bool user_action);
    /**
     * Set upload cost in "Upload" sub menu.
     */
    void setUploadCostIfNeeded();
    void disableAddIfNeeded();
private:
    LLDragAndDropButton*        mTrashButton;
    LLSidepanelInventory*       mParentSidepanel = nullptr;
    LLPanelMarketplaceInbox*    mInboxPanel = nullptr;
    LLToggleableMenu*           mMenuGearDefault;
    LLToggleableMenu*           mMenuViewDefault;
    LLToggleableMenu*           mMenuVisibility;
    LLMenuButton*               mGearMenuButton;
    LLMenuButton*               mViewMenuButton;
    LLMenuButton*               mVisibilityMenuButton;
    LLHandle<LLView>            mMenuAddHandle;
// [SL:KB] - Patch: Inventory-UserProtectedFolders | Checked: Catznip-5.2
    boost::signals2::scoped_connection m_UserProtectedFoldersConn;
// [/SL:KB]

    bool                        mNeedUploadCost;

    bool                        mForceShowInvLayout;
    bool                        mReshapeInvLayout;
    LLUUID                      mCombInvUUIDNeedsRename;
    // List Commands                                                              //
    ////////////////////////////////////////////////////////////////////////////////
};

#endif // LL_LLPANELMAININVENTORY_H



