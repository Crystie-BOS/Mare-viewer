/**
 * @file llpanelmaininventory.cpp
 * @brief Implementation of llpanelmaininventory.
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

#include "llviewerprecompiledheaders.h"
#include "llpanelmaininventory.h"

#include "kokuainventoryundo.h"   // <Kokua/> Undo / Redo in the gear menu

#include "llagent.h"
#include "llagentbenefits.h"
#include "llagentcamera.h"
#include "llappearancemgr.h"   // <Kokua/> Finder-like search criteria: what is worn
#include "llavataractions.h"
#include "llcallbacklist.h"  // <Kokua/> Finder-like search criteria
#include "llcheckboxctrl.h"
#include "llcombobox.h"
#include "lldndbutton.h"
#include "llfilepicker.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventorygallery.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llfiltereditor.h"
#include "lllineeditor.h"   // <Kokua/> regular expression search
#include "lluicolortable.h" // <Kokua/>
#include "llfloatersidepanelcontainer.h"
#include "llfloaterreg.h"
#include "llmenubutton.h"
#include "llnotificationsutil.h"    // <Kokua/> saved searches
#include "llxuiparser.h"            // <Kokua/> folder tabs
#include "lloutfitobserver.h"
#include "llpanelmarketplaceinbox.h"
#include "llpreviewtexture.h"
#include "llresmgr.h"
#include "llscrollcontainer.h"
#include "llsdserialize.h"
#include "llsdparam.h"
#include "llspinctrl.h"
#include "lltoggleablemenu.h"
#include "lltooldraganddrop.h"
#include "lltrans.h"
#include "llviewermenu.h"
#include "llviewertexturelist.h"
#include "llviewerinventory.h"
#include "llsidepanelinventory.h"
#include "llfolderview.h"
#include "llradiogroup.h"
#include "llenvironment.h"
#include "llweb.h"

const std::string FILTERS_FILENAME("filters.xml");

const std::string ALL_ITEMS("All Items");
const std::string RECENT_ITEMS("Recent Items");
const std::string WORN_ITEMS("Worn Items");
const std::string FAVORITES("Favorites");
static LLPanelInjector<LLPanelMainInventory> t_inventory("panel_main_inventory");

void on_file_loaded_for_save(BOOL success,
                             LLViewerFetchedTexture *src_vi,
                             LLImageRaw* src,
                             LLImageRaw* aux_src,
                             S32 discard_level,
                             BOOL final,
                             void* userdata);

///----------------------------------------------------------------------------
/// LLFloaterInventoryFinder
///----------------------------------------------------------------------------

class LLFloaterInventoryFinder : public LLFloater
{
public:
    LLFloaterInventoryFinder(LLPanelMainInventory* inventory_view);
    void draw();
    bool postBuild();
    void changeFilter(LLInventoryFilter* filter);
    void updateElementsFromFilter();
    bool getCheckShowEmpty();
    bool getCheckSinceLogoff();
    bool getCheckTransferrable();
    U32 getDateSearchDirection();

    void onCreatorSelfFilterCommit();
    void onCreatorOtherFilterCommit();

    void onTimeAgo();
    void onCloseBtn();
    void selectAllTypes();
    void selectNoTypes();
private:
    LLPanelMainInventory*   mPanelMainInventory{ nullptr };
    LLSpinCtrl*         mSpinSinceDays{ nullptr };
    LLSpinCtrl*         mSpinSinceHours{ nullptr };
    LLCheckBoxCtrl*     mCreatorSelf{ nullptr };
    LLCheckBoxCtrl*     mCreatorOthers{ nullptr };
    LLInventoryFilter*  mFilter{ nullptr };

    LLCheckBoxCtrl* mCheckAnimation{ nullptr };
    LLCheckBoxCtrl* mCheckCallingCard{ nullptr };
    LLCheckBoxCtrl* mCheckClothing{ nullptr };
    LLCheckBoxCtrl* mCheckGesture{ nullptr };
    LLCheckBoxCtrl* mCheckLandmark{ nullptr };
    LLCheckBoxCtrl* mCheckMaterial{ nullptr };
    LLCheckBoxCtrl* mCheckNotecard{ nullptr };
    LLCheckBoxCtrl* mCheckObject{ nullptr };
    LLCheckBoxCtrl* mCheckScript{ nullptr };
    LLCheckBoxCtrl* mCheckSounds{ nullptr };
    LLCheckBoxCtrl* mCheckTexture{ nullptr };
    LLCheckBoxCtrl* mCheckSnapshot{ nullptr };
    LLCheckBoxCtrl* mCheckSettings{ nullptr };
    LLCheckBoxCtrl* mCheckShowEmpty{ nullptr };
    LLCheckBoxCtrl* mCheckSinceLogoff{ nullptr };

    LLRadioGroup* mRadioDateSearchDirection{ nullptr };
};

///----------------------------------------------------------------------------
/// LLPanelMainInventory
///----------------------------------------------------------------------------

// <Kokua> Folder tabs
// A folder of a tab is gone when it is no longer in the inventory, or is in the trash
static bool kokua_folder_tab_gone(const LLUUID& folder_id)
{
    return !gInventory.getCategory(folder_id)
           || gInventory.isObjectDescendentOf(folder_id, gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH));
}

// Closes the tabs of folders that were deleted, in every inventory window
class KokuaFolderTabsObserver : public LLInventoryObserver
{
public:
    void changed(U32 mask) override
    {
        if (!(mask & (LLInventoryObserver::REMOVE | LLInventoryObserver::STRUCTURE)) || !gInventory.isInventoryUsable())
        {
            return;
        }
        const LLSD searches = gSavedPerAccountSettings.getLLSD("KokuaSavedSearches");
        if (!searches.isArray())
        {
            return;
        }
        LLSD kept = LLSD::emptyArray();
        bool closed = false;
        for (const LLSD& search : llsd::inArray(searches))
        {
            if (search.has("folder") && kokua_folder_tab_gone(search["folder"].asUUID()))
            {
                closed = true;
            }
            else
            {
                kept.append(search);
            }
        }
        if (closed)
        {
            gSavedPerAccountSettings.setLLSD("KokuaSavedSearches", kept);
        }
    }
};

// The path of a folder, for the tooltip of its tab
static std::string kokua_folder_tab_path(const LLUUID& folder_id)
{
    std::string path;
    const LLUUID root_id = gInventory.getRootFolderID();
    for (LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id); cat && cat->getUUID() != root_id;
         cat = gInventory.getCategory(cat->getParentUUID()))
    {
        path = "/" + cat->getName() + path;
    }
    return path.empty() ? "/" : path;
}

// The tab of a folder: the same panel as a saved search, with that folder as its root
static LLInventoryPanel* kokua_create_folder_tab_panel(const LLUUID& folder_id)
{
    static const std::string file = "panel_kokua_saved_search.xml";
    LLInventoryPanel::Params params(LLUICtrlFactory::getDefaultParams<LLInventoryPanel>());
    LLXMLNodePtr node;
    if (LLUICtrlFactory::getLayeredXMLNode(file, node))
    {
        LLXUIParser parser;
        parser.readXUI(node, params, file);
    }
    params.start_folder.id = folder_id;
    return LLUICtrlFactory::create<LLInventoryPanel>(params);
}
// </Kokua>

LLPanelMainInventory::LLPanelMainInventory(const LLPanel::Params& p)
    : LLPanel(p),
      mActivePanel(NULL),
      mWornItemsPanel(NULL),
      mSavedFolderState(NULL),
      mFilterText(""),
      mMenuGearDefault(NULL),
      mMenuVisibility(NULL),
      mMenuAddHandle(),
      mNeedUploadCost(true),
      mMenuViewDefault(NULL),
      mSingleFolderMode(false),
      mSFDropZone(nullptr),
      mSFDropZoneHoverFrame(0),
      mSFOpenFolderDropFrame(0),
      mForceShowInvLayout(false),
      mViewMode(MODE_COMBINATION),
      mListViewRootUpdatedConnection(),
      mGalleryRootUpdatedConnection()
{
    // Menu Callbacks (non contex menus)
    mCommitCallbackRegistrar.add("Inventory.DoToSelected", boost::bind(&LLPanelMainInventory::doToSelected, this, _2));
    mCommitCallbackRegistrar.add("Inventory.CloseAllFolders", boost::bind(&LLPanelMainInventory::closeAllFolders, this));
    mCommitCallbackRegistrar.add("Inventory.EmptyTrash", boost::bind(&LLInventoryModel::emptyFolderType, &gInventory, "ConfirmEmptyTrash", LLFolderType::FT_TRASH));
    mCommitCallbackRegistrar.add("Inventory.EmptyLostAndFound", boost::bind(&LLInventoryModel::emptyFolderType, &gInventory, "ConfirmEmptyLostAndFound", LLFolderType::FT_LOST_AND_FOUND));
    mCommitCallbackRegistrar.add("Inventory.DoCreate", boost::bind(&LLPanelMainInventory::doCreate, this, _2));
    mCommitCallbackRegistrar.add("Inventory.ShowFilters", boost::bind(&LLPanelMainInventory::toggleFindOptions, this));
    mCommitCallbackRegistrar.add("Inventory.ResetFilters", boost::bind(&LLPanelMainInventory::resetFilters, this));
    mCommitCallbackRegistrar.add("Inventory.SetSortBy", boost::bind(&LLPanelMainInventory::setSortBy, this, _2));
    mEnableCallbackRegistrar.add("Inventory.EnvironmentEnabled", [](LLUICtrl *, const LLSD &) { return LLPanelMainInventory::hasSettingsInventory(); });
    mEnableCallbackRegistrar.add("Inventory.MaterialsEnabled", [](LLUICtrl *, const LLSD &) { return LLPanelMainInventory::hasMaterialsInventory(); });

    // ## Zi: Filter Links Menu
    mCommitCallbackRegistrar.add("Inventory.FilterLinks.Set", boost::bind(&LLPanelMainInventory::onFilterLinksChecked, this, _2));
    mEnableCallbackRegistrar.add("Inventory.FilterLinks.Check", boost::bind(&LLPanelMainInventory::isFilterLinksChecked, this, _2));
    // ## Zi: Filter Links Menu

    // ## Zi: Extended Inventory Search
    mCommitCallbackRegistrar.add("Inventory.SearchTarget.Set", boost::bind(&LLPanelMainInventory::onSearchTargetChecked, this, _2));
    mEnableCallbackRegistrar.add("Inventory.SearchTarget.Check", boost::bind(&LLPanelMainInventory::isSearchTargetChecked, this, _2));
    // ## Zi: Extended Inventory Search

    mSavedFolderState = new LLSaveFolderState();
    mSavedFolderState->setApply(false);
}

bool LLPanelMainInventory::postBuild()
{
    gInventory.addObserver(this);

    mFilterTabs = getChild<LLTabContainer>("inventory filter tabs");
    mFilterTabs->setCommitCallback(boost::bind(&LLPanelMainInventory::onFilterSelected, this));

    mCounterCtrl = getChild<LLUICtrl>("ItemcountText");

    //panel->getFilter().markDefault();

    // Set up the default inv. panel/filter settings.
    mAllItemsPanel = getChild<LLInventoryPanel>(ALL_ITEMS);
    if (mAllItemsPanel)
    {
        // "All Items" is the previous only view, so it gets the InventorySortOrder
        mAllItemsPanel->setSortOrder(gSavedSettings.getU32(LLInventoryPanel::DEFAULT_SORT_ORDER));
        mAllItemsPanel->getFilter().markDefault();
        mAllItemsPanel->getRootFolder()->applyFunctorRecursively(*mSavedFolderState);
        mAllItemsPanel->setSelectCallback(boost::bind(&LLPanelMainInventory::onSelectionChange, this, mAllItemsPanel, _1, _2));
        mResortActivePanel = true;
    }
    mActivePanel = mAllItemsPanel;

    mRecentPanel = getChild<LLInventoryPanel>(RECENT_ITEMS);
    if (mRecentPanel)
    {
        // assign default values until we will be sure that we have setting to restore
        mRecentPanel->setSinceLogoff(true);
        mRecentPanel->setSortOrder(LLInventoryFilter::SO_DATE);
        mRecentPanel->setShowFolderState(LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
        LLInventoryFilter& recent_filter = mRecentPanel->getFilter();
        recent_filter.setFilterObjectTypes(recent_filter.getFilterObjectTypes() & ~(0x1 << LLInventoryType::IT_CATEGORY));
        recent_filter.setEmptyLookupMessage("InventoryNoMatchingRecentItems");
        recent_filter.markDefault();
        mRecentPanel->setSelectCallback(boost::bind(&LLPanelMainInventory::onSelectionChange, this, mRecentPanel, _1, _2));
    }

    mWornItemsPanel = getChild<LLInventoryPanel>("Worn Items");
    if (mWornItemsPanel)
    {
        U32 filter_types = 0x0;
        filter_types |= 0x1 << LLInventoryType::IT_WEARABLE;
        filter_types |= 0x1 << LLInventoryType::IT_ATTACHMENT;
        filter_types |= 0x1 << LLInventoryType::IT_OBJECT;
        mWornItemsPanel->setFilterTypes(filter_types);
        mWornItemsPanel->setFilterWorn();
        mWornItemsPanel->setShowFolderState(LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
        mWornItemsPanel->setFilterLinks(LLInventoryFilter::FILTERLINK_EXCLUDE_LINKS);
        LLInventoryFilter& worn_filter = mWornItemsPanel->getFilter();
        worn_filter.setFilterCategoryTypes(worn_filter.getFilterCategoryTypes() | (1ULL << LLFolderType::FT_INBOX));
        worn_filter.markDefault();
        mWornItemsPanel->setSelectCallback(boost::bind(&LLPanelMainInventory::onSelectionChange, this, mWornItemsPanel, _1, _2));
    }

    mFavoritesPanel = getChild<LLInventoryPanel>(FAVORITES);
    if (mFavoritesPanel)
    {
        mFavoritesPanel->setSortOrder(gSavedSettings.getU32(LLInventoryPanel::DEFAULT_SORT_ORDER));
        LLInventoryFilter& favorites_filter = mFavoritesPanel->getFilter();
        favorites_filter.setEmptyLookupMessage("InventoryNoMatchingFavorites");
        favorites_filter.markDefault();
        mFavoritesPanel->setSelectCallback(boost::bind(&LLPanelMainInventory::onSelectionChange, this, mFavoritesPanel, _1, _2));
    }

    mSearchTypeCombo  = getChild<LLComboBox>("search_type");
    if(mSearchTypeCombo)
    {
        mSearchTypeCombo->setCommitCallback(boost::bind(&LLPanelMainInventory::onSelectSearchType, this));
    }
    // Now load the stored settings from disk, if available.
    std::string filterSaveName(gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, FILTERS_FILENAME));
    LL_INFOS("Inventory") << "LLPanelMainInventory::init: reading from " << filterSaveName << LL_ENDL;
    llifstream file(filterSaveName.c_str());
    LLSD savedFilterState;
    if (file.is_open())
    {
        LLSDSerialize::fromXML(savedFilterState, file);
        file.close();

        // Load the persistent "Recent Items" settings.
        // Note that the "All Items" settings do not persist.
        if(mRecentPanel)
        {
            if(savedFilterState.has(mRecentPanel->getFilter().getName()))
            {
                LLSD recent_items = savedFilterState.get(
                    mRecentPanel->getFilter().getName());
                LLInventoryFilter::Params p;
                LLParamSDParser parser;
                parser.readSD(recent_items, p);
                mRecentPanel->getFilter().fromParams(p);

                // Restore sort order if it was saved
                if (p.order.isProvided())
                {
                    mRecentPanel->setSortOrder(p.order());
                }
                else
                {
                    mRecentPanel->setSortOrder(gSavedSettings.getU32(LLInventoryPanel::RECENTITEMS_SORT_ORDER));
                }
            }
        }
        if(mActivePanel)
        {
            // 'all items' tab
            if(savedFilterState.has(mActivePanel->getFilter().getName()))
            {
                LLSD items = savedFilterState.get(mActivePanel->getFilter().getName());
                LLInventoryFilter::Params p;
                LLParamSDParser parser;
                parser.readSD(items, p);
                mActivePanel->getFilter().setSearchVisibilityTypes(p);
            }
        }

    }

    mFilterEditor = getChild<LLFilterEditor>("inventory search editor");
    if (mFilterEditor)
    {
        mFilterEditor->setCommitCallback(boost::bind(&LLPanelMainInventory::onFilterEdit, this, _2));
    }

    mGearMenuButton = getChild<LLMenuButton>("options_gear_btn");
    mVisibilityMenuButton = getChild<LLMenuButton>("options_visibility_btn");
    mViewMenuButton = getChild<LLMenuButton>("view_btn");

    mBackBtn = getChild<LLButton>("back_btn");
    mForwardBtn = getChild<LLButton>("forward_btn");
    mUpBtn = getChild<LLButton>("up_btn");
    mViewModeBtn = getChild<LLButton>("view_mode_btn");
    mNavigationBtnsPanel = getChild<LLLayoutPanel>("nav_buttons");
    mSFDropZone = getChild<LLPanel>("sf_drop_zone");

    mDefaultViewPanel = getChild<LLPanel>("default_inventory_panel");
    mCombinationViewPanel = getChild<LLPanel>("combination_view_inventory");

    // <Kokua> Finder-like search criteria: the strip pushes these views down by its height
    mSearchCriteriaPanel = getChild<LLPanel>("search_criteria");
    for (LLView* view : { (LLView*)mSFDropZone, (LLView*)mDefaultViewPanel, (LLView*)mCombinationViewPanel })
    {
        mCriteriaMovedViews.push_back(std::make_pair(view, getRect().getHeight() - view->getRect().mTop));
    }
    mSearchCriteriaBtn = getChild<LLButton>("search_criteria_btn");
    mSearchCriteriaBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { toggleSearchCriteria(); });
    // The XML keeps LL's search field, under the button: how far its right edge goes past the button's, which both
    // follow, gives LL's width back with the criteria off
    mSearchEditorPastButton = mFilterEditor ? mFilterEditor->getRect().mRight - mSearchCriteriaBtn->getRect().mRight : 0;
    mSearchCriteriaEnabledConn = gSavedSettings.getControl("KokuaInventorySearchFilters")->getSignal()->connect(
        [this](LLControlVariable*, const LLSD&, const LLSD&) { updateSearchCriteriaEnabled(); syncSavedSearchTabs(); });
    mSaveSearchBtn = getChild<LLButton>("save_search_btn");
    mSaveSearchBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onSaveSearch(); });
    updateSearchCriteriaEnabled();
    // Saved searches: one tab each, after Favorites, in every inventory window
    mSavedSearchesConn = gSavedPerAccountSettings.getControl("KokuaSavedSearches")->getSignal()->connect(
        [this](LLControlVariable*, const LLSD&, const LLSD&) { syncSavedSearchTabs(); });
    // Folder tabs: saved searches with a folder, as their own tabs
    mFolderTabsEnabledConn = gSavedSettings.getControl("KokuaInventoryFolderTabs")->getSignal()->connect(
        [this](LLControlVariable*, const LLSD&, const LLSD&) { syncSavedSearchTabs(); });
    mFolderTabsObserver = new KokuaFolderTabsObserver();
    gInventory.addObserver(mFolderTabsObserver);
    syncSavedSearchTabs();
    // </Kokua>
    mCombinationGalleryLayoutPanel = getChild<LLLayoutPanel>("comb_gallery_layout");
    mCombinationListLayoutPanel = getChild<LLLayoutPanel>("comb_inventory_layout");
    mCombinationLayoutStack = getChild<LLLayoutStack>("combination_view_stack");

    mCombinationInventoryPanel = getChild<LLInventorySingleFolderPanel>("comb_single_folder_inv");
    LLInventoryFilter& comb_inv_filter = mCombinationInventoryPanel->getFilter();
    comb_inv_filter.setFilterThumbnails(LLInventoryFilter::FILTER_EXCLUDE_THUMBNAILS);
    comb_inv_filter.markDefault();
    mCombinationInventoryPanel->setSelectCallback(boost::bind(&LLPanelMainInventory::onCombinationInventorySelectionChanged, this, _1, _2));
    mListViewRootUpdatedConnection = mCombinationInventoryPanel->setRootChangedCallback(boost::bind(&LLPanelMainInventory::onCombinationRootChanged, this, false));

    mCombinationGalleryPanel = getChild<LLInventoryGallery>("comb_gallery_view_inv");
    mCombinationGalleryPanel->setSortOrder(mCombinationInventoryPanel->getSortOrder());
    LLInventoryFilter& comb_gallery_filter = mCombinationGalleryPanel->getFilter();
    comb_gallery_filter.setFilterThumbnails(LLInventoryFilter::FILTER_ONLY_THUMBNAILS);
    comb_gallery_filter.markDefault();
    mGalleryRootUpdatedConnection = mCombinationGalleryPanel->setRootChangedCallback(boost::bind(&LLPanelMainInventory::onCombinationRootChanged, this, true));
    mCombinationGalleryPanel->setSelectionChangeCallback(boost::bind(&LLPanelMainInventory::onCombinationGallerySelectionChanged, this, _1));

    initListCommandsHandlers();

    const std::string sound_upload_cost_str = std::to_string(LLAgentBenefitsMgr::current().getSoundUploadCost());
    const std::string animation_upload_cost_str = std::to_string(LLAgentBenefitsMgr::current().getAnimationUploadCost());

    LLMenuGL* menu = (LLMenuGL*)mMenuAddHandle.get();
    if (menu)
    {
        menu->getChild<LLMenuItemGL>("Upload Sound")->setLabelArg("[COST]", sound_upload_cost_str);
        menu->getChild<LLMenuItemGL>("Upload Animation")->setLabelArg("[COST]", animation_upload_cost_str);
    }

    mFilterTabs->setTabVisibility(mRecentPanel, gSavedSettings.getBOOL("InventoryShowRecentTab"));
    mFilterTabs->setTabVisibility(mWornItemsPanel, gSavedSettings.getBOOL("InventoryShowWornTab"));
    mFilterTabs->setTabVisibility(mFavoritesPanel, gSavedSettings.getBOOL("InventoryShowFavoritesTab"));

    // Trigger callback for focus received so we can deselect items in inbox/outbox
    LLFocusableElement::setFocusReceivedCallback(boost::bind(&LLPanelMainInventory::onFocusReceived, this));

// [SL:KB] - Patch: Inventory-UserProtectedFolders | Checked: Catznip-5.2
    m_UserProtectedFoldersConn = gSavedPerAccountSettings.getControl("UserProtectedFolders")->getSignal()->connect(boost::bind(&LLPanelMainInventory::onChangeUserProtectedFolders, this));
// [/SL:KB]

    return true;
}

// Destroys the object
LLPanelMainInventory::~LLPanelMainInventory( void )
{
    // <Kokua> saved searches: the tab menu calls back into this panel
    if (LLContextMenu* menu = mSavedSearchMenuHandle.get())
    {
        menu->die();
    }
    if (mFolderTabsObserver)
    {
        if (gInventory.containsObserver(mFolderTabsObserver))
        {
            gInventory.removeObserver(mFolderTabsObserver);
        }
        delete mFolderTabsObserver;
        mFolderTabsObserver = nullptr;
    }
    // </Kokua>
    // Save the filters state.
    // Some params types cannot be saved this way
    // for example, LLParamSDParser doesn't know about U64,
    // so some FilterOps params should be revised.
    LLSD filterRoot;
    if (mAllItemsPanel)
    {
        LLSD filterState;
        LLInventoryPanel::InventoryState p;
        mAllItemsPanel->getFilter().toParams(p.filter);
        mAllItemsPanel->getRootViewModel().getSorter().toParams(p.sort);
        if (p.validateBlock(false))
        {
            LLParamSDParser().writeSD(filterState, p);
            filterRoot[mAllItemsPanel->getName()] = filterState;
        }
    }

    if (mRecentPanel)
    {
        LLSD filterState;
        LLInventoryPanel::InventoryState p;
        mRecentPanel->getFilter().toParams(p.filter);
        mRecentPanel->getRootViewModel().getSorter().toParams(p.sort);
        if (p.validateBlock(false))
        {
            LLParamSDParser().writeSD(filterState, p);
            filterRoot[mRecentPanel->getName()] = filterState;
        }
    }

    std::string filterSaveName(gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, FILTERS_FILENAME));
    llofstream filtersFile(filterSaveName.c_str());
    if(!LLSDSerialize::toPrettyXML(filterRoot, filtersFile))
    {
        LL_WARNS() << "Could not write to filters save file " << filterSaveName << LL_ENDL;
    }
    else
    {
        filtersFile.close();
    }

    gInventory.removeObserver(this);
    delete mSavedFolderState;

    auto menu = mMenuAddHandle.get();
    if(menu)
    {
        menu->die();
        mMenuAddHandle.markDead();
    }

    if (mListViewRootUpdatedConnection.connected())
    {
        mListViewRootUpdatedConnection.disconnect();
    }
    if (mGalleryRootUpdatedConnection.connected())
    {
        mGalleryRootUpdatedConnection.disconnect();
    }
}

LLInventoryPanel* LLPanelMainInventory::getAllItemsPanel()
{
    return  mAllItemsPanel;
}

void LLPanelMainInventory::selectAllItemsPanel()
{
    mFilterTabs->selectFirstTab();
}

bool LLPanelMainInventory::isRecentItemsPanelSelected()
{
    return (mRecentPanel == getActivePanel());
}

void LLPanelMainInventory::startSearch()
{
    // this forces focus to line editor portion of search editor
    if (mFilterEditor)
    {
        mFilterEditor->focusFirstItem(true);
    }
}

bool LLPanelMainInventory::handleKeyHere(KEY key, MASK mask)
{
    LLFolderView* root_folder = mActivePanel ? mActivePanel->getRootFolder() : NULL;
    if (root_folder)
    {
        // first check for user accepting current search results
        if (mFilterEditor
            && mFilterEditor->hasFocus()
            && (key == KEY_RETURN
                || key == KEY_DOWN)
            && mask == MASK_NONE)
        {
            // move focus to inventory proper
            mActivePanel->setFocus(true);
            root_folder->scrollToShowSelection();
            return true;
        }

        if (mActivePanel->hasFocus() && key == KEY_UP)
        {
            startSearch();
        }
        if(mSingleFolderMode && key == KEY_LEFT)
        {
            onBackFolderClicked();
        }
    }

    return LLPanel::handleKeyHere(key, mask);

}

//----------------------------------------------------------------------------
// menu callbacks

void LLPanelMainInventory::doToSelected(const LLSD& userdata)
{
    getPanel()->doToSelected(userdata);
}

void LLPanelMainInventory::closeAllFolders()
{
    getPanel()->getRootFolder()->closeAllFolders();
}

S32 get_instance_num()
{
    static S32 instance_num = 0;
    instance_num = (instance_num + 1) % S32_MAX;

    return instance_num;
}

LLFloaterSidePanelContainer* LLPanelMainInventory::newWindow()
{
    S32 instance_num = get_instance_num();

    if (!gAgentCamera.cameraMouselook())
    {
        LLFloaterSidePanelContainer* floater = LLFloaterReg::showTypedInstance<LLFloaterSidePanelContainer>("inventory", LLSD(instance_num));
        LLSidepanelInventory* sidepanel_inventory = floater->findChild<LLSidepanelInventory>("main_panel");
        sidepanel_inventory->initInventoryViews();
        return floater;
    }
    return NULL;
}

//static
void LLPanelMainInventory::newFolderWindow(LLUUID folder_id, LLUUID item_to_select)
{
    LLFloaterReg::const_instance_list_t& inst_list = LLFloaterReg::getFloaterList("inventory");
    for (LLFloaterReg::const_instance_list_t::const_iterator iter = inst_list.begin(); iter != inst_list.end();)
    {
        LLFloaterSidePanelContainer* inventory_container = dynamic_cast<LLFloaterSidePanelContainer*>(*iter++);
        if (inventory_container)
        {
            LLSidepanelInventory* sidepanel_inventory = dynamic_cast<LLSidepanelInventory*>(inventory_container->findChild<LLPanel>("main_panel", true));
            if (sidepanel_inventory)
            {
                LLPanelMainInventory* main_inventory = sidepanel_inventory->getMainInventoryPanel();
                if (main_inventory && main_inventory->isSingleFolderMode()
                    && (main_inventory->getCurrentSFVRoot() == folder_id))
                {
                    main_inventory->setFocus(true);
                    if(item_to_select.notNull())
                    {
                        main_inventory->setGallerySelection(item_to_select);
                    }
                    return;
                }
            }
        }
    }

    S32 instance_num = get_instance_num();

    LLFloaterSidePanelContainer* inventory_container = LLFloaterReg::showTypedInstance<LLFloaterSidePanelContainer>("inventory", LLSD(instance_num));
    if(inventory_container)
    {
        LLSidepanelInventory* sidepanel_inventory = dynamic_cast<LLSidepanelInventory*>(inventory_container->findChild<LLPanel>("main_panel", true));
        if (sidepanel_inventory)
        {
            LLPanelMainInventory* main_inventory = sidepanel_inventory->getMainInventoryPanel();
            if (main_inventory)
            {
                main_inventory->initSingleFolderRoot(folder_id);
                main_inventory->toggleViewMode();
                if(folder_id.notNull())
                {
                    if(item_to_select.notNull())
                    {
                        main_inventory->setGallerySelection(item_to_select, true);
                    }
                }
            }
        }
    }
}

void LLPanelMainInventory::doCreate(const LLSD& userdata)
{
    // <Kokua> Clear this window's filter, not only the main window's, so the new item shows
    onFilterEdit("");
    if(mSingleFolderMode)
    {
        if(isListViewMode() || isCombinationViewMode())
        {
            LLFolderViewItem* current_folder = getActivePanel()->getRootFolder();
            if (current_folder)
            {
                if(isCombinationViewMode())
                {
                    mForceShowInvLayout = true;
                }

                LLHandle<LLPanel> handle = getHandle();
                std::function<void(const LLUUID&)> callback_created = [handle](const LLUUID& new_id)
                {
                    gInventory.notifyObservers(); // not really needed, should have been already done
                    LLPanelMainInventory* panel = (LLPanelMainInventory*)handle.get();
                    if (new_id.notNull() && panel)
                    {
                        // might need to refresh visibility, delay rename
                        panel->mCombInvUUIDNeedsRename = new_id;

                        if (panel->isCombinationViewMode())
                        {
                            panel->mForceShowInvLayout = true;
                        }

                        LL_DEBUGS("Inventory") << "Done creating inventory: " << new_id << LL_ENDL;
                    }
                };
                menu_create_inventory_item(NULL, getCurrentSFVRoot(), userdata, LLUUID::null, callback_created);
            }
        }
        else
        {
            LLHandle<LLPanel> handle = getHandle();
            std::function<void(const LLUUID&)> callback_created = [handle](const LLUUID &new_id)
            {
                gInventory.notifyObservers(); // not really needed, should have been already done
                if (new_id.notNull())
                {
                    LLPanelMainInventory* panel = (LLPanelMainInventory*)handle.get();
                    if (panel)
                    {
                        panel->setGallerySelection(new_id);
                        LL_DEBUGS("Inventory") << "Done creating inventory: " << new_id << LL_ENDL;
                    }
                }
            };
            menu_create_inventory_item(NULL, getCurrentSFVRoot(), userdata, LLUUID::null, callback_created);
        }
    }
    else
    {
        selectAllItemsPanel();
        menu_create_inventory_item(mAllItemsPanel, NULL, userdata);
    }
}

void LLPanelMainInventory::resetFilters()
{
    LLFloaterInventoryFinder *finder = getFinder();
    // <FS:Ansariel> Properly reset all filters
    //getCurrentFilter().resetDefault();
    LLInventoryFilter& filter = getCurrentFilter();
    filter.resetDefault();
    filter.setFilterCreator(LLInventoryFilter::FILTERCREATOR_ALL);
    filter.setSearchType(LLInventoryFilter::SEARCHTYPE_NAME);

    getActivePanel()->updateShowInboxFolder(gSavedSettings.getBOOL("FSShowInboxFolder"));
    getActivePanel()->updateHideEmptySystemFolders(gSavedSettings.getBOOL("DebugHideEmptySystemFolders"));
    // </FS:Ansariel>
    if (finder)
    {
        finder->updateElementsFromFilter();
    }

    setFilterTextFromFilter();
}

void LLPanelMainInventory::resetAllItemsFilters()
{
    LLFloaterInventoryFinder *finder = getFinder();
    getAllItemsPanel()->getFilter().resetDefault();
    if (finder)
    {
        finder->updateElementsFromFilter();
    }

    setFilterTextFromFilter();
}

void LLPanelMainInventory::findLinks(const LLUUID& item_id, const std::string& item_name)
{
    mFilterSubString = item_name;

    LLInventoryFilter &filter = mActivePanel->getFilter();
    filter.setFindAllLinksMode(item_name, item_id);

    mFilterEditor->setText(item_name);
    mFilterEditor->setFocus(true);
}

void LLPanelMainInventory::setSortBy(const LLSD& userdata)
{
    U32 sort_order_mask = getActivePanel()->getSortOrder();
    std::string sort_type = userdata.asString();
    if (sort_type == "name")
    {
        sort_order_mask &= ~LLInventoryFilter::SO_DATE;
    }
    else if (sort_type == "date")
    {
        sort_order_mask |= LLInventoryFilter::SO_DATE;
    }
    else if (sort_type == "foldersalwaysbyname")
    {
        if ( sort_order_mask & LLInventoryFilter::SO_FOLDERS_BY_NAME )
        {
            sort_order_mask &= ~LLInventoryFilter::SO_FOLDERS_BY_NAME;
        }
        else
        {
            sort_order_mask |= LLInventoryFilter::SO_FOLDERS_BY_NAME;
        }
    }
    else if (sort_type == "systemfolderstotop")
    {
        if ( sort_order_mask & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP )
        {
            sort_order_mask &= ~LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP;
        }
        else
        {
            sort_order_mask |= LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP;
        }
    }
    if(mSingleFolderMode && !isListViewMode())
    {
        mCombinationGalleryPanel->setSortOrder(sort_order_mask, true);
    }

    getActivePanel()->setSortOrder(sort_order_mask);
    if (isRecentItemsPanelSelected())
    {
        gSavedSettings.setU32("RecentItemsSortOrder", sort_order_mask);
    }
    else
    {
        gSavedSettings.setU32("InventorySortOrder", sort_order_mask);
    }
}

void LLPanelMainInventory::onSelectSearchType()
{
    std::string new_type = mSearchTypeCombo->getValue();
    if (new_type == "search_by_name")
    {
        setSearchType(LLInventoryFilter::SEARCHTYPE_NAME);
    }
    if (new_type == "search_by_creator")
    {
        setSearchType(LLInventoryFilter::SEARCHTYPE_CREATOR);
    }
    if (new_type == "search_by_description")
    {
        setSearchType(LLInventoryFilter::SEARCHTYPE_DESCRIPTION);
    }
    if (new_type == "search_by_UUID")
    {
        setSearchType(LLInventoryFilter::SEARCHTYPE_UUID);
    }
}

void LLPanelMainInventory::setSearchType(LLInventoryFilter::ESearchType type)
{
    if(mSingleFolderMode && isGalleryViewMode())
    {
        mCombinationGalleryPanel->setSearchType(type);
    }
    if(mSingleFolderMode && isCombinationViewMode())
    {
        mCombinationInventoryPanel->setSearchType(type);
        mCombinationGalleryPanel->setSearchType(type);
    }
    else
    {
        getActivePanel()->setSearchType(type);
    }
}

void LLPanelMainInventory::updateSearchTypeCombo()
{
    LLInventoryFilter::ESearchType search_type(LLInventoryFilter::SEARCHTYPE_NAME);

    if(mSingleFolderMode && isGalleryViewMode())
    {
        search_type = mCombinationGalleryPanel->getSearchType();
    }
    else if(mSingleFolderMode && isCombinationViewMode())
    {
        search_type = mCombinationGalleryPanel->getSearchType();
    }
    else
    {
        search_type = getActivePanel()->getSearchType();
    }

    switch(search_type)
    {
        case LLInventoryFilter::SEARCHTYPE_CREATOR:
            mSearchTypeCombo->setValue("search_by_creator");
            break;
        case LLInventoryFilter::SEARCHTYPE_DESCRIPTION:
            mSearchTypeCombo->setValue("search_by_description");
            break;
        case LLInventoryFilter::SEARCHTYPE_UUID:
            mSearchTypeCombo->setValue("search_by_UUID");
            break;
        case LLInventoryFilter::SEARCHTYPE_NAME:
        default:
            mSearchTypeCombo->setValue("search_by_name");
            break;
    }
}

// static
bool LLPanelMainInventory::filtersVisible(void* user_data)
{
    LLPanelMainInventory* self = (LLPanelMainInventory*)user_data;
    if(!self) return false;

    return self->getFinder() != NULL;
}

void LLPanelMainInventory::onClearSearch()
{
    bool initially_active = false;
    if (mActivePanel && (getActivePanel() != mWornItemsPanel))
    {
        initially_active = mActivePanel->getFilter().isNotDefault();
        setFilterSubString(LLStringUtil::null);
        mActivePanel->setFilterTypes(0xffffffffffffffffULL);

        // ## Zi: Filter Links Menu
        // We don't do this anymore, we have a menu option for it now. -Zi
//      mActivePanel->setFilterLinks(LLInventoryFilter::FILTERLINK_INCLUDE_LINKS);
    }

    if (LLFloaterInventoryFinder* finder = getFinder())
    {
        finder->selectAllTypes();
    }

    // re-open folders that were initially open in case filter was active
    if (mActivePanel && (mFilterSubString.size() || initially_active) && !mSingleFolderMode)
    {
        mSavedFolderState->setApply(true);
        mActivePanel->getRootFolder()->applyFunctorRecursively(*mSavedFolderState);
        LLOpenFoldersWithSelection opener;
        mActivePanel->getRootFolder()->applyFunctorRecursively(opener);
        mActivePanel->getRootFolder()->scrollToShowSelection();
    }
    mFilterSubString = "";

    // <FS:Ansariel> FIRE-22509: Only apply inbox filter on primary inventory window
    //LLSidepanelInventory * sidepanel_inventory = getParentSidepanelInventory();
    //if (sidepanel_inventory)
    //{
    //  LLPanelMarketplaceInbox* inbox_panel = sidepanel_inventory->getChild<LLPanelMarketplaceInbox>("marketplace_inbox");
    //  if (inbox_panel)
    //  {
    //      inbox_panel->onClearSearch();
    //  }
    //}
    LLSidepanelInventory * sidepanel_inventory = getParentSidepanelInventory();
    if (sidepanel_inventory && sidepanel_inventory->getInboxPanel())
    {
        if (mInboxPanel && mSavedSearchShown.empty())   // <Kokua/> a saved search's text is only its own tab's
        {
            mInboxPanel->onClearSearch();
        }
    }
    // </FS:Ansariel>
}

void LLPanelMainInventory::onFilterEdit(const std::string& search_string )
{
    if(mSingleFolderMode && isGalleryViewMode())
    {
        mFilterSubString = search_string;
        mCombinationGalleryPanel->setFilterSubString(mFilterSubString);
        return;
    }
    if(mSingleFolderMode && isCombinationViewMode())
    {
        mCombinationGalleryPanel->setFilterSubString(search_string);
    }

    if (search_string == "")
    {
        onClearSearch();
    }

    if (!mActivePanel)
    {
        return;
    }

    if (!LLInventoryModelBackgroundFetch::instance().inventoryFetchStarted())
    {
        llassert(false); // this should have been done on startup
        LLInventoryModelBackgroundFetch::instance().start();
    }

    mFilterSubString = search_string;
    if (mActivePanel->getFilterSubString().empty() && mFilterSubString.empty())
    {
            // current filter and new filter empty, do nothing
            return;
    }

    // save current folder open state if no filter currently applied
    if (!mActivePanel->getFilter().isNotDefault())
    {
        mSavedFolderState->setApply(false);
        mActivePanel->getRootFolder()->applyFunctorRecursively(*mSavedFolderState);
    }

    // set new filter string
    setFilterSubString(mFilterSubString);

    // <FS:Ansariel> FIRE-22509: Only apply inbox filter on primary inventory window
    //LLSidepanelInventory * sidepanel_inventory = getParentSidepanelInventory();
    //if (sidepanel_inventory)
    //{
    //  LLPanelMarketplaceInbox* inbox_panel = sidepanel_inventory->getChild<LLPanelMarketplaceInbox>("marketplace_inbox");
    //  if (inbox_panel)
    //  {
    //      inbox_panel->onFilterEdit(search_string);
    //  }
    //}
        if (mInboxPanel && mSavedSearchShown.empty())   // <Kokua/> a saved search's text is only its own tab's
        {
            mInboxPanel->onFilterEdit(search_string);
        }
    // </FS:Ansariel>
}


 //static
 bool LLPanelMainInventory::incrementalFind(LLFolderViewItem* first_item, const char *find_text, bool backward)
 {
    LLPanelMainInventory* active_view = NULL;

    LLFloaterReg::const_instance_list_t& inst_list = LLFloaterReg::getFloaterList("inventory");
    for (LLFloaterReg::const_instance_list_t::const_iterator iter = inst_list.begin(); iter != inst_list.end(); ++iter)
    {
        LLPanelMainInventory* iv = dynamic_cast<LLPanelMainInventory*>(*iter);
        if (iv)
        {
            if (gFocusMgr.childHasKeyboardFocus(iv))
            {
                active_view = iv;
                break;
            }
        }
    }

    if (!active_view)
    {
        return false;
    }

    std::string search_string(find_text);

    if (search_string.empty())
    {
        return false;
    }

    if (active_view->getPanel() &&
        active_view->getPanel()->getRootFolder()->search(first_item, search_string, backward))
    {
        return true;
    }

    return false;
 }

void LLPanelMainInventory::onFilterSelected()
{
    // Find my index
    setActivePanel();

    if (!mActivePanel)
    {
        return;
    }

    if (getActivePanel() == mWornItemsPanel)
    {
        mActivePanel->openAllFolders();
    }
    updateSearchTypeCombo();
    // <Kokua> a saved search tab keeps its own text: the one typed goes to the other tabs
    updateSavedSearchMode();
    if (!isSavedSearchPanel(mActivePanel))
    // </Kokua>
    setFilterSubString(mFilterSubString);
    LLInventoryFilter& filter = getCurrentFilter();
    LLFloaterInventoryFinder *finder = getFinder();
    if (finder)
    {
        finder->changeFilter(&filter);
        if (mSingleFolderMode)
        {
            finder->setTitle(getLocalizedRootName());
        }
    }
    if (filter.isActive() && !LLInventoryModelBackgroundFetch::instance().inventoryFetchStarted())
    {
        llassert(false); // this should have been done on startup
        LLInventoryModelBackgroundFetch::instance().start();
    }
    setFilterTextFromFilter();
}

const std::string LLPanelMainInventory::getFilterSubString()
{
    return mActivePanel->getFilterSubString();
}

void LLPanelMainInventory::setFilterSubString(const std::string& string)
{
    // <Kokua> regular expression search
    static LLCachedControl<bool> use_regex(gSavedSettings, "KokuaInventoryRegex", false);
    mActivePanel->getFilter().setUseRegex(use_regex);
    // </Kokua>
    mActivePanel->setFilterSubString(string);
    updateRegexState(); // <Kokua/>
}

// <Kokua> regular expression search: red search text for an invalid pattern, orange when boost gave up on some items,
// with the reason in the tooltip
void LLPanelMainInventory::updateRegexState()
{
    if (!mFilterEditor || !mActivePanel)
    {
        return;
    }
    const LLInventoryFilter& filter = mActivePanel->getFilter();
    const KokuaRegex::EState state = filter.getUseRegex() ? filter.getRegexState() : KokuaRegex::STATE_OK;
    const std::string error = (state == KokuaRegex::STATE_INVALID) ? filter.getRegexError() : LLStringUtil::null;
    if (state == mShownRegexState && error == mShownRegexError)
    {
        return;
    }
    mShownRegexState = state;
    mShownRegexError = error;

    LLLineEditor* line_editor = mFilterEditor->findChild<LLLineEditor>("filter edit box");
    if (!line_editor)
    {
        return;
    }
    line_editor->setFgColor(KokuaRegex::stateColor(state, "TextFgColor"));
    line_editor->setToolTip(state == KokuaRegex::STATE_OK ? mFilterEditor->getToolTip()
                                                          : KokuaRegex::stateToolTip(state, error, getString("regex_too_complex")));
}

// </Kokua>

// <Kokua>
static LLSD kokua_criterion_row_values(LLPanel* row);
static void kokua_set_criterion_row_values(LLPanel* row, const LLSD& values);
static S32 kokua_criterion_from_values(const LLSD& values, LLInventoryFilter::SearchCriterion& criterion);

// Finder-like search criteria: rows of attribute, operator and value under the search field, all of them
// met along with the search text. The + button beside the search field shows them; hiding them clears them, except
// those of a saved search.
void LLPanelMainInventory::toggleSearchCriteria()
{
    const bool show = !mSearchCriteriaPanel->getVisible();
    showSearchCriteria(show);
    if (show)
    {
        // As the Finder, an empty row to fill, after those of a saved search
        LLInventoryFilter::SearchCriterion criterion;
        if (mCriterionRows.empty()
            || kokua_criterion_from_values(kokua_criterion_row_values(mCriterionRows.back()), criterion) > 0)
        {
            addCriterionRow(nullptr);
        }
        layoutSearchCriteria();
        updateSearchCriteriaEnabled();  // the Save button comes with the strip
        return;
    }
    if (!mSavedSearchShown.empty())
    {
        layoutSearchCriteria();
        updateSearchCriteriaEnabled();
        return;
    }
    clearCriterionRows();
    layoutSearchCriteria();
    applySearchCriteria();
    updateSearchCriteriaEnabled();
}

void LLPanelMainInventory::showSearchCriteria(bool show)
{
    mSearchCriteriaPanel->setVisible(show);
    mSearchCriteriaBtn->setToggleState(show);
    mSearchCriteriaBtn->setLabel(LLStringExplicit(show ? "\xE2\x88\x92" : "+"));   // a minus sign while shown
}

void LLPanelMainInventory::clearCriterionRows()
{
    for (LLPanel* row : mCriterionRows)
    {
        // Possibly from a button of the row itself: deleted once it is done
        mSearchCriteriaPanel->removeChild(row);
        doOnIdleOneTime([row]() { delete row; });
    }
    mCriterionRows.clear();
}

void LLPanelMainInventory::addCriterionRow(LLPanel* after, const LLSD& values)
{
    LLPanel* row = LLUICtrlFactory::getInstance()->createFromFile<LLPanel>("panel_inventory_search_criterion.xml", nullptr,
                                                                           LLPanel::child_registry_t::instance());
    if (!row)
    {
        return;
    }
    if (mCriterionRows.size() >= MAX_CRITERION_ROWS && values.isUndefined())    // the rows of a saved search all show
    {
        delete row;     // the add buttons are disabled at the limit: only a stray call gets here
        return;
    }
    mSearchCriteriaPanel->addChild(row);
    auto it = std::find(mCriterionRows.begin(), mCriterionRows.end(), after);
    mCriterionRows.insert(it == mCriterionRows.end() ? it : it + 1, row);

    LLComboBox* attribute = row->getChild<LLComboBox>("attribute");
    LLComboBox* comparison = row->getChild<LLComboBox>("operator");
    LLComboBox* kind_comparison = row->getChild<LLComboBox>("operator_kind");
    LLComboBox* kind = row->getChild<LLComboBox>("kind");
    attribute->selectFirstItem();
    comparison->selectFirstItem();
    kind_comparison->selectFirstItem();
    kind->selectFirstItem();
    attribute->setCommitCallback([this, row](LLUICtrl*, const LLSD&) { updateCriterionRow(row); applySearchCriteria(); });
    comparison->setCommitCallback([this](LLUICtrl*, const LLSD&) { applySearchCriteria(); });
    kind_comparison->setCommitCallback([this](LLUICtrl*, const LLSD&) { applySearchCriteria(); });
    kind->setCommitCallback([this](LLUICtrl*, const LLSD&) { applySearchCriteria(); });
    for (const char* name : { "operator_perm", "perm", "state" })
    {
        LLComboBox* combo = row->getChild<LLComboBox>(name);
        combo->selectFirstItem();
        combo->setCommitCallback([this](LLUICtrl*, const LLSD&) { applySearchCriteria(); });
    }
    LLComboBox* date_comparison = row->getChild<LLComboBox>("operator_date");
    LLComboBox* date_unit = row->getChild<LLComboBox>("date_unit");
    date_comparison->selectFirstItem();
    date_unit->setValue(LLSD("86400"));     // days
    date_comparison->setCommitCallback([this, row](LLUICtrl*, const LLSD&) { updateCriterionRow(row); applySearchCriteria(); });
    date_unit->setCommitCallback([this](LLUICtrl*, const LLSD&) { applySearchCriteria(); });
    row->getChild<LLLineEditor>("date_amount")->setKeystrokeCallback([this](LLLineEditor*, void*) { applySearchCriteria(); }, nullptr);
    row->getChild<LLLineEditor>("date_value")->setKeystrokeCallback([this](LLLineEditor*, void*) { applySearchCriteria(); }, nullptr);
    LLLineEditor* value = row->getChild<LLLineEditor>("value");
    value->setKeystrokeCallback([this](LLLineEditor*, void*) { applySearchCriteria(); }, nullptr);
    row->getChild<LLButton>("add")->setCommitCallback([this, row](LLUICtrl*, const LLSD&) { addCriterionRow(row); });
    row->getChild<LLButton>("remove")->setCommitCallback([this, row](LLUICtrl*, const LLSD&) { removeCriterionRow(row); });

    if (values.isDefined())
    {
        kokua_set_criterion_row_values(row, values);
        updateCriterionRow(row);
        return;     // the caller lays out all its rows
    }
    layoutSearchCriteria();
    value->setFocus(true);
}

// Text attributes take an operator and a typed value; Kind and State take is / is not and a value from a list;
// Permissions take include / do not include and a permission; Created takes within last with an amount and a unit,
// or before / after with a day
void LLPanelMainInventory::updateCriterionRow(LLPanel* row)
{
    const std::string attribute = row->getChild<LLComboBox>("attribute")->getValue().asString();
    const bool kind = attribute == "kind";
    const bool created = attribute == "created";
    const bool permissions = attribute == "permissions" || attribute == "next_owner_permissions";
    const bool state = attribute == "state";
    const bool text = !kind && !created && !permissions && !state;
    const bool within = row->getChild<LLComboBox>("operator_date")->getValue().asString() == "within_last";
    row->getChild<LLView>("operator")->setVisible(text);
    row->getChild<LLView>("value")->setVisible(text);
    row->getChild<LLView>("operator_kind")->setVisible(kind || state);
    row->getChild<LLView>("kind")->setVisible(kind);
    row->getChild<LLView>("state")->setVisible(state);
    row->getChild<LLView>("operator_perm")->setVisible(permissions);
    row->getChild<LLView>("perm")->setVisible(permissions);
    row->getChild<LLView>("operator_date")->setVisible(created);
    row->getChild<LLView>("date_amount")->setVisible(created && within);
    row->getChild<LLView>("date_unit")->setVisible(created && within);
    row->getChild<LLView>("date_value")->setVisible(created && !within);
}

namespace
{
    // Days since 1970-01-01 of a date, and back (proleptic Gregorian calendar)
    S64 kokua_days_from_civil(S32 year, S32 month, S32 day)
    {
        year -= month <= 2;
        const S64 era = (year >= 0 ? year : year - 399) / 400;
        const S64 year_of_era = year - era * 400;
        const S64 day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
        const S64 day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
        return era * 146097 + day_of_era - 719468;
    }

    void kokua_civil_from_days(S64 days, S32& year, S32& month, S32& day)
    {
        days += 719468;
        const S64 era = (days >= 0 ? days : days - 146096) / 146097;
        const S64 day_of_era = days - era * 146097;
        const S64 year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
        const S64 day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
        const S64 shifted_month = (5 * day_of_year + 2) / 153;
        day = (S32)(day_of_year - (153 * shifted_month + 2) / 5 + 1);
        month = (S32)(shifted_month < 10 ? shifted_month + 3 : shifted_month - 9);
        year = (S32)(year_of_era + era * 400 + (month <= 2));
    }

    // The day of the month of the nth Sunday of a month, or of its last Sunday for n = 0
    S32 kokua_sunday(S32 year, S32 month, S32 n)
    {
        if (n > 0)
        {
            const S64 first = kokua_days_from_civil(year, month, 1);
            const S32 weekday = (S32)(((first + 4) % 7 + 7) % 7);     // 1970-01-01 was a Thursday; 0 is Sunday
            return 1 + (7 - weekday) % 7 + (n - 1) * 7;
        }
        const S64 last = kokua_days_from_civil(month == 12 ? year + 1 : year, month == 12 ? 1 : month + 1, 1) - 1;
        const S32 weekday = (S32)(((last + 4) % 7 + 7) % 7);
        S32 y = 0, m = 0, d = 0;
        kokua_civil_from_days(last - weekday, y, m, d);
        return d;
    }

    // Whether Second Life time (US Pacific) is on daylight saving time at the start of a day. The change happens at
    // 2 am, so at midnight the first day is still standard time and the last one still daylight time.
    bool kokua_pacific_daylight_at_midnight(S32 year, S32 month, S32 day)
    {
        S32 start_month = 3, start_day = 0, end_month = 11, end_day = 0;
        if (year >= 2007)
        {
            start_day = kokua_sunday(year, 3, 2);   // second Sunday of March
            end_day = kokua_sunday(year, 11, 1);    // first Sunday of November
        }
        else
        {
            start_month = 4;
            start_day = kokua_sunday(year, 4, 1);   // first Sunday of April
            end_month = 10;
            end_day = kokua_sunday(year, 10, 0);    // last Sunday of October
        }
        if (month == start_month)
        {
            return day > start_day;
        }
        if (month == end_month)
        {
            return day <= end_day;
        }
        return month > start_month && month < end_month;
    }

    // The start of a day typed as YYYY-MM-DD, in Second Life time like the dates the inventory shows (Properties);
    // days_after moves it (1: the start of the next day). False for anything that is not a real day.
    bool kokua_start_of_day(const std::string& text, S32 days_after, time_t& start)
    {
        int year = 0, month = 0, day = 0;
        char extra = 0;
        if (sscanf(text.c_str(), "%d-%d-%d%c", &year, &month, &day, &extra) != 3
            || year < 2003 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31)
        {
            return false;
        }
        const S64 days = kokua_days_from_civil(year, month, day);
        S32 check_year = 0, check_month = 0, check_day = 0;
        kokua_civil_from_days(days, check_year, check_month, check_day);
        if (check_month != month || check_day != day)
        {
            return false;   // February 30 and the like
        }
        kokua_civil_from_days(days + days_after, check_year, check_month, check_day);
        const S32 pacific_offset = kokua_pacific_daylight_at_midnight(check_year, check_month, check_day) ? 7 : 8;
        start = (time_t)((days + days_after) * 86400 + pacific_offset * 3600);
        return true;
    }
}

void LLPanelMainInventory::removeCriterionRow(LLPanel* row)
{
    if (mCriterionRows.size() <= 1)
    {
        toggleSearchCriteria();     // the last row: as the Finder, the criteria close
        if (!mSavedSearchShown.empty())
        {
            clearCriterionRows();   // hiding keeps those of a saved search
            applySearchCriteria();
        }
        return;
    }
    mCriterionRows.erase(std::remove(mCriterionRows.begin(), mCriterionRows.end(), row), mCriterionRows.end());
    mSearchCriteriaPanel->removeChild(row);
    doOnIdleOneTime([row]() { delete row; });    // its own button is still running
    layoutSearchCriteria();
    applySearchCriteria();
}

// The strip takes one line per row under the search field, and the views under it move down by as much
void LLPanelMainInventory::layoutSearchCriteria()
{
    const S32 ROW_HEIGHT = mCriterionRows.empty() ? 0 : mCriterionRows.front()->getRect().getHeight();
    for (LLPanel* row : mCriterionRows)
    {
        row->getChild<LLButton>("add")->setEnabled(mCriterionRows.size() < MAX_CRITERION_ROWS);
    }
    const S32 height = mSearchCriteriaPanel->getVisible() ? ROW_HEIGHT * (S32)mCriterionRows.size() : 0;
    const S32 panel_height = getRect().getHeight();

    LLRect strip = mSearchCriteriaPanel->getRect();
    strip.setLeftTopAndSize(strip.mLeft, panel_height - mCriteriaMovedViews.front().second, strip.getWidth(), height);
    mSearchCriteriaPanel->setShape(strip);
    for (size_t i = 0; i < mCriterionRows.size(); ++i)
    {
        LLRect row_rect;
        row_rect.setLeftTopAndSize(0, height - (S32)i * ROW_HEIGHT, strip.getWidth(), ROW_HEIGHT);
        mCriterionRows[i]->setShape(row_rect);
    }

    for (const auto& moved : mCriteriaMovedViews)
    {
        LLRect rect = moved.first->getRect();
        const S32 top = panel_height - moved.second - height;
        if (moved.first == mSFDropZone)
        {
            rect.setLeftTopAndSize(rect.mLeft, top, rect.getWidth(), rect.getHeight());     // a strip: it keeps its height
        }
        else
        {
            rect.mTop = top;    // the inventory views: they keep their bottom
        }
        moved.first->setShape(rect);
    }
}

// As the Finder, Save shows once there is a text or the criteria are shown
bool LLPanelMainInventory::canSaveSearch() const
{
    return gSavedSettings.getBOOL("KokuaInventorySearchFilters")
        && (mSearchCriteriaPanel->getVisible() || !mFilterSubString.empty());
}

// KokuaInventorySearchFilters: on, the + button beside the search field; off, the search of LL (the button goes, the
// search field takes its place, an open strip closes and its criteria go)
void LLPanelMainInventory::updateSearchCriteriaEnabled()
{
    const bool enabled = gSavedSettings.getBOOL("KokuaInventorySearchFilters");
    LLButton* button = mSearchCriteriaBtn;
    button->setVisible(enabled);
    const bool save = canSaveSearch();
    mSaveSearchBtn->setVisible(save);
    if (mFilterEditor)
    {
        LLRect rect = mFilterEditor->getRect();
        // From the buttons, which follow the right edge: the floater may have another size than in the XML
        rect.mRight = save ? mSaveSearchBtn->getRect().mLeft - 1
                    : enabled ? button->getRect().mLeft - 1 : button->getRect().mRight + mSearchEditorPastButton;
        mFilterEditor->setShape(rect);
    }
    if (!enabled && mSearchCriteriaPanel->getVisible())
    {
        toggleSearchCriteria();
    }
}

// The State criteria worn, locked by RLV and linked depend on more than the items: when what is worn or the links change, the tabs
// filter again. Cheap enough to check every frame while such a criterion is set.
void LLPanelMainInventory::checkSearchCriteriaState()
{
    bool use_state = mActivePanel && mActivePanel->getFilter().searchCriteriaUseState();
    for (const auto& saved : mSavedSearchPanels)
    {
        use_state = use_state || saved.second.first->getFilter().searchCriteriaUseState();
    }
    if (!use_state)
    {
        return;
    }
    std::string signature;
    if (const LLViewerInventoryCategory* cof = gInventory.getCategory(LLAppearanceMgr::instance().getCOF()))
    {
        signature = llformat("%d", cof->getVersion());
    }
    signature += llformat("/%d", (S32)gInventory.getBacklinkCount());
//MK
    if (gRRenabled)
    {
        signature += llformat("/%d", (S32)gAgent.mRRInterface.mSpecialObjectBehaviours.size());
    }
//mk
    if (signature == mCriteriaStateSignature)
    {
        return;
    }
    mCriteriaStateSignature = signature;
    forEachCriteriaFilter([](LLInventoryFilter& filter) { filter.refreshSearchCriteria(); });
    for (const auto& saved : mSavedSearchPanels)
    {
        saved.second.first->getFilter().refreshSearchCriteria();
    }
}

// The filters the criteria go to: every tab, the combination view's list and Received Items, as the search text.
// Not the gallery view: it filters its items on its own, without the folder view model the criteria check. Not the
// saved search tabs: they keep their own.
void LLPanelMainInventory::forEachCriteriaFilter(const std::function<void(LLInventoryFilter&)>& func)
{
    for (S32 i = 0; i < mFilterTabs->getTabCount(); ++i)
    {
        LLInventoryPanel* panel = dynamic_cast<LLInventoryPanel*>(mFilterTabs->getPanelByIndex(i));
        if (panel && !isSavedSearchPanel(panel))
        {
            func(panel->getFilter());
        }
    }
    if (mCombinationInventoryPanel)
    {
        func(mCombinationInventoryPanel->getFilter());
    }
    if (mInboxPanel)
    {
        if (LLInventoryPanel* inbox = mInboxPanel->findChild<LLInventoryPanel>("inventory_inbox"))
        {
            func(inbox->getFilter());
        }
    }
}

// The values of a row's controls, as a saved search keeps them
static LLSD kokua_criterion_row_values(LLPanel* row)
{
    LLSD values;
    for (const char* name : { "attribute", "operator", "operator_kind", "kind", "state", "operator_perm", "perm",
                              "operator_date", "date_unit" })
    {
        values[name] = row->getChild<LLComboBox>(name)->getValue();
    }
    for (const char* name : { "value", "date_amount", "date_value" })
    {
        values[name] = row->getChild<LLLineEditor>(name)->getText();
    }
    return values;
}

static void kokua_set_criterion_row_values(LLPanel* row, const LLSD& values)
{
    for (const char* name : { "attribute", "operator", "operator_kind", "kind", "state", "operator_perm", "perm",
                              "operator_date", "date_unit" })
    {
        if (values.has(name))
        {
            row->getChild<LLComboBox>(name)->setValue(values[name]);
        }
    }
    for (const char* name : { "value", "date_amount", "date_value" })
    {
        row->getChild<LLLineEditor>(name)->setText(values[name].asString());
    }
}

// The rows a search text amounts to, one per part between + signs. A regular expression has none: it stays a text.
static LLSD kokua_text_rows(const std::string& text, LLInventoryFilter::ESearchType search_type)
{
    LLSD rows = LLSD::emptyArray();
    static LLCachedControl<bool> use_regex(gSavedSettings, "KokuaInventoryRegex", false);
    if (use_regex)
    {
        return rows;
    }
    for (size_t from = 0; from <= text.size(); )
    {
        const size_t to = std::min(text.find('+', from), text.size());
        std::string part = text.substr(from, to - from);
        LLStringUtil::trim(part);
        if (!part.empty())
        {
            LLSD values;
            values["attribute"] = search_type == LLInventoryFilter::SEARCHTYPE_DESCRIPTION ? "description"
                                : search_type == LLInventoryFilter::SEARCHTYPE_CREATOR ? "creator"
                                : search_type == LLInventoryFilter::SEARCHTYPE_UUID ? "uuid" : "name";
            values["operator"] = "contains";
            values["value"] = part;
            rows.append(values);
        }
        from = to + 1;
    }
    return rows;
}

// All the rows of a saved search: those of its text, of the searches saved with one, and its own
static LLSD kokua_saved_search_rows(const LLSD& search)
{
    LLSD rows = kokua_text_rows(search["text"].asString(), (LLInventoryFilter::ESearchType)search["search_type"].asInteger());
    for (const LLSD& values : llsd::inArray(search["rows"]))
    {
        rows.append(values);
    }
    return rows;
}

// The criterion of a row's values: 1 when it applies, 0 when it has no value yet, -1 when its date or number is invalid
static S32 kokua_criterion_from_values(const LLSD& values, LLInventoryFilter::SearchCriterion& criterion)
{
    const std::string attribute = values["attribute"].asString();
    if (attribute == "created")
    {
        criterion.mAttribute = LLInventoryFilter::SearchCriterion::ATTR_CREATED;
        const std::string comparison = values["operator_date"].asString();
        if (comparison == "within_last")
        {
            criterion.mOperator = LLInventoryFilter::SearchCriterion::OP_WITHIN_LAST;
            criterion.mValue = values["date_amount"].asString();
            S32 count = 0;
            const bool valid = LLStringUtil::convertToS32(criterion.mValue, count) && count > 0;
            criterion.mSeconds = (S64)count * values["date_unit"].asInteger();
            return valid ? 1 : criterion.mValue.empty() ? 0 : -1;
        }
        const bool after = comparison == "after";
        criterion.mOperator = after ? LLInventoryFilter::SearchCriterion::OP_AFTER : LLInventoryFilter::SearchCriterion::OP_BEFORE;
        criterion.mValue = values["date_value"].asString();
        const bool valid = kokua_start_of_day(criterion.mValue, after ? 1 : 0, criterion.mTime);
        return valid ? 1 : criterion.mValue.empty() ? 0 : -1;
    }
    if (attribute == "kind" || attribute == "state" || attribute == "permissions" || attribute == "next_owner_permissions")
    {
        const bool permissions = attribute == "permissions" || attribute == "next_owner_permissions";
        criterion.mAttribute = attribute == "permissions" ? LLInventoryFilter::SearchCriterion::ATTR_PERMISSIONS
                             : attribute == "next_owner_permissions" ? LLInventoryFilter::SearchCriterion::ATTR_NEXT_OWNER_PERMISSIONS
                             : attribute == "state" ? LLInventoryFilter::SearchCriterion::ATTR_STATE
                             : LLInventoryFilter::SearchCriterion::ATTR_KIND;
        const std::string comparison = values[permissions ? "operator_perm" : "operator_kind"].asString();
        criterion.mOperator = comparison == "is_not" ? LLInventoryFilter::SearchCriterion::OP_IS_NOT
                                                     : LLInventoryFilter::SearchCriterion::OP_IS;
        criterion.mValue = values[permissions ? "perm" : attribute].asString();
        return 1;
    }
    criterion.mAttribute = attribute == "description" ? LLInventoryFilter::SearchCriterion::ATTR_DESCRIPTION
                         : attribute == "creator" ? LLInventoryFilter::SearchCriterion::ATTR_CREATOR
                         : attribute == "uuid" ? LLInventoryFilter::SearchCriterion::ATTR_UUID
                         : LLInventoryFilter::SearchCriterion::ATTR_NAME;
    const std::string comparison = values["operator"].asString();
    criterion.mOperator = comparison == "begins_with" ? LLInventoryFilter::SearchCriterion::OP_BEGINS_WITH
                        : comparison == "is" ? LLInventoryFilter::SearchCriterion::OP_IS
                        : comparison == "is_not" ? LLInventoryFilter::SearchCriterion::OP_IS_NOT
                        : LLInventoryFilter::SearchCriterion::OP_CONTAINS;
    criterion.mValue = values["value"].asString();
    LLStringUtil::trim(criterion.mValue);    // a space typed at the end would match nothing, without a sign why
    return criterion.mValue.empty() ? 0 : 1;
}

// The rows with a value, to every inventory tab of this window. A row with an invalid date or number shows it in red
// and is left out.
void LLPanelMainInventory::applySearchCriteria()
{
    std::vector<LLInventoryFilter::SearchCriterion> criteria;
    for (LLPanel* row : mCriterionRows)
    {
        const LLSD values = kokua_criterion_row_values(row);
        LLInventoryFilter::SearchCriterion criterion;
        const S32 result = kokua_criterion_from_values(values, criterion);
        if (values["attribute"].asString() == "created")
        {
            const bool within = values["operator_date"].asString() == "within_last";
            LLLineEditor* field = row->getChild<LLLineEditor>(within ? "date_amount" : "date_value");
            field->setFgColor(KokuaRegex::stateColor(result < 0 ? KokuaRegex::STATE_INVALID : KokuaRegex::STATE_OK, "TextFgColor"));
        }
        if (result > 0)
        {
            criteria.push_back(criterion);
        }
    }

    // As the search text does: the open folders are kept when a search starts and come back when it ends
    const bool was_filtering = mActivePanel && mActivePanel->getFilter().isNotDefault();
    if (mActivePanel && !was_filtering && !criteria.empty())
    {
        mSavedFolderState->setApply(false);
        mActivePanel->getRootFolder()->applyFunctorRecursively(*mSavedFolderState);
    }

    if (!mSavedSearchShown.empty())
    {
        mActivePanel->getFilter().setSearchCriteria(criteria);  // only its own tab
    }
    else
    {
        forEachCriteriaFilter([&criteria](LLInventoryFilter& filter) { filter.setSearchCriteria(criteria); });
    }

    if (mActivePanel && was_filtering && !mActivePanel->getFilter().isNotDefault() && !mSingleFolderMode)
    {
        mSavedFolderState->setApply(true);
        mActivePanel->getRootFolder()->applyFunctorRecursively(*mSavedFolderState);
        LLOpenFoldersWithSelection opener;
        mActivePanel->getRootFolder()->applyFunctorRecursively(opener);
        mActivePanel->getRootFolder()->scrollToShowSelection();
    }
}

// A row as the tooltip of a saved search shows it, with the labels the user sees: (Kind is Object)
static std::string kokua_criterion_row_query(LLPanel* row)
{
    auto label = [row](const char* name) { return row->getChild<LLComboBox>(name)->getSelectedItemLabel(); };
    const std::string attribute = row->getChild<LLComboBox>("attribute")->getValue().asString();
    std::string query = label("attribute") + " ";
    if (attribute == "created")
    {
        if (row->getChild<LLComboBox>("operator_date")->getValue().asString() == "within_last")
        {
            query += label("operator_date") + " " + row->getChild<LLLineEditor>("date_amount")->getText() + " " + label("date_unit");
        }
        else
        {
            query += label("operator_date") + " " + row->getChild<LLLineEditor>("date_value")->getText();
        }
    }
    else if (attribute == "kind" || attribute == "state")
    {
        query += label("operator_kind") + " " + label(attribute.c_str());
    }
    else if (attribute == "permissions" || attribute == "next_owner_permissions")
    {
        query += label("operator_perm") + " " + label("perm");
    }
    else
    {
        std::string value = row->getChild<LLLineEditor>("value")->getText();
        LLStringUtil::trim(value);
        query += label("operator") + " \"" + value + "\"";
    }
    return "(" + query + ")";
}

// Save: asks for the name of the tab
void LLPanelMainInventory::onSaveSearch()
{
    LLSD args;
    args["NAME"] = "";
    LLHandle<LLPanel> handle = getHandle();
    LLNotificationsUtil::add("KokuaSaveSearch", args, LLSD(), [handle](const LLSD& notification, const LLSD& response)
        {
            if (LLPanelMainInventory* self = dynamic_cast<LLPanelMainInventory*>(handle.get()))
            {
                self->onSaveSearchName(notification, response);
            }
        });
}

// The search as it is now, under that name: one word of up to 8 characters; the same name, in any case, replaces it
void LLPanelMainInventory::onSaveSearchName(const LLSD& notification, const LLSD& response)
{
    if (LLNotificationsUtil::getSelectedOption(notification, response) != 0 || !mActivePanel)
    {
        return;
    }
    std::string name = response["message"].asString();
    LLStringUtil::trim(name);
    const size_t length = utf8str_to_wstring(name).size();
    if (length == 0 || length > 8 || name.find_first_of(" \t") != std::string::npos)
    {
        LLNotificationsUtil::add("KokuaSaveSearchBadName");
        return;
    }

    // As the Finder, the text becomes the first rows: the field of the new tab is empty, to search in its results
    LLSD rows = kokua_text_rows(mFilterSubString, mActivePanel->getSearchType());
    const bool text_in_rows = rows.size() > 0;
    std::vector<std::string> query;
    if (!mFilterSubString.empty())
    {
        query.push_back("(" + mSearchTypeCombo->getSelectedItemLabel() + " \"" + mFilterSubString + "\")");
    }
    for (LLPanel* row : mCriterionRows)
    {
        const LLSD values = kokua_criterion_row_values(row);
        LLInventoryFilter::SearchCriterion criterion;
        if (kokua_criterion_from_values(values, criterion) > 0)
        {
            rows.append(values);
            query.push_back(kokua_criterion_row_query(row));
        }
    }
    std::string query_text;
    for (const std::string& part : query)
    {
        query_text += (query_text.empty() ? "" : " && ") + part;
    }

    LLSD entry;
    entry["name"] = name;
    entry["text"] = text_in_rows ? std::string() : mFilterSubString;
    entry["search_type"] = (S32)mActivePanel->getSearchType();
    entry["rows"] = rows;
    entry["query"] = query_text;
    // Saved again on a folder tab, under any name: the search stays in that folder
    auto shown = mSavedSearchPanels.find(mSavedSearchShown);
    if (shown != mSavedSearchPanels.end() && shown->second.second.has("folder"))
    {
        entry["folder"] = shown->second.second["folder"];
    }

    LLSD searches = gSavedPerAccountSettings.getLLSD("KokuaSavedSearches");
    LLSD updated = LLSD::emptyArray();
    bool replaced = false;
    if (searches.isArray())
    {
        for (const LLSD& search : llsd::inArray(searches))
        {
            if (LLStringUtil::compareInsensitive(search["name"].asString(), name) == 0)
            {
                updated.append(entry);
                replaced = true;
            }
            else
            {
                updated.append(search);
            }
        }
    }
    if (!replaced)
    {
        updated.append(entry);
    }
    // The search goes on in its own tab: the other tabs are left without it
    if (mSavedSearchShown.empty())
    {
        if (!mFilterSubString.empty())
        {
            onFilterEdit(LLStringUtil::null);
        }
        if (mSearchCriteriaPanel->getVisible())
        {
            toggleSearchCriteria();     // hiding the criteria clears them
        }
    }
    gSavedPerAccountSettings.setLLSD("KokuaSavedSearches", updated);    // every inventory window updates its tabs

    auto it = mSavedSearchPanels.find(name);
    if (it != mSavedSearchPanels.end())
    {
        mFilterTabs->selectTabPanel(it->second.first);
        if (mFilterEditor)
        {
            mFilterEditor->setFocus(true);  // to search in its results
        }
    }
}

// One tab per saved search, after Favorites, with a close button and a tooltip of what it looks for. With the search
// criteria off, no tabs; the searches stay.
void LLPanelMainInventory::syncSavedSearchTabs()
{
    const LLSD searches = gSavedPerAccountSettings.getLLSD("KokuaSavedSearches");
    const bool show_searches = gSavedSettings.getBOOL("KokuaInventorySearchFilters");
    const bool show_folders = gSavedSettings.getBOOL("KokuaInventoryFolderTabs");
    std::set<std::string> names;
    bool reload = false;    // the search of the tab shown changed
    if (searches.isArray())
    {
        for (const LLSD& search : llsd::inArray(searches))
        {
            const std::string name = search["name"].asString();
            const bool is_folder = search.has("folder");
            if (name.empty() || !(is_folder ? show_folders : show_searches) || !names.insert(name).second)
            {
                continue;
            }
            auto it = mSavedSearchPanels.find(name);
            if (it != mSavedSearchPanels.end() && it->second.second == search)
            {
                continue;   // unchanged: its tab keeps filtering as it was
            }
            if (it != mSavedSearchPanels.end() && it->second.second["folder"].asUUID() != search["folder"].asUUID())
            {
                // another root: a new panel
                LLInventoryPanel* old_panel = it->second.first;
                mSavedSearchPanels.erase(it);
                it = mSavedSearchPanels.end();
                if (mFilterTabs->getCurrentPanel() == old_panel)
                {
                    mFilterTabs->selectTabPanel(mAllItemsPanel);
                }
                mFilterTabs->removeTabPanel(old_panel);
                doOnIdleOneTime([old_panel]() { delete old_panel; });
            }
            LLInventoryPanel* panel = nullptr;
            if (it != mSavedSearchPanels.end())
            {
                panel = it->second.first;
            }
            else
            {
                panel = is_folder ? kokua_create_folder_tab_panel(search["folder"].asUUID())
                                  : LLUICtrlFactory::getInstance()->createFromFile<LLInventoryPanel>("panel_kokua_saved_search.xml",
                                                                                         nullptr, LLDefaultChildRegistry::instance());
                if (!panel)
                {
                    continue;
                }
                mFilterTabs->addTabPanel(LLTabContainer::TabPanelParams().panel(panel).label(name).select_tab(false));
                if (LLButton* tab_button = mFilterTabs->getTabButton(panel))
                {
                    const S32 CLOSE_SIZE = 12;
                    mFilterTabs->fitTabToLabel(panel, CLOSE_SIZE + 6);
                    const LLRect tab_rect = tab_button->getRect();
                    LLButton::Params params;
                    params.name("kokua_close_tab");
                    params.image_unselected.name("Icon_Close_Foreground");
                    params.image_selected.name("Icon_Close_Press");
                    params.image_pressed.name("Icon_Close_Press");
                    const S32 left = tab_rect.getWidth() - CLOSE_SIZE - 5;
                    const S32 bottom = (tab_rect.getHeight() - CLOSE_SIZE) / 2;
                    params.rect(LLRect(left, bottom + CLOSE_SIZE, left + CLOSE_SIZE, bottom));
                    params.follows.flags(FOLLOWS_RIGHT | FOLLOWS_BOTTOM);
                    params.tab_stop(false);
                    params.tool_tip(LLTrans::getString("KokuaCloseTab"));
                    LLButton* close = LLUICtrlFactory::create<LLButton>(params);
                    // On mouse down: the tab container takes the mouse up for itself. Closed once the click is over.
                    LLHandle<LLPanel> handle = getHandle();
                    close->setMouseDownCallback([handle, name](LLUICtrl*, const LLSD&)
                        {
                            doOnIdleOneTime([handle, name]()
                                {
                                    if (LLPanelMainInventory* self = dynamic_cast<LLPanelMainInventory*>(handle.get()))
                                    {
                                        self->closeSavedSearch(name);
                                    }
                                });
                        });
                    tab_button->addChild(close);
                    tab_button->setRightHPad(CLOSE_SIZE + 6);
                    tab_button->setHandleRightMouse(true);
                    tab_button->setRightMouseDownCallback([this, name](LLUICtrl* ctrl, S32 x, S32 y, MASK)
                        {
                            showSavedSearchMenu(name, ctrl, x, y);
                        });
                }
            }
            mSavedSearchPanels[name] = std::make_pair(panel, search);

            applySavedSearch(panel, search);
            reload = reload || name == mSavedSearchShown;
            if (LLButton* tab_button = mFilterTabs->getTabButton(panel))
            {
                std::string tooltip = search["query"].asString();
                if (is_folder)
                {
                    tooltip = kokua_folder_tab_path(search["folder"].asUUID()) + (tooltip.empty() ? "" : "\n" + tooltip);
                }
                tab_button->setToolTip(tooltip);
            }
        }
    }

    // The tabs of searches that are gone
    for (auto it = mSavedSearchPanels.begin(); it != mSavedSearchPanels.end(); )
    {
        if (names.count(it->first))
        {
            ++it;
            continue;
        }
        LLInventoryPanel* panel = it->second.first;
        it = mSavedSearchPanels.erase(it);
        if (mFilterTabs->getCurrentPanel() == panel)
        {
            mFilterTabs->selectTabPanel(mAllItemsPanel);
        }
        mFilterTabs->removeTabPanel(panel);
        doOnIdleOneTime([panel]() { delete panel; });
    }
    updateSavedSearchMode(reload);
}

// The criteria of a saved search to its tab, without the changes made there
void LLPanelMainInventory::applySavedSearch(LLInventoryPanel* panel, const LLSD& search)
{
    static LLCachedControl<bool> use_regex(gSavedSettings, "KokuaInventoryRegex", false);
    const LLSD rows = kokua_saved_search_rows(search);
    panel->getFilter().setUseRegex(use_regex);
    panel->setSearchType((LLInventoryFilter::ESearchType)search["search_type"].asInteger());
    panel->setFilterSubString(use_regex ? search["text"].asString() : std::string());
    std::vector<LLInventoryFilter::SearchCriterion> criteria;
    for (const LLSD& values : llsd::inArray(rows))
    {
        LLInventoryFilter::SearchCriterion criterion;
        if (kokua_criterion_from_values(values, criterion) > 0)
        {
            criteria.push_back(criterion);
        }
    }
    panel->getFilter().setSearchCriteria(criteria);
}

// Closing a tab removes its search, from every inventory window
void LLPanelMainInventory::closeSavedSearch(const std::string& name)
{
    if (gFocusMgr.getMouseCapture() == mFilterTabs)
    {
        gFocusMgr.setMouseCapture(nullptr);     // the click on the close button must not select another tab
    }
    const LLSD searches = gSavedPerAccountSettings.getLLSD("KokuaSavedSearches");
    if (!searches.isArray())
    {
        return;
    }
    LLSD updated = LLSD::emptyArray();
    for (const LLSD& search : llsd::inArray(searches))
    {
        if (search["name"].asString() != name)
        {
            updated.append(search);
        }
    }
    gSavedPerAccountSettings.setLLSD("KokuaSavedSearches", updated);
}

void LLPanelMainInventory::showSavedSearchMenu(const std::string& name, LLUICtrl* tab_button, S32 x, S32 y)
{
    mSavedSearchMenuName = name;
    LLContextMenu* menu = mSavedSearchMenuHandle.get();
    if (!menu)
    {
        LLUICtrl::CommitCallbackRegistry::ScopedRegistrar registrar;
        registrar.add("KokuaSavedSearch.Close", [this](LLUICtrl*, const LLSD&) { closeSavedSearch(mSavedSearchMenuName); });
        menu = LLUICtrlFactory::getInstance()->createFromFile<LLContextMenu>("menu_kokua_saved_search_tab.xml",
                                                                             LLMenuGL::sMenuContainer,
                                                                             LLViewerMenuHolderGL::child_registry_t::instance());
        if (!menu)
        {
            return;
        }
        mSavedSearchMenuHandle = menu->getHandle();
    }
    menu->buildDrawLabels();
    menu->updateParent(LLMenuGL::sMenuContainer);
    LLMenuGL::showPopup(tab_button, menu, x, y);
}

// The tab bar is as high as its tabs: the point is at that height, past the tabs
bool LLPanelMainInventory::isOnEmptyTabBar(S32 x, S32 y)
{
    if (!mFilterTabs || !mFilterTabs->getVisible() || mFilterTabs->getTabCount() == 0)
    {
        return false;
    }
    bool in_bar = false;
    for (S32 index = 0; index < mFilterTabs->getTabCount(); ++index)
    {
        LLButton* button = mFilterTabs->getTabButton(mFilterTabs->getPanelByIndex(index));
        if (!button || !button->getVisible())
        {
            continue;
        }
        S32 local_x, local_y;
        localPointToOtherView(x, y, &local_x, &local_y, button);
        if (button->pointInView(local_x, local_y))
        {
            return false;   // on a tab: LL's drop, which opens it
        }
        in_bar = in_bar || (local_y >= 0 && local_y < button->getRect().getHeight());
    }
    S32 tabs_x, tabs_y;
    localPointToOtherView(x, y, &tabs_x, &tabs_y, mFilterTabs);
    return in_bar && mFilterTabs->pointInView(tabs_x, tabs_y);
}

// Asks for the name of the tab, the folder's to start with
void LLPanelMainInventory::onFolderTabDrop(const LLUUID& folder_id)
{
    LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    if (!cat)
    {
        return;
    }
    LLSD args;
    args["NAME"] = utf8str_truncate(cat->getName(), 16);
    LLHandle<LLPanel> handle = getHandle();
    LLNotificationsUtil::add("KokuaFolderTab", args, LLSD(), [handle, folder_id](const LLSD& notification, const LLSD& response)
        {
            if (LLPanelMainInventory* self = dynamic_cast<LLPanelMainInventory*>(handle.get()))
            {
                self->onFolderTabName(folder_id, notification, response);
            }
        });
}

// The folder's tab under that name; the same name, in any case, replaces a tab
void LLPanelMainInventory::onFolderTabName(const LLUUID& folder_id, const LLSD& notification, const LLSD& response)
{
    if (LLNotificationsUtil::getSelectedOption(notification, response) != 0 || kokua_folder_tab_gone(folder_id))
    {
        return;
    }
    std::string name = response["message"].asString();
    LLStringUtil::trim(name);
    if (name.empty())
    {
        return;
    }
    LLSD entry;
    entry["name"] = name;
    entry["folder"] = folder_id;
    entry["text"] = std::string();
    entry["search_type"] = (S32)LLInventoryFilter::SEARCHTYPE_NAME;
    entry["rows"] = LLSD::emptyArray();
    entry["query"] = std::string();

    LLSD searches = gSavedPerAccountSettings.getLLSD("KokuaSavedSearches");
    LLSD updated = LLSD::emptyArray();
    bool replaced = false;
    if (searches.isArray())
    {
        for (const LLSD& search : llsd::inArray(searches))
        {
            if (LLStringUtil::compareInsensitive(search["name"].asString(), name) == 0)
            {
                if (!replaced)
                {
                    updated.append(entry);
                }
                replaced = true;
            }
            else
            {
                updated.append(search);
            }
        }
    }
    if (!replaced)
    {
        updated.append(entry);
    }
    gSavedPerAccountSettings.setLLSD("KokuaSavedSearches", updated);    // every inventory window updates its tabs

    auto it = mSavedSearchPanels.find(name);
    if (it != mSavedSearchPanels.end())
    {
        mFilterTabs->selectTabPanel(it->second.first);
    }
}

bool LLPanelMainInventory::isSavedSearchPanel(const LLPanel* panel) const
{
    for (const auto& saved : mSavedSearchPanels)
    {
        if (saved.second.first == panel)
        {
            return true;
        }
    }
    return false;
}

// A saved search tab has its own text, which starts empty, and criteria, which the + button shows. Back on another
// tab, the text and criteria that were there come back. reload: the search of the tab shown was saved again.
void LLPanelMainInventory::updateSavedSearchMode(bool reload)
{
    std::string name;
    for (const auto& saved : mSavedSearchPanels)
    {
        if (saved.second.first == mActivePanel)
        {
            name = saved.first;
        }
    }
    if (name == mSavedSearchShown && !reload)
    {
        return;
    }
    if (mSavedSearchShown.empty())
    {
        mMainCriterionRows = LLSD::emptyArray();
        for (LLPanel* row : mCriterionRows)
        {
            mMainCriterionRows.append(kokua_criterion_row_values(row));
        }
        mMainCriteriaVisible = mSearchCriteriaPanel->getVisible();
        mMainFilterSubString = mFilterSubString;
    }
    else if (name != mSavedSearchShown)
    {
        auto left = mSavedSearchPanels.find(mSavedSearchShown);
        if (left != mSavedSearchPanels.end())
        {
            applySavedSearch(left->second.first, left->second.second);  // as it was saved
        }
    }

    const bool same_tab = name == mSavedSearchShown;
    mSavedSearchShown = name;
    const bool saved = !name.empty();
    clearCriterionRows();
    const LLSD rows = saved ? kokua_saved_search_rows(mSavedSearchPanels[name].second) : mMainCriterionRows;
    for (const LLSD& values : llsd::inArray(rows))
    {
        addCriterionRow(nullptr, values);
    }
    mFilterSubString = saved ? mActivePanel->getFilterSubString() : mMainFilterSubString;
    if (mFilterEditor)
    {
        mFilterEditor->setText(mFilterSubString);
    }
    const bool visible = !saved ? mMainCriteriaVisible : same_tab && mSearchCriteriaPanel->getVisible() && !mCriterionRows.empty();
    showSearchCriteria(visible);
    layoutSearchCriteria();
    updateSearchCriteriaEnabled();
}
// </Kokua>

bool LLPanelMainInventory::handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                                         EDragAndDropType cargo_type,
                                         void* cargo_data,
                                         EAcceptance* accept,
                                         std::string& tooltip_msg)
{
    if (mFilterTabs)
    {
        // Check to see if we are auto scrolling from the last frame
        LLInventoryPanel* panel = (LLInventoryPanel*)this->getActivePanel();
        bool needsToScroll = panel->getScrollableContainer()->canAutoScroll(x, y);
        if (needsToScroll)
        {
            mFilterTabs->startDragAndDropDelayTimer();
        }
    }

    // <Kokua> In single folder view, the strip under the toolbar drops into the open folder,
    // the same as dropping on an item of the list, even when the list is full of subfolders
    if (mSingleFolderMode && mSFDropZone && mSFDropZone->getVisible())
    {
        S32 local_x, local_y;
        localPointToOtherView(x, y, &local_x, &local_y, mSFDropZone);
        LLFolderView* root = mCombinationInventoryPanel->getRootFolder();
        if (mSFDropZone->pointInView(local_x, local_y) && root && root->getViewModelItem())
        {
            mSFDropZoneHoverFrame = LLFrameTimer::getFrameCount();
            bool accepted = root->getViewModelItem()->dragOrDrop(mask, drop, cargo_type, cargo_data, tooltip_msg);
            *accept = accepted ? ACCEPT_YES_MULTI : ACCEPT_NO;
            if (accepted)
            {
                mSFOpenFolderDropFrame = mSFDropZoneHoverFrame;
            }
            return true;
        }
    }
    // </Kokua>

    // <Kokua> A folder dropped on the empty part of the tab bar becomes a tab with that folder as its root
    if (cargo_type == DAD_CATEGORY && cargo_data && gSavedSettings.getBOOL("KokuaInventoryFolderTabs")
        && !mSingleFolderMode && isOnEmptyTabBar(x, y))
    {
        const LLUUID folder_id = static_cast<LLInventoryObject*>(cargo_data)->getUUID();
        if (gInventory.getCategory(folder_id) && !kokua_folder_tab_gone(folder_id))
        {
            *accept = ACCEPT_YES_SINGLE;
            tooltip_msg = LLTrans::getString("KokuaFolderTabDrop");
            if (drop)
            {
                onFolderTabDrop(folder_id);
            }
        }
        else
        {
            *accept = ACCEPT_NO;
        }
        return true;
    }
    // </Kokua>

    bool handled = LLPanel::handleDragAndDrop(x, y, mask, drop, cargo_type, cargo_data, accept, tooltip_msg);

    // <Kokua> In single folder view, a drop on an item or on the empty space goes into the open
    // folder, which has no row to light up: remember it so draw() outlines the whole list
    if (handled && !drop && mSingleFolderMode && !isGalleryViewMode()
        && (*accept == ACCEPT_YES_MULTI || *accept == ACCEPT_YES_SINGLE || *accept == ACCEPT_YES_COPY_MULTI
            || *accept == ACCEPT_YES_COPY_SINGLE))
    {
        LLFolderView* root = mCombinationInventoryPanel->getRootFolder();
        S32 local_x, local_y;
        localPointToOtherView(x, y, &local_x, &local_y, mCombinationInventoryPanel);
        bool over_subfolder = false;
        if (root && mCombinationInventoryPanel->pointInView(local_x, local_y))
        {
            for (auto it = root->getFoldersBegin(); it != root->getFoldersEnd(); ++it)
            {
                LLFolderViewFolder* folder = *it;
                S32 folder_x, folder_y;
                localPointToOtherView(x, y, &folder_x, &folder_y, folder);
                if (folder->getVisible() && folder->pointInView(folder_x, folder_y))
                {
                    over_subfolder = true;
                    break;
                }
            }
            if (!over_subfolder)
            {
                mSFOpenFolderDropFrame = LLFrameTimer::getFrameCount();
            }
        }
    }
    // </Kokua>

    return handled;
}

// virtual
void LLPanelMainInventory::changed(U32)
{
    updateItemcountText();
}

void LLPanelMainInventory::setFocusOnFilterEditor()
{
    if (mFilterEditor)
    {
        mFilterEditor->setFocus(true);
    }
}

// virtual
void LLPanelMainInventory::draw()
{
    // <Kokua> Finder-like search criteria
    checkSearchCriteriaState();
    if (mSaveSearchBtn->getVisible() != canSaveSearch())
    {
        updateSearchCriteriaEnabled();  // the text came or went
    }
    // </Kokua>

    static LLCachedControl<bool> s_transfer(gSavedSettings, "InventoryFilterTransfer", false);
//MK
    if (gRRenabled && gAgent.mRRInterface.mContainsShowinv)
    {
        LLFloater* parent_floater = gFloaterView->getParentFloater(this);
        if (parent_floater)
        {
            parent_floater->closeFloater(false);
        }
        return;
    }
//mk
    // <Kokua> Light up the drop strip while something is dragged over it
    if (mSFDropZone)
    {
        mSFDropZone->setBackgroundVisible(LLFrameTimer::getFrameCount() - mSFDropZoneHoverFrame <= 1);
    }
    // </Kokua>
    if (mActivePanel && mFilterEditor)
    {
        mFilterEditor->setText(mFilterSubString);
        updateRegexState(); // <Kokua/> boost can give up on a pattern while filtering
    }
    if (mActivePanel && mResortActivePanel)
    {
        // EXP-756: Force resorting of the list the first time we draw the list:
        // In the case of date sorting, we don't have enough information at initialization time
        // to correctly sort the folders. Later manual resort doesn't do anything as the order value is
        // set correctly. The workaround is to reset the order to alphabetical (or anything) then to the correct order.
        U32 order = mActivePanel->getSortOrder();
        mActivePanel->setSortOrder(LLInventoryFilter::SO_NAME);
        mActivePanel->setSortOrder(order);
        mResortActivePanel = false;
    }
    if (s_transfer)
    {
        mActivePanel->setFilterPermMask(PERM_TRANSFER);
    }
    else
    {
        mActivePanel->setFilterPermMask(PERM_NONE);
    }
    if (mWornItemsPanel && mUpdateWornTimer.getStarted() && (mUpdateWornTimer.getElapsedTimeF32() > 1))
    {
        mUpdateWornTimer.stop();
        mWornItemsPanel->getFilter().setModified(LLFolderViewFilter::FILTER_MORE_RESTRICTIVE);
    }
    LLPanel::draw();

    // <Kokua> Outline the list while a drag would drop into the open folder
    if (mSingleFolderMode && LLFrameTimer::getFrameCount() - mSFOpenFolderDropFrame <= 1)
    {
        static LLUIColor kokua_color = LLUIColorTable::instance().getColor("Kokua", LLColor4::purple);
        LLRect list_rect;
        mCombinationInventoryPanel->localRectToOtherView(mCombinationInventoryPanel->getLocalRect(), &list_rect, this);
        gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
        gl_rect_2d(list_rect.mLeft, list_rect.mTop, list_rect.mRight, list_rect.mBottom, kokua_color.get(), false);
        gl_rect_2d(list_rect.mLeft + 1, list_rect.mTop - 1, list_rect.mRight - 1, list_rect.mBottom + 1, kokua_color.get(), false);
    }
    // </Kokua>
    updateItemcountText();
    updateCombinationVisibility();
}

void LLPanelMainInventory::updateItemcountText()
{
    bool update = false;
    if (mSingleFolderMode)
    {
        LLInventoryModel::cat_array_t* cats;
        LLInventoryModel::item_array_t* items;

        gInventory.getDirectDescendentsOf(getCurrentSFVRoot(), cats, items);
        S32 item_count = items ? (S32)items->size() : 0;
        S32 cat_count = cats ? (S32)cats->size() : 0;

        if (mItemCount != item_count)
        {
            mItemCount = item_count;
            update = true;
        }
        if (mCategoryCount != cat_count)
        {
            mCategoryCount = cat_count;
            update = true;
        }
    }
    else
    {
        if (mItemCount != gInventory.getItemCount())
        {
            mItemCount = gInventory.getItemCount();
            update = true;
        }

        if (mCategoryCount != gInventory.getCategoryCount())
        {
            mCategoryCount = gInventory.getCategoryCount();
            update = true;
        }

        EFetchState currentFetchState{ EFetchState::Unknown };
        if (LLInventoryModelBackgroundFetch::instance().folderFetchActive())
        {
            currentFetchState = EFetchState::Fetching;
        }
        else if (LLInventoryModelBackgroundFetch::instance().isEverythingFetched())
        {
            currentFetchState = EFetchState::Complete;
        }

        if (mLastFetchState != currentFetchState)
        {
            mLastFetchState = currentFetchState;
            update = true;
        }
    }

    if (mLastFilterText != getFilterText())
    {
        mLastFilterText = getFilterText();
        update = true;
    }

    if (update)
    {
        mItemCountString = "";
        LLLocale locale(LLLocale::USER_LOCALE);
        LLResMgr::getInstance()->getIntegerString(mItemCountString, mItemCount);

        mCategoryCountString = "";
        LLResMgr::getInstance()->getIntegerString(mCategoryCountString, mCategoryCount);

        LLStringUtil::format_map_t string_args;
        string_args["[ITEM_COUNT]"] = mItemCountString;
        string_args["[CATEGORY_COUNT]"] = mCategoryCountString;
        string_args["[FILTER]"] = mLastFilterText;

        std::string text = "";

        if (mSingleFolderMode)
        {
            text = getString("ItemcountCompleted", string_args);
        }
        else
        {
            switch (mLastFetchState)
            {
            case EFetchState::Fetching:
                text = getString("ItemcountFetching", string_args);
                break;
            case EFetchState::Complete:
                text = getString("ItemcountCompleted", string_args);
                break;
            default:
                text = getString("ItemcountUnknown", string_args);
                break;
            }
        }

        mCounterCtrl->setValue(text);
        mCounterCtrl->setToolTip(text);
    }
}

void LLPanelMainInventory::onFocusReceived()
{
    LLSidepanelInventory *sidepanel_inventory = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory");
    if (!sidepanel_inventory)
    {
        LL_WARNS() << "Could not find Inventory Panel in My Inventory floater" << LL_ENDL;
        return;
    }

    sidepanel_inventory->clearSelections(false, true);
}

void LLPanelMainInventory::setFilterTextFromFilter()
{
    mFilterText = getCurrentFilter().getFilterText();
}

void LLPanelMainInventory::toggleFindOptions()
{
    LLFloater *floater = getFinder();
    if (!floater)
    {
        LLFloaterInventoryFinder * finder = new LLFloaterInventoryFinder(this);
        mFinderHandle = finder->getHandle();
        finder->openFloater();

        LLFloater* parent_floater = gFloaterView->getParentFloater(this);
        if (parent_floater)
            parent_floater->addDependentFloater(mFinderHandle);

        if (!LLInventoryModelBackgroundFetch::instance().inventoryFetchStarted())
        {
            llassert(false); // this should have been done on startup
            LLInventoryModelBackgroundFetch::instance().start();
        }

        if (mSingleFolderMode)
        {
            finder->setTitle(getLocalizedRootName());
        }
    }
    else
    {
        floater->closeFloater();
    }
}

void LLPanelMainInventory::setSelectCallback(const LLFolderView::signal_t::slot_type& cb)
{
    mAllItemsPanel->setSelectCallback(cb);
    mRecentPanel->setSelectCallback(cb);
}

void LLPanelMainInventory::onSelectionChange(LLInventoryPanel *panel, const std::deque<LLFolderViewItem*>& items, bool user_action)
{
    updateListCommands();
    panel->onSelectionChange(items, user_action);
}

///----------------------------------------------------------------------------
/// LLFloaterInventoryFinder
///----------------------------------------------------------------------------

LLFloaterInventoryFinder* LLPanelMainInventory::getFinder()
{
    return (LLFloaterInventoryFinder*)mFinderHandle.get();
}


LLFloaterInventoryFinder::LLFloaterInventoryFinder(LLPanelMainInventory* inventory_view) :
    LLFloater(LLSD()),
    mPanelMainInventory(inventory_view),
    mFilter(&inventory_view->getPanel()->getFilter())
{
    buildFromFile("floater_inventory_view_finder.xml");
    updateElementsFromFilter();
}

bool LLFloaterInventoryFinder::postBuild()
{
    const LLRect& viewrect = mPanelMainInventory->getRect();
    setRect(LLRect(viewrect.mLeft - getRect().getWidth(), viewrect.mTop, viewrect.mLeft, viewrect.mTop - getRect().getHeight()));

    childSetAction("All", [this](LLUICtrl*, const LLSD&) { selectAllTypes(); });
    childSetAction("None", [this](LLUICtrl*, const LLSD&) { selectNoTypes(); });

    mSpinSinceHours = getChild<LLSpinCtrl>("spin_hours_ago");
    mSpinSinceHours->setCommitCallback([this](LLUICtrl*, const LLSD&) { onTimeAgo(); });

    mSpinSinceDays = getChild<LLSpinCtrl>("spin_days_ago");
    mSpinSinceDays->setCommitCallback([this](LLUICtrl*, const LLSD&) { onTimeAgo(); });

    mCreatorSelf = getChild<LLCheckBoxCtrl>("check_created_by_me");
    mCreatorOthers = getChild<LLCheckBoxCtrl>("check_created_by_others");
    mCreatorSelf->setCommitCallback(boost::bind(&LLFloaterInventoryFinder::onCreatorSelfFilterCommit, this));
    mCreatorOthers->setCommitCallback(boost::bind(&LLFloaterInventoryFinder::onCreatorOtherFilterCommit, this));

    mCheckAnimation = getChild<LLCheckBoxCtrl>("check_animation");
    mCheckCallingCard = getChild<LLCheckBoxCtrl>("check_calling_card");
    mCheckClothing = getChild<LLCheckBoxCtrl>("check_clothing");
    mCheckGesture = getChild<LLCheckBoxCtrl>("check_gesture");
    mCheckLandmark = getChild<LLCheckBoxCtrl>("check_landmark");
    mCheckMaterial = getChild<LLCheckBoxCtrl>("check_material");
    mCheckNotecard = getChild<LLCheckBoxCtrl>("check_notecard");
    mCheckObject = getChild<LLCheckBoxCtrl>("check_object");
    mCheckScript = getChild<LLCheckBoxCtrl>("check_script");
    mCheckSounds = getChild<LLCheckBoxCtrl>("check_sound");
    mCheckTexture = getChild<LLCheckBoxCtrl>("check_texture");
    mCheckSnapshot = getChild<LLCheckBoxCtrl>("check_snapshot");
    mCheckSettings = getChild<LLCheckBoxCtrl>("check_settings");
    mCheckShowEmpty = getChild<LLCheckBoxCtrl>("check_show_empty");
    mCheckSinceLogoff = getChild<LLCheckBoxCtrl>("check_since_logoff");

    mRadioDateSearchDirection = getChild<LLRadioGroup>("date_search_direction");

    childSetAction("Close", [this](LLUICtrl*, const LLSD&) { onCloseBtn(); });

    updateElementsFromFilter();

    return true;
}

void LLFloaterInventoryFinder::onTimeAgo()
{
    if (mSpinSinceDays->get() || mSpinSinceHours->get())
    {
        mCheckSinceLogoff->setValue(false);

        U32 days = (U32)mSpinSinceDays->get();
        U32 hours = (U32)mSpinSinceHours->get();
        if (hours >= 24)
        {
            // Try to handle both cases of spinner clicking and text input in a sensible fashion as best as possible.
            // There is no way to tell if someone has clicked the spinner to get to 24 or input 24 manually, so in
            // this case add to days.  Any value > 24 means they have input the hours manually, so do not add to the
            // current day value.
            if (24 == hours)  // Got to 24 via spinner clicking or text input of 24
            {
                days = days + hours / 24;
            }
            else    // Text input, so do not add to days
            {
                days = hours / 24;
            }
            hours = (U32)hours % 24;
            mSpinSinceHours->setFocus(false);
            mSpinSinceDays->setFocus(false);
            mSpinSinceDays->set((F32)days);
            mSpinSinceHours->set((F32)hours);
            mSpinSinceHours->setFocus(true);
        }
    }
}

void LLFloaterInventoryFinder::changeFilter(LLInventoryFilter* filter)
{
    mFilter = filter;
    updateElementsFromFilter();
}

void LLFloaterInventoryFinder::updateElementsFromFilter()
{
    if (!mFilter)
        return;

    // Get data needed for filter display
    U32 filter_types = (U32)mFilter->getFilterObjectTypes();
    LLInventoryFilter::EFolderShow show_folders = mFilter->getShowFolderState();
    U32 hours = mFilter->getHoursAgo();
    U32 date_search_direction = mFilter->getDateSearchDirection();

    LLInventoryFilter::EFilterCreatorType filter_creator = mFilter->getFilterCreatorType();
    bool show_created_by_me = ((filter_creator == LLInventoryFilter::FILTERCREATOR_ALL) || (filter_creator == LLInventoryFilter::FILTERCREATOR_SELF));
    bool show_created_by_others = ((filter_creator == LLInventoryFilter::FILTERCREATOR_ALL) || (filter_creator == LLInventoryFilter::FILTERCREATOR_OTHERS));

    // update the ui elements
    setTitle(mFilter->getName());

    mCheckAnimation->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_ANIMATION));
    mCheckCallingCard->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_CALLINGCARD));
    mCheckClothing->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_WEARABLE));
    mCheckGesture->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_GESTURE));
    mCheckLandmark->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_LANDMARK));
    mCheckMaterial->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_MATERIAL));
    mCheckNotecard->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_NOTECARD));
    mCheckObject->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_OBJECT));
    mCheckScript->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_LSL));
    mCheckSounds->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_SOUND));
    mCheckTexture->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_TEXTURE));
    mCheckSnapshot->setValue((S32) (filter_types & 0x1 << LLInventoryType::IT_SNAPSHOT));
    mCheckSettings->setValue((S32)(filter_types & 0x1 << LLInventoryType::IT_SETTINGS));
    getChild<LLUICtrl>("check_transferrable")->setValue(mFilter->isTransferrable());
    mCheckShowEmpty->setValue(show_folders == LLInventoryFilter::SHOW_ALL_FOLDERS);

    mCreatorSelf->setValue(show_created_by_me);
    mCreatorOthers->setValue(show_created_by_others);

    mCheckSinceLogoff->setValue(mFilter->isSinceLogoff());
    mSpinSinceHours->set((F32)(hours % 24));
    mSpinSinceDays->set((F32)(hours / 24));
    mRadioDateSearchDirection->setSelectedIndex(date_search_direction);
}

void LLFloaterInventoryFinder::draw()
{
    U64 filter = 0xffffffffffffffffULL;
    bool filtered_by_all_types = true;

    if (!mCheckAnimation->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_ANIMATION);
        filtered_by_all_types = false;
    }

    if (!mCheckCallingCard->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_CALLINGCARD);
        filtered_by_all_types = false;
    }

    if (!mCheckClothing->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_WEARABLE);
        filtered_by_all_types = false;
    }

    if (!mCheckGesture->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_GESTURE);
        filtered_by_all_types = false;
    }

    if (!mCheckLandmark->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_LANDMARK);
        filtered_by_all_types = false;
    }

    if (!mCheckMaterial->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_MATERIAL);
        filtered_by_all_types = false;
    }

    if (!mCheckNotecard->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_NOTECARD);
        filtered_by_all_types = false;
    }

    if (!mCheckObject->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_OBJECT);
        filter &= ~(0x1 << LLInventoryType::IT_ATTACHMENT);
        filtered_by_all_types = false;
    }

    if (!mCheckScript->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_LSL);
        filtered_by_all_types = false;
    }

    if (!mCheckSounds->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_SOUND);
        filtered_by_all_types = false;
    }

    if (!mCheckTexture->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_TEXTURE);
        filtered_by_all_types = false;
    }

    if (!mCheckSnapshot->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_SNAPSHOT);
        filtered_by_all_types = false;
    }

    if (!mCheckSettings->getValue())
    {
        filter &= ~(0x1 << LLInventoryType::IT_SETTINGS);
        filtered_by_all_types = false;
    }

    if (!filtered_by_all_types || (mPanelMainInventory->getPanel()->getFilter().getFilterTypes() & LLInventoryFilter::FILTERTYPE_DATE))
    {
        // don't include folders in filter, unless I've selected everything or filtering by date
        filter &= ~(0x1 << LLInventoryType::IT_CATEGORY);
    }

    bool is_sf_mode = mPanelMainInventory->isSingleFolderMode();
    if (is_sf_mode && mPanelMainInventory->isGalleryViewMode())
    {
        mPanelMainInventory->mCombinationGalleryPanel->getFilter().setShowFolderState(getCheckShowEmpty() ?
            LLInventoryFilter::SHOW_ALL_FOLDERS : LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
        mPanelMainInventory->mCombinationGalleryPanel->getFilter().setFilterObjectTypes(filter);
    }
    else
    {
        if (is_sf_mode && mPanelMainInventory->isCombinationViewMode())
        {
            mPanelMainInventory->mCombinationGalleryPanel->getFilter().setShowFolderState(getCheckShowEmpty() ?
                LLInventoryFilter::SHOW_ALL_FOLDERS : LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
            mPanelMainInventory->mCombinationGalleryPanel->getFilter().setFilterObjectTypes(filter);
        }
        // update the panel, panel will update the filter
        mPanelMainInventory->getPanel()->setShowFolderState(getCheckShowEmpty() ?
            LLInventoryFilter::SHOW_ALL_FOLDERS : LLInventoryFilter::SHOW_NON_EMPTY_FOLDERS);
        mPanelMainInventory->getPanel()->setFilterTypes(filter);
    }

    if (getCheckSinceLogoff())
    {
        mSpinSinceDays->set(0);
        mSpinSinceHours->set(0);
    }
    U32 days = (U32)mSpinSinceDays->get();
    U32 hours = (U32)mSpinSinceHours->get();
    if (hours >= 24)
    {
        days = hours / 24;
        hours = (U32)hours % 24;
        // A UI element that has focus will not display a new value set to it
        mSpinSinceHours->setFocus(false);
        mSpinSinceDays->setFocus(false);
        mSpinSinceDays->set((F32)days);
        mSpinSinceHours->set((F32)hours);
        mSpinSinceHours->setFocus(true);
    }
    hours += days * 24;
    if (getCheckTransferrable())
    {
        gSavedSettings.setBOOL("InventoryFilterTransfer", true);
    }
    else
    {
        gSavedSettings.setBOOL("InventoryFilterTransfer", false);
    }

    mPanelMainInventory->setFilterTextFromFilter();
    if (is_sf_mode && mPanelMainInventory->isGalleryViewMode())
    {
        mPanelMainInventory->mCombinationGalleryPanel->getFilter().setHoursAgo(hours);
        mPanelMainInventory->mCombinationGalleryPanel->getFilter().setDateRangeLastLogoff(getCheckSinceLogoff());
        mPanelMainInventory->mCombinationGalleryPanel->getFilter().setDateSearchDirection(getDateSearchDirection());
    }
    else
    {
        if (is_sf_mode && mPanelMainInventory->isCombinationViewMode())
        {
            mPanelMainInventory->mCombinationGalleryPanel->getFilter().setHoursAgo(hours);
            mPanelMainInventory->mCombinationGalleryPanel->getFilter().setDateRangeLastLogoff(getCheckSinceLogoff());
            mPanelMainInventory->mCombinationGalleryPanel->getFilter().setDateSearchDirection(getDateSearchDirection());
        }
        mPanelMainInventory->getPanel()->setHoursAgo(hours);
        mPanelMainInventory->getPanel()->setSinceLogoff(getCheckSinceLogoff());
        mPanelMainInventory->getPanel()->setDateSearchDirection(getDateSearchDirection());
    }

    LLPanel::draw();
}

void LLFloaterInventoryFinder::onCreatorSelfFilterCommit()
{
    bool show_creator_self = mCreatorSelf->getValue();
    bool show_creator_other = mCreatorOthers->getValue();

    if(show_creator_self && show_creator_other)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_ALL);
    }
    else if(show_creator_self)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_SELF);
    }
    else if(!show_creator_self || !show_creator_other)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_OTHERS);
        mCreatorOthers->set(true);
    }
}

void LLFloaterInventoryFinder::onCreatorOtherFilterCommit()
{
    bool show_creator_self = mCreatorSelf->getValue();
    bool show_creator_other = mCreatorOthers->getValue();

    if(show_creator_self && show_creator_other)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_ALL);
    }
    else if(show_creator_other)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_OTHERS);
    }
    else if(!show_creator_other || !show_creator_self)
    {
        mPanelMainInventory->getCurrentFilter().setFilterCreator(LLInventoryFilter::FILTERCREATOR_SELF);
        mCreatorSelf->set(true);
    }
}

bool LLFloaterInventoryFinder::getCheckShowEmpty()
{
    return mCheckShowEmpty->getValue();
}

bool LLFloaterInventoryFinder::getCheckSinceLogoff()
{
    return mCheckSinceLogoff->getValue();
}
bool LLFloaterInventoryFinder::getCheckTransferrable()
{
    return getChild<LLUICtrl>("check_transferrable")->getValue();
}
U32 LLFloaterInventoryFinder::getDateSearchDirection()
{
    return mRadioDateSearchDirection->getSelectedIndex();
}

void LLFloaterInventoryFinder::onCloseBtn()
{
    closeFloater();
}

void LLFloaterInventoryFinder::selectAllTypes()
{
    mCheckAnimation->setValue(true);
    mCheckCallingCard->setValue(true);
    mCheckClothing->setValue(true);
    mCheckGesture->setValue(true);
    mCheckLandmark->setValue(true);
    mCheckMaterial->setValue(true);
    mCheckNotecard->setValue(true);
    mCheckObject->setValue(true);
    mCheckScript->setValue(true);
    mCheckSounds->setValue(true);
    mCheckTexture->setValue(true);
    mCheckSnapshot->setValue(true);
    mCheckSettings->setValue(true);
}

void LLFloaterInventoryFinder::selectNoTypes()
{
    mCheckAnimation->setValue(false);
    mCheckCallingCard->setValue(false);
    mCheckClothing->setValue(false);
    mCheckGesture->setValue(false);
    mCheckLandmark->setValue(false);
    mCheckMaterial->setValue(false);
    mCheckNotecard->setValue(false);
    mCheckObject->setValue(false);
    mCheckScript->setValue(false);
    mCheckSounds->setValue(false);
    mCheckTexture->setValue(false);
    mCheckSnapshot->setValue(false);
    mCheckSettings->setValue(false);
}

//////////////////////////////////////////////////////////////////////////////////
// List Commands                                                                //

void LLPanelMainInventory::initListCommandsHandlers()
{
    childSetAction("trash_btn", boost::bind(&LLPanelMainInventory::onTrashButtonClick, this));
    childSetAction("add_btn", boost::bind(&LLPanelMainInventory::onAddButtonClick, this));
    mTrashButton = getChild<LLDragAndDropButton>("trash_btn");
    mTrashButton->setDragAndDropHandler(boost::bind(&LLPanelMainInventory::handleDragAndDropToTrash, this
            ,   _4 // BOOL drop
            ,   _5 // EDragAndDropType cargo_type
            ,   _7 // EAcceptance* accept
            ));
    mViewModeBtn->setCommitCallback(boost::bind(&LLPanelMainInventory::onViewModeClick, this));
    mUpBtn->setCommitCallback(boost::bind(&LLPanelMainInventory::onUpFolderClicked, this));
    mBackBtn->setCommitCallback(boost::bind(&LLPanelMainInventory::onBackFolderClicked, this));
    mForwardBtn->setCommitCallback(boost::bind(&LLPanelMainInventory::onForwardFolderClicked, this));

    mCommitCallbackRegistrar.add("Inventory.GearDefault.Custom.Action", boost::bind(&LLPanelMainInventory::onCustomAction, this, _2));
    mEnableCallbackRegistrar.add("Inventory.GearDefault.Check", boost::bind(&LLPanelMainInventory::isActionChecked, this, _2));
    mEnableCallbackRegistrar.add("Inventory.GearDefault.Enable", boost::bind(&LLPanelMainInventory::isActionEnabled, this, _2));
    mEnableCallbackRegistrar.add("Inventory.GearDefault.Visible", boost::bind(&LLPanelMainInventory::isActionVisible, this, _2));
    // <Kokua> Undo / Redo in the gear menu, named after the step
    mEnableCallbackRegistrar.add("Inventory.GearDefault.EnableUndo", [](LLUICtrl* ctrl, const LLSD& param)
        {
            const bool undo = param.asString() == "undo";
            KokuaInventoryUndo::labelMenuItem(ctrl, undo, true);
            return undo ? KokuaInventoryUndo::canUndo() : KokuaInventoryUndo::canRedo();
        });
    // </Kokua>
    mMenuGearDefault = LLUICtrlFactory::getInstance()->createFromFile<LLToggleableMenu>("menu_inventory_gear_default.xml", gMenuHolder, LLViewerMenuHolderGL::child_registry_t::instance());
    mGearMenuButton->setMenu(mMenuGearDefault, LLMenuButton::MP_BOTTOM_LEFT, true);
    mMenuViewDefault = LLUICtrlFactory::getInstance()->createFromFile<LLToggleableMenu>("menu_inventory_view_default.xml", gMenuHolder, LLViewerMenuHolderGL::child_registry_t::instance());
    mViewMenuButton->setMenu(mMenuViewDefault, LLMenuButton::MP_BOTTOM_LEFT, true);
    LLMenuGL* menu = LLUICtrlFactory::getInstance()->createFromFile<LLMenuGL>("menu_inventory_add.xml", gMenuHolder, LLViewerMenuHolderGL::child_registry_t::instance());
    mMenuAddHandle = menu->getHandle();

    mMenuVisibility = LLUICtrlFactory::getInstance()->createFromFile<LLToggleableMenu>("menu_inventory_search_visibility.xml", gMenuHolder, LLViewerMenuHolderGL::child_registry_t::instance());
    mVisibilityMenuButton->setMenu(mMenuVisibility, LLMenuButton::MP_BOTTOM_LEFT, true);

    // Update the trash button when selected item(s) get worn or taken off.
    LLOutfitObserver::instance().addCOFChangedCallback(boost::bind(&LLPanelMainInventory::updateListCommands, this));
}

void LLPanelMainInventory::updateListCommands()
{
    bool trash_enabled = isActionEnabled("delete");

    mTrashButton->setEnabled(trash_enabled);
}

void LLPanelMainInventory::onAddButtonClick()
{
// Gray out the "New Folder" option when the Recent tab is active as new folders will not be displayed
// unless "Always show folders" is checked in the filter options.

    LLMenuGL* menu = (LLMenuGL*)mMenuAddHandle.get();
    if (menu)
    {
        disableAddIfNeeded();

        setUploadCostIfNeeded();

        showActionMenu(menu,"add_btn");
    }
}

void LLPanelMainInventory::setActivePanel()
{
    // Todo: should cover gallery mode in some way
    if(mSingleFolderMode && (isListViewMode() || isCombinationViewMode()))
    {
        mActivePanel = mCombinationInventoryPanel;
    }
    else
    {
        mActivePanel = (LLInventoryPanel*)mFilterTabs->getCurrentPanel();
    }
    mViewModeBtn->setEnabled(mSingleFolderMode || (getAllItemsPanel() == getActivePanel()));
}

void LLPanelMainInventory::initSingleFolderRoot(const LLUUID& start_folder_id)
{
    mCombinationInventoryPanel->initFolderRoot(start_folder_id);
}

void LLPanelMainInventory::initInventoryViews()
{
    mAllItemsPanel->initializeViewBuilding();
    if (gSavedSettings.getBOOL("InventoryShowRecentTab"))
        mRecentPanel->initializeViewBuilding();
    if (gSavedSettings.getBOOL("InventoryShowWornTab"))
        mWornItemsPanel->initializeViewBuilding();
}

void LLPanelMainInventory::toggleViewMode()
{
    if(mSingleFolderMode && isCombinationViewMode() && mCombinationGalleryPanel->getRootFolder().notNull())
    {
        mCombinationInventoryPanel->getRootFolder()->setForceArrange(false);
    }

    mSingleFolderMode = !mSingleFolderMode;
    mReshapeInvLayout = true;

    if (mCombinationGalleryPanel->getRootFolder().isNull())
    {
        mCombinationGalleryPanel->setRootFolder(mCombinationInventoryPanel->getSingleFolderRoot());
        mCombinationGalleryPanel->updateRootFolder();
    }

    updatePanelVisibility();
    setActivePanel();
    updateTitle();
    onFilterSelected();

    if (mParentSidepanel)
    {
        if(mSingleFolderMode)
        {
            mParentSidepanel->hideInbox();
        }
        else
        {
            mParentSidepanel->toggleInbox();
        }
    }
}

void LLPanelMainInventory::onViewModeClick()
{
    LLUUID selected_folder;
    LLUUID new_root_folder;
    if(mSingleFolderMode)
    {
        selected_folder = getCurrentSFVRoot();
    }
    else
    {
        LLFolderView* root = getActivePanel()->getRootFolder();
        std::set<LLFolderViewItem*> selection_set = root->getSelectionList();
        if (selection_set.size() == 1)
        {
            LLFolderViewItem* current_item = *selection_set.begin();
            if (current_item)
            {
                const LLUUID& id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
                if(gInventory.getCategory(id) != NULL)
                {
                    new_root_folder = id;
                }
                else
                {
                    const LLViewerInventoryItem* selected_item = gInventory.getItem(id);
                    if (selected_item && selected_item->getParentUUID().notNull())
                    {
                        new_root_folder = selected_item->getParentUUID();
                        selected_folder = id;
                    }
                }
            }
        }
        mCombinationInventoryPanel->initFolderRoot(new_root_folder);
    }

    toggleViewMode();

    if (mSingleFolderMode && new_root_folder.notNull())
    {
        setSingleFolderViewRoot(new_root_folder, true);
        if(selected_folder.notNull() && isListViewMode())
        {
            getActivePanel()->setSelection(selected_folder, TAKE_FOCUS_YES);
        }
    }
    else
    {
        if(selected_folder.notNull())
        {
            selectAllItemsPanel();
            getActivePanel()->setSelection(selected_folder, TAKE_FOCUS_YES);
        }
    }
}

void LLPanelMainInventory::onUpFolderClicked()
{
    const LLViewerInventoryCategory* cat = gInventory.getCategory(getCurrentSFVRoot());
    if (cat)
    {
        if (cat->getParentUUID().notNull())
        {
            if(isListViewMode())
            {
                mCombinationInventoryPanel->changeFolderRoot(cat->getParentUUID());
            }
            if(isGalleryViewMode())
            {
                mCombinationGalleryPanel->setRootFolder(cat->getParentUUID());
            }
            if(isCombinationViewMode())
            {
                mCombinationInventoryPanel->changeFolderRoot(cat->getParentUUID());
            }
        }
    }
}

void LLPanelMainInventory::onBackFolderClicked()
{
    if(isListViewMode())
    {
        mCombinationInventoryPanel->onBackwardFolder();
    }
    if(isGalleryViewMode())
    {
        mCombinationGalleryPanel->onBackwardFolder();
    }
    if(isCombinationViewMode())
    {
        mCombinationInventoryPanel->onBackwardFolder();
    }
}

void LLPanelMainInventory::onForwardFolderClicked()
{
    if(isListViewMode())
    {
        mCombinationInventoryPanel->onForwardFolder();
    }
    if(isGalleryViewMode())
    {
        mCombinationGalleryPanel->onForwardFolder();
    }
    if(isCombinationViewMode())
    {
        mCombinationInventoryPanel->onForwardFolder();
    }
}

void LLPanelMainInventory::setSingleFolderViewRoot(const LLUUID& folder_id, bool clear_nav_history)
{
    if(isListViewMode())
    {
        mCombinationInventoryPanel->changeFolderRoot(folder_id);
        if(clear_nav_history)
        {
            mCombinationInventoryPanel->clearNavigationHistory();
        }
    }
    else if(isGalleryViewMode())
    {
        mCombinationGalleryPanel->setRootFolder(folder_id);
        if(clear_nav_history)
        {
            mCombinationGalleryPanel->clearNavigationHistory();
        }
    }
    else if(isCombinationViewMode())
    {
        mCombinationInventoryPanel->changeFolderRoot(folder_id);
    }
    updateNavButtons();
}

LLUUID LLPanelMainInventory::getSingleFolderViewRoot()
{
    return mCombinationInventoryPanel->getSingleFolderRoot();
}

void LLPanelMainInventory::showActionMenu(LLMenuGL* menu, std::string spawning_view_name)
{
    if (menu)
    {
        menu->buildDrawLabels();
        menu->updateParent(LLMenuGL::sMenuContainer);
        LLView* spawning_view = getChild<LLView> (spawning_view_name);
        S32 menu_x, menu_y;
        //show menu in co-ordinates of panel
        spawning_view->localPointToOtherView(0, 0, &menu_x, &menu_y, this);
        LLMenuGL::showPopup(this, menu, menu_x, menu_y);
    }
}

void LLPanelMainInventory::onTrashButtonClick()
{
    onClipboardAction("delete");
}

void LLPanelMainInventory::onClipboardAction(const LLSD& userdata)
{
    std::string command_name = userdata.asString();
    getActivePanel()->doToSelected(command_name);
}

void LLPanelMainInventory::saveTexture(const LLSD& userdata)
{
    LLUUID item_id;
    if(mSingleFolderMode && isGalleryViewMode())
    {
        item_id = mCombinationGalleryPanel->getFirstSelectedItemID();
        if (item_id.isNull()) return;
    }
    else
    {
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (!current_item)
        {
            return;
        }
        item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
    }

    LLPreviewTexture* preview_texture = LLFloaterReg::showTypedInstance<LLPreviewTexture>("preview_texture", LLSD(item_id), TAKE_FOCUS_YES);
    if (preview_texture)
    {
        preview_texture->openToSave();
    }
}
// [SL:KB] - Patch: Inventory-UserProtectedFolders | Checked: 2012-07-18 (Catznip-3.3)
void LLPanelMainInventory::onChangeUserProtectedFolders()
{
    for (int idxPanel = 0, cntPanel = mFilterTabs->getTabCount(); idxPanel < cntPanel; idxPanel++)
    {
        LLInventoryPanel* pInvPanel = dynamic_cast<LLInventoryPanel*>(mFilterTabs->getPanelByIndex(idxPanel));
        if (!pInvPanel)
            continue;
        pInvPanel->getFolderViewModel()->requestSortAll();
        pInvPanel->getRootFolder()->arrangeAll();
    }
}
// [/SL:KB]

void LLPanelMainInventory::onCustomAction(const LLSD& userdata)
{
    if (!isActionEnabled(userdata))
        return;

    const std::string command_name = userdata.asString();

    if (command_name == "new_window")
    {
        newWindow();
    }
    // <Kokua> inventory undo
    if (command_name == "kokua_undo")
    {
        KokuaInventoryUndo::undo();
    }
    if (command_name == "kokua_redo")
    {
        KokuaInventoryUndo::redo();
    }
    // </Kokua>
    if (command_name == "sort_by_name")
    {
        const LLSD arg = "name";
        setSortBy(arg);
    }
    if (command_name == "sort_by_recent")
    {
        const LLSD arg = "date";
        setSortBy(arg);
    }
    if (command_name == "sort_folders_by_name")
    {
        const LLSD arg = "foldersalwaysbyname";
        setSortBy(arg);
    }
    if (command_name == "sort_system_folders_to_top")
    {
        const LLSD arg = "systemfolderstotop";
        setSortBy(arg);
    }
    if (command_name == "show_filters")
    {
        toggleFindOptions();
    }
    if (command_name == "reset_filters")
    {
        resetFilters();
    }
    if (command_name == "close_folders")
    {
        closeAllFolders();
    }
    if (command_name == "empty_trash")
    {
        const std::string notification = "ConfirmEmptyTrash";
        gInventory.emptyFolderType(notification, LLFolderType::FT_TRASH);
    }
    if (command_name == "empty_lostnfound")
    {
        const std::string notification = "ConfirmEmptyLostAndFound";
        gInventory.emptyFolderType(notification, LLFolderType::FT_LOST_AND_FOUND);
    }
    if (command_name == "save_texture")
    {
        saveTexture(userdata);
    }
    // This doesn't currently work, since the viewer can't change an assetID an item.
    if (command_name == "regenerate_link")
    {
        LLInventoryPanel *active_panel = getActivePanel();
        LLFolderViewItem* current_item = active_panel->getRootFolder()->getCurSelectedItem();
        if (!current_item)
        {
            return;
        }
        const LLUUID item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
        LLViewerInventoryItem *item = gInventory.getItem(item_id);
        if (item)
        {
            item->regenerateLink();
        }
        active_panel->setSelection(item_id, TAKE_FOCUS_NO);
    }
    if (command_name == "find_original")
    {
        if(mSingleFolderMode && isGalleryViewMode())
        {
            LLInventoryObject *obj = gInventory.getObject(mCombinationGalleryPanel->getFirstSelectedItemID());
            if (obj && obj->getIsLinkType())
            {
                show_item_original(obj->getUUID());
            }
        }
        else
        {
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (!current_item)
        {
            return;
        }
        static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->performAction(getActivePanel()->getModel(), "goto");
        }
    }

    if (command_name == "find_links")
    {
        if(mSingleFolderMode && isGalleryViewMode())
        {
            LLFloaterSidePanelContainer* inventory_container = newWindow();
            if (inventory_container)
            {
                LLSidepanelInventory* sidepanel_inventory = dynamic_cast<LLSidepanelInventory*>(inventory_container->findChild<LLPanel>("main_panel", true));
                if (sidepanel_inventory)
                {
                    LLPanelMainInventory* main_inventory = sidepanel_inventory->getMainInventoryPanel();
                    if (main_inventory)
                    {
                        LLInventoryObject *obj = gInventory.getObject(mCombinationGalleryPanel->getFirstSelectedItemID());
                        if (obj)
                        {
                            main_inventory->findLinks(obj->getUUID(), obj->getName());
                        }
                    }
                }
            }
        }
        else
        {
            LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
            if (!current_item)
            {
                return;
            }
            const LLUUID& item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
            const std::string &item_name = current_item->getViewModelItem()->getName();
            findLinks(item_id, item_name);
        }
    }

    if (command_name == "replace_links")
    {
        LLSD params;
        if(mSingleFolderMode && isGalleryViewMode())
        {
            params = LLSD(mCombinationGalleryPanel->getFirstSelectedItemID());
        }
        else
        {
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (current_item)
        {
            LLInvFVBridge* bridge = (LLInvFVBridge*)current_item->getViewModelItem();

            if (bridge)
            {
                LLInventoryObject* obj = bridge->getInventoryObject();
                if (obj && obj->getType() != LLAssetType::AT_CATEGORY && obj->getActualType() != LLAssetType::AT_LINK_FOLDER)
                {
                    params = LLSD(obj->getUUID());
                }
            }
        }
        }
        LLFloaterReg::showInstance("linkreplace", params);
    }

    if (command_name == "close_inv_windows")
    {
        LLFloaterReg::const_instance_list_t& inst_list = LLFloaterReg::getFloaterList("inventory");
        for (LLFloaterReg::const_instance_list_t::const_iterator iter = inst_list.begin(); iter != inst_list.end();)
        {
            LLFloaterSidePanelContainer* iv = dynamic_cast<LLFloaterSidePanelContainer*>(*iter++);
            if (iv)
            {
                iv->closeFloater();
            }
        }
        LLFloaterReg::hideInstance("inventory_settings");
    }

    if (command_name == "toggle_search_outfits")
    {
        getCurrentFilter().toggleSearchVisibilityOutfits();
    }

    if (command_name == "toggle_search_trash")
    {
        getCurrentFilter().toggleSearchVisibilityTrash();
    }

    if (command_name == "toggle_search_library")
    {
        getCurrentFilter().toggleSearchVisibilityLibrary();
    }

    // <Kokua> regular expression search
    if (command_name == "toggle_search_regex")
    {
        gSavedSettings.setBOOL("KokuaInventoryRegex", !gSavedSettings.getBOOL("KokuaInventoryRegex"));
        if (mActivePanel)
        {
            setFilterSubString(mFilterSubString);
        }
        if (mInboxPanel && mSavedSearchShown.empty())
        {
            mInboxPanel->onFilterEdit(mFilterSubString);
        }
    }
    // </Kokua>

    if (command_name == "include_links")
    {
        getCurrentFilter().toggleSearchVisibilityLinks();
    }

    if (command_name == "share")
    {
        if(mSingleFolderMode && isGalleryViewMode())
        {
            std::set<LLUUID> uuids{ mCombinationGalleryPanel->getFirstSelectedItemID()};
            LLAvatarActions::shareWithAvatars(uuids, gFloaterView->getParentFloater(this));
        }
        else
        {
            LLAvatarActions::shareWithAvatars(this);
        }
    }
    if (command_name == "shop")
    {
        LLWeb::loadURL(gSavedSettings.getString("MarketplaceURL"));
    }
    if (command_name == "list_view")
    {
        setViewMode(MODE_LIST);
    }
    if (command_name == "gallery_view")
    {
        setViewMode(MODE_GALLERY);
    }
    if (command_name == "combination_view")
    {
        setViewMode(MODE_COMBINATION);
    }

    if (command_name == "toggle_recent_tab")
    {
        bool visibility = !gSavedSettings.getBOOL("InventoryShowRecentTab");
        gSavedSettings.setBOOL("InventoryShowRecentTab", visibility);
        mFilterTabs->setTabVisibility(mRecentPanel, visibility);
        mRecentPanel->initializeViewBuilding();
    }
    if (command_name == "toggle_worn_tab")
    {
        bool visibility = !gSavedSettings.getBOOL("InventoryShowWornTab");
        gSavedSettings.setBOOL("InventoryShowWornTab", visibility);
        mFilterTabs->setTabVisibility(mWornItemsPanel, visibility);
        mWornItemsPanel->initializeViewBuilding();
    }
    if (command_name == "toggle_favorites_tab")
    {
        bool visibility = !gSavedSettings.getBOOL("InventoryShowFavoritesTab");
        gSavedSettings.setBOOL("InventoryShowFavoritesTab", visibility);
        mFilterTabs->setTabVisibility(mFavoritesPanel, visibility);
    }
}

void LLPanelMainInventory::onVisibilityChange( bool new_visibility )
{
    if(!new_visibility)
    {
        LLMenuGL* menu = (LLMenuGL*)mMenuAddHandle.get();
        if (menu)
        {
            menu->setVisible(false);
        }
        LLFolderView* root_folder = mActivePanel ? mActivePanel->getRootFolder() : nullptr;
        if (root_folder)
        {
            root_folder->finishRenamingItem();
        }
    }
}

bool LLPanelMainInventory::isSaveTextureEnabled(const LLSD& userdata)
{
    LLViewerInventoryItem *inv_item = NULL;
    if(mSingleFolderMode && isGalleryViewMode())
    {
        inv_item = gInventory.getItem(mCombinationGalleryPanel->getFirstSelectedItemID());
    }
    else
    {
        LLFolderView* root_folder = getActivePanel() ? getActivePanel()->getRootFolder() : nullptr;
        LLFolderViewItem* current_item = root_folder ? root_folder->getCurSelectedItem() : nullptr;
        if (current_item)
        {
            inv_item = dynamic_cast<LLViewerInventoryItem*>(static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getInventoryObject());
        }
    }
        if(inv_item)
        {
            bool can_save = inv_item->checkPermissionsSet(PERM_ITEM_UNRESTRICTED);
            LLInventoryType::EType curr_type = inv_item->getInventoryType();
            return can_save && (curr_type == LLInventoryType::IT_TEXTURE || curr_type == LLInventoryType::IT_SNAPSHOT);
        }

    return false;
}

bool LLPanelMainInventory::isActionEnabled(const LLSD& userdata)
{
    const std::string command_name = userdata.asString();
    // <Kokua> inventory undo
    if (command_name == "kokua_undo")
    {
        return KokuaInventoryUndo::canUndo();
    }
    if (command_name == "kokua_redo")
    {
        return KokuaInventoryUndo::canRedo();
    }
    // </Kokua>
    if (command_name == "not_empty")
    {
        bool status = false;
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (current_item)
        {
            const LLUUID& item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
            LLInventoryModel::cat_array_t* cat_array;
            LLInventoryModel::item_array_t* item_array;
            gInventory.getDirectDescendentsOf(item_id, cat_array, item_array);
            status = (0 == cat_array->size() && 0 == item_array->size());
        }
        return status;
    }
    if (command_name == "delete")
    {
        return getActivePanel()->isSelectionRemovable();
    }
    if (command_name == "save_texture")
    {
        return isSaveTextureEnabled(userdata);
    }
    if (command_name == "find_original")
    {
        LLUUID item_id;
        if(mSingleFolderMode && isGalleryViewMode())
        {
            item_id = mCombinationGalleryPanel->getFirstSelectedItemID();
        }
        else{
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (!current_item) return false;
        item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
        }
        const LLViewerInventoryItem *item = gInventory.getItem(item_id);
        if (item && item->getIsLinkType() && !item->getIsBrokenLink())
        {
            return true;
        }
        return false;
    }

    if (command_name == "find_links")
    {
        LLUUID item_id;
        if(mSingleFolderMode && isGalleryViewMode())
        {
            item_id = mCombinationGalleryPanel->getFirstSelectedItemID();
        }
        else{
        LLFolderView* root = getActivePanel()->getRootFolder();
        std::set<LLFolderViewItem*> selection_set = root->getSelectionList();
        if (selection_set.size() != 1) return false;
        LLFolderViewItem* current_item = root->getCurSelectedItem();
        if (!current_item) return false;
        item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
        }
        const LLInventoryObject *obj = gInventory.getObject(item_id);
        if (obj && !obj->getIsLinkType() && LLAssetType::lookupCanLink(obj->getType()))
        {
            return true;
        }
        return false;
    }
    // This doesn't currently work, since the viewer can't change an assetID an item.
    if (command_name == "regenerate_link")
    {
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (!current_item) return false;
        const LLUUID& item_id = static_cast<LLFolderViewModelItemInventory*>(current_item->getViewModelItem())->getUUID();
        const LLViewerInventoryItem *item = gInventory.getItem(item_id);
        if (item && item->getIsBrokenLink())
        {
            return true;
        }
        return false;
    }

    if (command_name == "share")
    {
        if(mSingleFolderMode && isGalleryViewMode())
        {
            return can_share_item(mCombinationGalleryPanel->getFirstSelectedItemID());
        }
        else{
        LLFolderViewItem* current_item = getActivePanel()->getRootFolder()->getCurSelectedItem();
        if (!current_item) return false;
        LLSidepanelInventory* parent = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory");
        return parent ? parent->canShare() : false;
        }
    }
    if (command_name == "empty_trash")
    {
        const LLUUID &trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
        LLInventoryModel::EHasChildren children = gInventory.categoryHasChildren(trash_id);
        return children != LLInventoryModel::CHILDREN_NO && gInventory.isCategoryComplete(trash_id);
    }
    if (command_name == "empty_lostnfound")
    {
        const LLUUID &trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_LOST_AND_FOUND);
        LLInventoryModel::EHasChildren children = gInventory.categoryHasChildren(trash_id);
        return children != LLInventoryModel::CHILDREN_NO && gInventory.isCategoryComplete(trash_id);
    }

    return true;
}

bool LLPanelMainInventory::isActionVisible(const LLSD& userdata)
{
    const std::string param_str = userdata.asString();
    if (param_str == "single_folder_view")
    {
        return mSingleFolderMode;
    }
    if (param_str == "multi_folder_view")
    {
        return !mSingleFolderMode;
    }

    return true;
}

bool LLPanelMainInventory::isActionChecked(const LLSD& userdata)
{
    U32 sort_order_mask = (mSingleFolderMode && isGalleryViewMode()) ? mCombinationGalleryPanel->getSortOrder() :  getActivePanel()->getSortOrder();
    const std::string command_name = userdata.asString();
    if (command_name == "sort_by_name")
    {
        return ~sort_order_mask & LLInventoryFilter::SO_DATE;
    }

    if (command_name == "sort_by_recent")
    {
        return sort_order_mask & LLInventoryFilter::SO_DATE;
    }

    if (command_name == "sort_folders_by_name")
    {
        return sort_order_mask & LLInventoryFilter::SO_FOLDERS_BY_NAME;
    }

    if (command_name == "sort_system_folders_to_top")
    {
        return sort_order_mask & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP;
    }

    if (command_name == "toggle_search_outfits")
    {
        return (getCurrentFilter().getSearchVisibilityTypes() & LLInventoryFilter::VISIBILITY_OUTFITS) != 0;
    }

    if (command_name == "toggle_search_trash")
    {
        return (getCurrentFilter().getSearchVisibilityTypes() & LLInventoryFilter::VISIBILITY_TRASH) != 0;
    }

    if (command_name == "toggle_search_library")
    {
        return (getCurrentFilter().getSearchVisibilityTypes() & LLInventoryFilter::VISIBILITY_LIBRARY) != 0;
    }

    if (command_name == "toggle_search_regex")  // <Kokua/> regular expression search
    {
        return gSavedSettings.getBOOL("KokuaInventoryRegex");
    }

    if (command_name == "include_links")
    {
        return (getCurrentFilter().getSearchVisibilityTypes() & LLInventoryFilter::VISIBILITY_LINKS) != 0;
    }

    if (command_name == "list_view")
    {
        return isListViewMode();
    }
    if (command_name == "gallery_view")
    {
        return isGalleryViewMode();
    }
    if (command_name == "combination_view")
    {
        return isCombinationViewMode();
    }

    if (command_name == "recent_tab")
    {
        return mFilterTabs->getTabVisibility(mRecentPanel);
    }
    if (command_name == "worn_tab")
    {
        return mFilterTabs->getTabVisibility(mWornItemsPanel);
    }
    if (command_name == "favorites_tab")
    {
        return mFilterTabs->getTabVisibility(mFavoritesPanel);
    }

    return false;
}

// ## Zi: Filter Links Menu
void LLPanelMainInventory::onFilterLinksChecked(const LLSD& userdata)
{
    const std::string command_name = userdata.asString();
    if (command_name == "show_links")
    {
        getActivePanel()->setFilterLinks(LLInventoryFilter::FILTERLINK_INCLUDE_LINKS);
    }

    if (command_name == "only_links")
    {
        getActivePanel()->setFilterLinks(LLInventoryFilter::FILTERLINK_ONLY_LINKS);
    }

    if (command_name == "hide_links")
    {
        getActivePanel()->setFilterLinks(LLInventoryFilter::FILTERLINK_EXCLUDE_LINKS);
    }
}

bool LLPanelMainInventory::isFilterLinksChecked(const LLSD& userdata)
{
    const std::string command_name = userdata.asString();
    if (command_name == "show_links")
    {
        return (getActivePanel()->getFilter().getFilterLinks() == LLInventoryFilter::FILTERLINK_INCLUDE_LINKS);
    }

    if (command_name == "only_links")
    {
        return (getActivePanel()->getFilter().getFilterLinks() == LLInventoryFilter::FILTERLINK_ONLY_LINKS);
    }

    if (command_name == "hide_links")
    {
        return (getActivePanel()->getFilter().getFilterLinks() == LLInventoryFilter::FILTERLINK_EXCLUDE_LINKS);
    }

    return false;
}
// ## Zi: Filter Links Menu

// ## Zi: Extended Inventory Search
void LLPanelMainInventory::onSearchTargetChecked(const LLSD& userdata)
{
    getActivePanel()->setFilterSubStringTarget(userdata.asString());
    resetFilters();
}

LLInventoryFilter::EFilterSubstringTarget LLPanelMainInventory::getSearchTarget() const
{
    return getActivePanel()->getFilterSubStringTarget();
}

bool LLPanelMainInventory::isSearchTargetChecked(const LLSD& userdata)
{
    const std::string command_name = userdata.asString();
    if (command_name == "name")
    {
        return (getSearchTarget()==LLInventoryFilter::SUBST_TARGET_NAME);
    }

    if (command_name == "creator")
    {
        return (getSearchTarget()==LLInventoryFilter::SUBST_TARGET_CREATOR);
    }

    if (command_name == "description")
    {
        return (getSearchTarget()==LLInventoryFilter::SUBST_TARGET_DESCRIPTION);
    }

    if (command_name == "uuid")
    {
        return (getSearchTarget()==LLInventoryFilter::SUBST_TARGET_UUID);
    }

    if (command_name == "all")
    {
        return (getSearchTarget()==LLInventoryFilter::SUBST_TARGET_ALL);
    }
    return false;
}
// ## Zi: Extended Inventory Search

bool LLPanelMainInventory::handleDragAndDropToTrash(BOOL drop, EDragAndDropType cargo_type, EAcceptance* accept)
{
    *accept = ACCEPT_NO;

    const bool is_enabled = isActionEnabled("delete");
    if (is_enabled) *accept = ACCEPT_YES_MULTI;

    if (is_enabled && drop)
    {
        onClipboardAction("delete");
    }
    return true;
}

void LLPanelMainInventory::setUploadCostIfNeeded()
{
    LLMenuGL* menu = (LLMenuGL*)mMenuAddHandle.get();
    if(mNeedUploadCost && menu)
    {
        const std::string sound_upload_cost_str = std::to_string(LLAgentBenefitsMgr::current().getSoundUploadCost());
        const std::string animation_upload_cost_str = std::to_string(LLAgentBenefitsMgr::current().getAnimationUploadCost());

        menu->getChild<LLView>("Upload Sound")->setLabelArg("[COST]", sound_upload_cost_str);
        menu->getChild<LLView>("Upload Animation")->setLabelArg("[COST]", animation_upload_cost_str);
    }
}

bool is_add_allowed(LLUUID folder_id)
{
    if(!gInventory.isObjectDescendentOf(folder_id, gInventory.getRootFolderID()))
    {
        return false;
    }

    std::vector<LLFolderType::EType> not_allowed_types;
    not_allowed_types.push_back(LLFolderType::FT_LOST_AND_FOUND);
    not_allowed_types.push_back(LLFolderType::FT_FAVORITE);
    not_allowed_types.push_back(LLFolderType::FT_MARKETPLACE_LISTINGS);
    not_allowed_types.push_back(LLFolderType::FT_TRASH);
    not_allowed_types.push_back(LLFolderType::FT_CURRENT_OUTFIT);
    not_allowed_types.push_back(LLFolderType::FT_INBOX);

    for (std::vector<LLFolderType::EType>::const_iterator it = not_allowed_types.begin();
         it != not_allowed_types.end(); ++it)
    {
        if(gInventory.isObjectDescendentOf(folder_id, gInventory.findCategoryUUIDForType(*it)))
        {
            return false;
        }
    }

    LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    if (cat && (cat->getPreferredType() == LLFolderType::FT_OUTFIT))
    {
        return false;
    }
    return true;
}

void LLPanelMainInventory::disableAddIfNeeded()
{
    LLMenuGL* menu = (LLMenuGL*)mMenuAddHandle.get();
    if (menu)
    {
        bool enable = !mSingleFolderMode || is_add_allowed(getCurrentSFVRoot());

        menu->getChild<LLMenuItemGL>("New Folder")->setEnabled(enable && !isRecentItemsPanelSelected());
        menu->getChild<LLMenuItemGL>("New Script")->setEnabled(enable);
        menu->getChild<LLMenuItemGL>("New Note")->setEnabled(enable);
        menu->getChild<LLMenuItemGL>("New Gesture")->setEnabled(enable);
        menu->setItemEnabled("New Clothes", enable);
        menu->setItemEnabled("New Body Parts", enable);
        menu->setItemEnabled("New Settings", enable);
    }
}

bool LLPanelMainInventory::hasSettingsInventory()
{
    return LLEnvironment::instance().isInventoryEnabled();
}

bool LLPanelMainInventory::hasMaterialsInventory()
{
    std::string agent_url = gAgent.getRegionCapability("UpdateMaterialAgentInventory");
    std::string task_url = gAgent.getRegionCapability("UpdateMaterialTaskInventory");

    return (!agent_url.empty() && !task_url.empty());
}

void LLPanelMainInventory::updateTitle()
{
    LLFloater* inventory_floater = gFloaterView->getParentFloater(this);
    if(inventory_floater)
    {
        if(mSingleFolderMode)
        {
            inventory_floater->setTitle(getLocalizedRootName());
            LLFloaterInventoryFinder *finder = getFinder();
            if (finder)
            {
                finder->setTitle(getLocalizedRootName());
            }
        }
        else
        {
            inventory_floater->setTitle(getString("inventory_title"));
        }
    }
    updateNavButtons();
}

void LLPanelMainInventory::onCombinationRootChanged(bool gallery_clicked)
{
    if(gallery_clicked)
    {
        mCombinationInventoryPanel->changeFolderRoot(mCombinationGalleryPanel->getRootFolder());
    }
    else
    {
        mCombinationGalleryPanel->setRootFolder(mCombinationInventoryPanel->getSingleFolderRoot());
    }
    mForceShowInvLayout = false;
    updateTitle();
    mReshapeInvLayout = true;
}

void LLPanelMainInventory::onCombinationGallerySelectionChanged(const LLUUID& category_id)
{
}

void LLPanelMainInventory::onCombinationInventorySelectionChanged(const std::deque<LLFolderViewItem*>& items, bool user_action)
{
    onSelectionChange(mCombinationInventoryPanel, items, user_action);
}

void LLPanelMainInventory::updatePanelVisibility()
{
    mDefaultViewPanel->setVisible(!mSingleFolderMode);
    mCombinationViewPanel->setVisible(mSingleFolderMode);
    mNavigationBtnsPanel->setVisible(mSingleFolderMode);
    mSFDropZone->setVisible(mSingleFolderMode && !isGalleryViewMode());   // <Kokua/> the gallery takes drops itself
    mViewModeBtn->setImageOverlay(mSingleFolderMode ? getString("default_mode_btn") : getString("single_folder_mode_btn"));
    mViewModeBtn->setEnabled(mSingleFolderMode || (getAllItemsPanel() == getActivePanel()));
    if (mSingleFolderMode)
    {
        if (isCombinationViewMode())
        {
            LLInventoryFilter& comb_inv_filter = mCombinationInventoryPanel->getFilter();
            comb_inv_filter.setFilterThumbnails(LLInventoryFilter::FILTER_EXCLUDE_THUMBNAILS);
            comb_inv_filter.markDefault();

            LLInventoryFilter& comb_gallery_filter = mCombinationGalleryPanel->getFilter();
            comb_gallery_filter.setFilterThumbnails(LLInventoryFilter::FILTER_ONLY_THUMBNAILS);
            comb_gallery_filter.markDefault();

            // visibility will be controled by updateCombinationVisibility()
            mCombinationGalleryLayoutPanel->setVisible(true);
            mCombinationGalleryPanel->setVisible(true);
            mCombinationListLayoutPanel->setVisible(true);
        }
        else
        {
            LLInventoryFilter& comb_inv_filter = mCombinationInventoryPanel->getFilter();
            comb_inv_filter.setFilterThumbnails(LLInventoryFilter::FILTER_INCLUDE_THUMBNAILS);
            comb_inv_filter.markDefault();

            LLInventoryFilter& comb_gallery_filter = mCombinationGalleryPanel->getFilter();
            comb_gallery_filter.setFilterThumbnails(LLInventoryFilter::FILTER_INCLUDE_THUMBNAILS);
            comb_gallery_filter.markDefault();

            mCombinationLayoutStack->setPanelSpacing(0);
            mCombinationGalleryLayoutPanel->setVisible(mSingleFolderMode && isGalleryViewMode());
            mCombinationGalleryPanel->setVisible(mSingleFolderMode && isGalleryViewMode()); // to prevent or process updates
            mCombinationListLayoutPanel->setVisible(mSingleFolderMode && isListViewMode());
        }
    }
    else
    {
        mCombinationGalleryLayoutPanel->setVisible(false);
        mCombinationGalleryPanel->setVisible(false); // to prevent updates
        mCombinationListLayoutPanel->setVisible(false);
    }
}

void LLPanelMainInventory::updateCombinationVisibility()
{
    if(mSingleFolderMode && isCombinationViewMode())
    {
        bool is_gallery_empty = !mCombinationGalleryPanel->hasVisibleItems();
        bool show_inv_pane = mCombinationInventoryPanel->hasVisibleItems() || is_gallery_empty || mForceShowInvLayout;

        const S32 DRAG_HANDLE_PADDING = 12; // for drag handle to not overlap gallery when both inventories are visible
        mCombinationLayoutStack->setPanelSpacing(show_inv_pane ? DRAG_HANDLE_PADDING : 0);

        mCombinationGalleryLayoutPanel->setVisible(!is_gallery_empty);
        mCombinationListLayoutPanel->setVisible(show_inv_pane);
        LLFolderView* root_folder = mCombinationInventoryPanel->getRootFolder();
        if (root_folder)
        {
            root_folder->setForceArrange(!show_inv_pane);
            if (mCombinationInventoryPanel->hasVisibleItems())
            {
                mForceShowInvLayout = false;
            }
        }
        if(is_gallery_empty)
        {
            mCombinationGalleryPanel->handleModifiedFilter();
        }

        if (mReshapeInvLayout
            && show_inv_pane
            && (mCombinationGalleryPanel->hasVisibleItems() || mCombinationGalleryPanel->areViewsInitialized())
            && mCombinationInventoryPanel->areViewsInitialized())
        {
            mReshapeInvLayout = false;

            // force drop previous shape (because panel doesn't decrease shape properly)
            LLRect list_latout = mCombinationListLayoutPanel->getRect();
            list_latout.mTop = list_latout.mBottom; // min height is at 100, so it should snap to be bigger
            mCombinationListLayoutPanel->setShape(list_latout, false);

            LLRect inv_inner_rect = mCombinationInventoryPanel->getScrollableContainer()->getScrolledViewRect();
            S32 inv_height = inv_inner_rect.getHeight()
                + (mCombinationInventoryPanel->getScrollableContainer()->getBorderWidth() * 2)
                + mCombinationInventoryPanel->getScrollableContainer()->getSize();
            LLRect inner_galery_rect = mCombinationGalleryPanel->getScrollableContainer()->getScrolledViewRect();
            S32 gallery_height = inner_galery_rect.getHeight()
                + (mCombinationGalleryPanel->getScrollableContainer()->getBorderWidth() * 2)
                + mCombinationGalleryPanel->getScrollableContainer()->getSize();
            LLRect layout_rect = mCombinationViewPanel->getRect();

            // by default make it take 1/3 of the panel
            S32 list_default_height = layout_rect.getHeight() / 3;
            // Don't set height from gallery_default_height - needs to account for a resizer in such case
            S32 gallery_default_height = layout_rect.getHeight() - list_default_height;

            if (inv_height > list_default_height
                && gallery_height < gallery_default_height)
            {
                LLRect gallery_latout = mCombinationGalleryLayoutPanel->getRect();
                gallery_latout.mTop = gallery_latout.mBottom + gallery_height;
                mCombinationGalleryLayoutPanel->setShape(gallery_latout, true /*tell stack to account for new shape*/);
            }
            else if (inv_height < list_default_height
                     && gallery_height > gallery_default_height)
            {
                LLRect list_latout = mCombinationListLayoutPanel->getRect();
                list_latout.mTop = list_latout.mBottom + inv_height;
                mCombinationListLayoutPanel->setShape(list_latout, true /*tell stack to account for new shape*/);
            }
            else
            {
                LLRect list_latout = mCombinationListLayoutPanel->getRect();
                list_latout.mTop = list_latout.mBottom + list_default_height;
                mCombinationListLayoutPanel->setShape(list_latout, true /*tell stack to account for new shape*/);
            }
        }
    }

    if (mSingleFolderMode
        && !isGalleryViewMode()
        && mCombInvUUIDNeedsRename.notNull()
        && mCombinationInventoryPanel->areViewsInitialized())
    {
        mCombinationInventoryPanel->armAutoRename(mCombInvUUIDNeedsRename);    // <Kokua/> only this item
        mCombinationInventoryPanel->setSelectionByID(mCombInvUUIDNeedsRename, true);
        LLFolderView* root = mCombinationInventoryPanel->getRootFolder();
        if (root)
        {
            root->scrollToShowSelection();
        }
        mCombInvUUIDNeedsRename.setNull();
    }
}

void LLPanelMainInventory::updateNavButtons()
{
    if(isListViewMode())
    {
        mBackBtn->setEnabled(mCombinationInventoryPanel->isBackwardAvailable());
        mForwardBtn->setEnabled(mCombinationInventoryPanel->isForwardAvailable());
    }
    if(isGalleryViewMode())
    {
        mBackBtn->setEnabled(mCombinationGalleryPanel->isBackwardAvailable());
        mForwardBtn->setEnabled(mCombinationGalleryPanel->isForwardAvailable());
    }
    if(isCombinationViewMode())
    {
        mBackBtn->setEnabled(mCombinationInventoryPanel->isBackwardAvailable());
        mForwardBtn->setEnabled(mCombinationInventoryPanel->isForwardAvailable());
    }

    const LLViewerInventoryCategory* cat = gInventory.getCategory(getCurrentSFVRoot());
    bool up_enabled = (cat && cat->getParentUUID().notNull());
    mUpBtn->setEnabled(up_enabled);
}

LLSidepanelInventory* LLPanelMainInventory::getParentSidepanelInventory()
{
    LLFloaterSidePanelContainer* inventory_container = dynamic_cast<LLFloaterSidePanelContainer*>(gFloaterView->getParentFloater(this));
    if(inventory_container)
    {
        return dynamic_cast<LLSidepanelInventory*>(inventory_container->findChild<LLPanel>("main_panel", true));
    }
    return NULL;
}

void LLPanelMainInventory::setViewMode(EViewModeType mode)
{
    if(mode != mViewMode)
    {
        std::list<LLUUID> forward_history;
        std::list<LLUUID> backward_history;
        U32 sort_order = 0;
        switch(mViewMode)
        {
            case MODE_LIST:
                forward_history = mCombinationInventoryPanel->getNavForwardList();
                backward_history = mCombinationInventoryPanel->getNavBackwardList();
                sort_order = mCombinationInventoryPanel->getSortOrder();
                break;
            case MODE_GALLERY:
                forward_history = mCombinationGalleryPanel->getNavForwardList();
                backward_history = mCombinationGalleryPanel->getNavBackwardList();
                sort_order = mCombinationGalleryPanel->getSortOrder();
                break;
            case MODE_COMBINATION:
                forward_history = mCombinationInventoryPanel->getNavForwardList();
                backward_history = mCombinationInventoryPanel->getNavBackwardList();
                mCombinationInventoryPanel->getRootFolder()->setForceArrange(false);
                sort_order = mCombinationInventoryPanel->getSortOrder();
                break;
        }

        LLUUID cur_root = getCurrentSFVRoot();
        mViewMode = mode;

        updatePanelVisibility();

        if(isListViewMode())
        {
            mCombinationInventoryPanel->changeFolderRoot(cur_root);
            mCombinationInventoryPanel->setNavForwardList(forward_history);
            mCombinationInventoryPanel->setNavBackwardList(backward_history);
            mCombinationInventoryPanel->setSortOrder(sort_order);
        }
        if(isGalleryViewMode())
        {
            mCombinationGalleryPanel->setRootFolder(cur_root);
            mCombinationGalleryPanel->setNavForwardList(forward_history);
            mCombinationGalleryPanel->setNavBackwardList(backward_history);
            mCombinationGalleryPanel->setSortOrder(sort_order, true);
        }
        if(isCombinationViewMode())
        {
            mCombinationInventoryPanel->changeFolderRoot(cur_root);
            mCombinationGalleryPanel->setRootFolder(cur_root);
            mCombinationInventoryPanel->setNavForwardList(forward_history);
            mCombinationInventoryPanel->setNavBackwardList(backward_history);
            mCombinationGalleryPanel->setNavForwardList(forward_history);
            mCombinationGalleryPanel->setNavBackwardList(backward_history);
            mCombinationInventoryPanel->setSortOrder(sort_order);
            mCombinationGalleryPanel->setSortOrder(sort_order, true);
        }

        updateNavButtons();

        onFilterSelected();
        if((isListViewMode() && (mActivePanel->getFilterSubString() != mFilterSubString)) ||
           (isGalleryViewMode() && (mCombinationGalleryPanel->getFilterSubString() != mFilterSubString)))
        {
            onFilterEdit(mFilterSubString);
        }
    }
}

std::string LLPanelMainInventory::getLocalizedRootName()
{
    return mSingleFolderMode ? get_localized_folder_name(getCurrentSFVRoot()) : "";
}

LLUUID LLPanelMainInventory::getCurrentSFVRoot()
{
    if(isListViewMode())
    {
        return mCombinationInventoryPanel->getSingleFolderRoot();
    }
    if(isGalleryViewMode())
    {
        return mCombinationGalleryPanel->getRootFolder();
    }
    if(isCombinationViewMode())
    {
        return mCombinationInventoryPanel->getSingleFolderRoot();
    }
    return LLUUID::null;
}

LLInventoryFilter& LLPanelMainInventory::getCurrentFilter()
{
    if(mSingleFolderMode && isGalleryViewMode())
    {
        return mCombinationGalleryPanel->getFilter();
    }
    else
    {
        return mActivePanel->getFilter();
    }
}

void LLPanelMainInventory::setGallerySelection(const LLUUID& item_id, bool new_window)
{
    if(mSingleFolderMode && isGalleryViewMode())
    {
        mCombinationGalleryPanel->changeItemSelection(item_id, true);
    }
    else if(mSingleFolderMode && isCombinationViewMode())
    {
        if(mCombinationGalleryPanel->getFilter().checkAgainstFilterThumbnails(item_id))
        {
            mCombinationGalleryPanel->changeItemSelection(item_id, false);
            scrollToGallerySelection();
        }
        else
        {
            mCombinationInventoryPanel->setSelection(item_id, true);
            scrollToInvPanelSelection();
        }
    }
    else if (mSingleFolderMode && isListViewMode())
    {
        mCombinationInventoryPanel->setSelection(item_id, true);
    }
}

void LLPanelMainInventory::scrollToGallerySelection()
{
    mCombinationGalleryPanel->scrollToShowItem(mCombinationGalleryPanel->getFirstSelectedItemID());
}

void LLPanelMainInventory::scrollToInvPanelSelection()
{
    mCombinationInventoryPanel->getRootFolder()->scrollToShowSelection();
}

// List Commands                                                              //
////////////////////////////////////////////////////////////////////////////////
