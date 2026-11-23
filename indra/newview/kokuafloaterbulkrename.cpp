/**
 * @file kokuafloaterbulkrename.cpp, adapted from llfloaterbulkpermissions.cpp
 * @author Michelle2 Zenovka (original) Chorazin Allen for kokuafloaterbulkrename
 * @brief A floater which allows task inventory item's names to be changed en masse.
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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
#include "kokuafloaterbulkrename.h"
#include "llfloaterperms.h" // for utilities
#include "llagent.h"
#include "llchat.h"
#include "llinventorydefines.h"
//#include "llregex.h"          // <Kokua/> the regular expression is compiled here
#include "lllineeditor.h"       // <Kokua/>
#include "llscrollbar.h"        // <Kokua/>
#include "lluicolortable.h"     // <Kokua/>
#include "llviewerwindow.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerregion.h"
#include "llresmgr.h"
#include "llbutton.h"
#include "lldir.h"
#include "llviewerstats.h"
#include "lluictrlfactory.h"
#include "llselectmgr.h"
#include "llcheckboxctrl.h"

#include "roles_constants.h" // for GP_OBJECT_MANIPULATE


KokuaFloaterBulkRename::KokuaFloaterBulkRename(const LLSD& seed)
:   LLFloater(seed),
    mDone(false)
{
    mID.generate();
    mCommitCallbackRegistrar.add("BulkRename.Ok",       boost::bind(&KokuaFloaterBulkRename::onOkBtn, this));
    mCommitCallbackRegistrar.add("BulkRename.Apply",    boost::bind(&KokuaFloaterBulkRename::onApplyBtn, this));
    mCommitCallbackRegistrar.add("BulkRename.Close",    boost::bind(&KokuaFloaterBulkRename::onCloseBtn, this));
    mCommitCallbackRegistrar.add("BulkRename.CheckAll", boost::bind(&KokuaFloaterBulkRename::onCheckAll, this));
    mCommitCallbackRegistrar.add("BulkRename.UncheckAll",   boost::bind(&KokuaFloaterBulkRename::onUncheckAll, this));
}

bool KokuaFloaterBulkRename::postBuild()
{
    //with these being named BulkChange rather than BulkPermissions I'm inclined to not create my own set for renaming
    mBulkChangeIncludeAnimations = gSavedSettings.getBOOL("BulkChangeIncludeAnimations");
    mBulkChangeIncludeBodyParts = gSavedSettings.getBOOL("BulkChangeIncludeBodyParts");
    mBulkChangeIncludeClothing = gSavedSettings.getBOOL("BulkChangeIncludeClothing");
    mBulkChangeIncludeGestures = gSavedSettings.getBOOL("BulkChangeIncludeGestures");
    mBulkChangeIncludeNotecards = gSavedSettings.getBOOL("BulkChangeIncludeNotecards");
    mBulkChangeIncludeObjects = gSavedSettings.getBOOL("BulkChangeIncludeObjects");
    mBulkChangeIncludeScripts = gSavedSettings.getBOOL("BulkChangeIncludeScripts");
    mBulkChangeIncludeSounds = gSavedSettings.getBOOL("BulkChangeIncludeSounds");
    mBulkChangeIncludeTextures = gSavedSettings.getBOOL("BulkChangeIncludeTextures");
    mBulkChangeIncludeSettings = gSavedSettings.getBOOL("BulkChangeIncludeSettings");

    // <Kokua> the search term shows while typing whether it is a valid regular expression
    mSearchEditor = getChild<LLLineEditor>("search_term");
    mSearchEditor->setKeystrokeCallback(&KokuaFloaterBulkRename::onSearchKeystroke, this);
    // </Kokua>

    return true;
}

// <Kokua> invalid and too complex regular expressions, as in the script / notecard search
//static
void KokuaFloaterBulkRename::onSearchKeystroke(LLLineEditor* caller, void* user_data)
{
    KokuaFloaterBulkRename* self = static_cast<KokuaFloaterBulkRename*>(user_data);
    boost::regex regex;
    std::string error;
    self->showRegexState(self->compileSearch(regex, error) ? REGEX_OK : REGEX_INVALID, error);
}

bool KokuaFloaterBulkRename::compileSearch(boost::regex& regex, std::string& error) const
{
    try
    {
        regex.assign(mSearchEditor->getText(), boost::regex::perl);
        return true;
    }
    catch (const boost::regex_error& e)
    {
        error = e.what();
        return false;
    }
}

// Red search term for an invalid pattern, orange for one boost gave up on, with the reason in the tooltip
void KokuaFloaterBulkRename::showRegexState(ERegexState state, const std::string& error)
{
    if (state == REGEX_INVALID)
    {
        mSearchEditor->setFgColor(LLUIColorTable::instance().getColor("KokuaRegexErrorColor"));
        LLStringUtil::format_map_t args;
        args["[ERROR]"] = error;
        mSearchEditor->setToolTip(getString("regex_invalid", args));
    }
    else if (state == REGEX_TOO_COMPLEX)
    {
        mSearchEditor->setFgColor(LLUIColorTable::instance().getColor("KokuaRegexTooComplexColor"));
        mSearchEditor->setToolTip(getString("regex_too_complex"));
    }
    else
    {
        mSearchEditor->setFgColor(LLUIColorTable::instance().getColor("TextFgColor"));
        mSearchEditor->setToolTip(LLStringUtil::null);
    }
}
// </Kokua>

// <Kokua> the messages are rows, as in the script queue: they were the list's comment text, which keeps
// only its first 4096 bytes (widgets/text.xml), so an object with many items lost the end of the messages,
// and its scroll bar did not take drags or quick clicks. The list follows the new rows while at its end.
void KokuaFloaterBulkRename::addMessage(const std::string& message)
{
    LLScrollListCtrl* list = getChild<LLScrollListCtrl>("queue output");
    const bool at_end = list->getScrollbar()->isAtEnd();
    list->addSimpleElement(message, ADD_BOTTOM);
    if (at_end)
    {
        list->setScrollPos(list->getScrollPos() + 1);
    }
}

// Apply and OK wait for the end of a run: a new one would change the search term under the objects still coming
void KokuaFloaterBulkRename::setRunning(bool running)
{
    getChildView("ok")->setEnabled(!running);
    getChildView("apply")->setEnabled(!running);
}
// </Kokua>

bool KokuaFloaterBulkRename::doApply()
{
    // Inspects a stream of selected object contents and adds modifiable ones to the given array.
    class ModifiableGatherer : public LLSelectedNodeFunctor
    {
    public:
        ModifiableGatherer(std::vector<LLUUID>& q) : mQueue(q) { mQueue.reserve(32); }
        virtual bool apply(LLSelectNode* node)
        {
            if( node->allowOperationOnNode(PERM_MODIFY, GP_OBJECT_MANIPULATE) )
            {
                mQueue.push_back(node->getObject()->getID());
            }
            return true;
        }
    private:
        std::vector<LLUUID>& mQueue;
    };
    LLScrollListCtrl* list = getChild<LLScrollListCtrl>("queue output");
    list->deleteAllItems();
    list->setEnabled(true);

    // <Kokua> nothing is renamed with an empty or invalid search term: say why, and keep the floater open.
    // An empty one is a valid regular expression, but it matches everywhere and would rename every item.
    if (mSearchEditor->getText().empty())
    {
        addMessage(getString("search_empty"));
        return false;
    }
    std::string error;
    if (!compileSearch(mRegex, error))
    {
        showRegexState(REGEX_INVALID, error);
        LLStringUtil::format_map_t args;
        args["[ERROR]"] = error;
        addMessage(getString("regex_invalid", args));
        return false;
    }
    showRegexState(REGEX_OK);
    mTooComplexCount = 0;
    // </Kokua>

    ModifiableGatherer gatherer(mObjectIDs);
    LLSelectMgr::getInstance()->getSelection()->applyToNodes(&gatherer);
    if(mObjectIDs.empty())
    {
        //list->addCommentText(getString("nothing_to_modify_text"));
        addMessage(getString("nothing_to_modify_text"));    // <Kokua/>
    }
    else
    {
        mDone = false;
        setRunning(true);   // <Kokua/> until the end of the run, in nextObject()
        if (!start())
        {
            LL_WARNS() << "Unexpected bulk permission change failure." << LL_ENDL;
        }
    }
    return true;
}


// This is the callback method for the viewer object currently being
// worked on.
// NOT static, virtual!
void KokuaFloaterBulkRename::inventoryChanged(LLViewerObject* viewer_object,
                                             LLInventoryObject::object_list_t* inv,
                                             S32,
                                             void* q_id)
{
    //LL_INFOS() << "changed object: " << viewer_object->getID() << LL_ENDL;

    //Remove this listener from the object since its
    //listener callback is now being executed.

    //We remove the listener here because the function
    //removeVOInventoryListener removes the listener from a ViewerObject
    //which it internally stores.

    //If we call this further down in the function, calls to handleInventory
    //and nextObject may update the interally stored viewer object causing
    //the removal of the incorrect listener from an incorrect object.

    //Fixes SL-6119:Recompile scripts fails to complete
    removeVOInventoryListener();

    if (viewer_object && inv && (viewer_object->getID() == mCurrentObjectID) )
    {
        handleInventory(viewer_object, inv);
    }
    else
    {
        // something went wrong...
        // note that we're not working on this one, and move onto the
        // next object in the list.
        LL_WARNS() << "No inventory for " << mCurrentObjectID << LL_ENDL;
        nextObject();
    }
}

void KokuaFloaterBulkRename::onOkBtn()
{
    if (doApply())  // <Kokua/> stays open to fix an invalid search term
    {
        closeFloater();
    }
}

void KokuaFloaterBulkRename::onApplyBtn()
{
    doApply();
}

void KokuaFloaterBulkRename::onCloseBtn()
{
    gSavedSettings.setBOOL("BulkChangeIncludeAnimations", mBulkChangeIncludeAnimations);
    gSavedSettings.setBOOL("BulkChangeIncludeBodyParts", mBulkChangeIncludeBodyParts);
    gSavedSettings.setBOOL("BulkChangeIncludeClothing", mBulkChangeIncludeClothing);
    gSavedSettings.setBOOL("BulkChangeIncludeGestures", mBulkChangeIncludeGestures);
    gSavedSettings.setBOOL("BulkChangeIncludeNotecards", mBulkChangeIncludeNotecards);
    gSavedSettings.setBOOL("BulkChangeIncludeObjects", mBulkChangeIncludeObjects);
    gSavedSettings.setBOOL("BulkChangeIncludeScripts", mBulkChangeIncludeScripts);
    gSavedSettings.setBOOL("BulkChangeIncludeSounds", mBulkChangeIncludeSounds);
    gSavedSettings.setBOOL("BulkChangeIncludeTextures", mBulkChangeIncludeTextures);
    gSavedSettings.setBOOL("BulkChangeIncludeSettings", mBulkChangeIncludeSettings);
    closeFloater();
}

bool KokuaFloaterBulkRename::start()
{
    //mSearchRegExp = getChild<LLUICtrl>("search_term")->getValue().asString();  // <Kokua/> compiled in doApply()
    //LL_INFOS() << "Search term is " << mSearchRegExp << LL_ENDL;
    mReplaceWith = getChild<LLUICtrl>("replace_term")->getValue().asString();
    //LL_INFOS() << "Replace term is " << mReplaceWith << LL_ENDL;
    // note: number of top-level objects to modify is mObjectIDs.size().
    //getChild<LLScrollListCtrl>("queue output")->setCommentText(getString("start_text"));
    addMessage(getString("start_text"));    // <Kokua/>
    return nextObject();
}

// Go to the next object and start if found. Returns false if no objects left, true otherwise.
bool KokuaFloaterBulkRename::nextObject()
{
    S32 count;
    bool successful_start = false;
    do
    {
        count = static_cast<S32>(mObjectIDs.size());
        //LL_INFOS() << "Objects left to process = " << count << LL_ENDL;
        mCurrentObjectID.setNull();
        if(count > 0)
        {
            successful_start = popNext();
            //LL_INFOS() << (successful_start ? "successful" : "unsuccessful") << LL_ENDL;
        }
    } while((mObjectIDs.size() > 0) && !successful_start);

    // <Kokua> at the real end, when no object is pending: isDone() was already true while the inventory
    // of the last object was still on its way, so its items came after "Finished"
    //if(isDone() && !mDone)
    if (!successful_start && !mDone)
    {
        // The skipped items are easy to miss among the others
        if (mTooComplexCount > 0)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = llformat("%d", mTooComplexCount);
            addMessage(getString(mTooComplexCount == 1 ? "too_complex_one" : "too_complex_many", args));
        }
        //getChild<LLScrollListCtrl>("queue output")->addCommentText(getString("done_text"));
        addMessage(getString("done_text"));
        setRunning(false);
        mDone = true;
    }
    // </Kokua>
    return successful_start;
}

// Pop the top object off of the queue.
// Return true if the queue has started, otherwise false.
bool KokuaFloaterBulkRename::popNext()
{
    // get the head element from the container, and attempt to get its inventory.
    bool rv = false;
    S32 count = static_cast<S32>(mObjectIDs.size());
    if(mCurrentObjectID.isNull() && (count > 0))
    {
        mCurrentObjectID = mObjectIDs.at(0);
        //LL_INFOS() << "mCurrentID: " << mCurrentObjectID << LL_ENDL;
        mObjectIDs.erase(mObjectIDs.begin());
        LLViewerObject* obj = gObjectList.findObject(mCurrentObjectID);
        if(obj)
        {
            //LL_INFOS() << "requesting inv for " << mCurrentObjectID << LL_ENDL;
            LLUUID* id = new LLUUID(mID);
            registerVOInventoryListener(obj,id);
            requestVOInventory();
            rv = true;
        }
        else
        {
            LL_INFOS()<<"NULL LLViewerObject" <<LL_ENDL;
        }
    }
    return rv;
}


void KokuaFloaterBulkRename::doCheckUncheckAll(bool check)
{
    gSavedSettings.setBOOL("BulkChangeIncludeAnimations", check);
    gSavedSettings.setBOOL("BulkChangeIncludeBodyParts" , check);
    gSavedSettings.setBOOL("BulkChangeIncludeClothing"  , check);
    gSavedSettings.setBOOL("BulkChangeIncludeGestures"  , check);
    gSavedSettings.setBOOL("BulkChangeIncludeNotecards" , check);
    gSavedSettings.setBOOL("BulkChangeIncludeObjects"   , check);
    gSavedSettings.setBOOL("BulkChangeIncludeScripts"   , check);
    gSavedSettings.setBOOL("BulkChangeIncludeSounds"    , check);
    gSavedSettings.setBOOL("BulkChangeIncludeTextures"  , check);
    gSavedSettings.setBOOL("BulkChangeIncludeSettings"  , check);
}


void KokuaFloaterBulkRename::handleInventory(LLViewerObject* viewer_obj, LLInventoryObject::object_list_t* inv)
{
    //LLScrollListCtrl* list = getChild<LLScrollListCtrl>("queue output");    // <Kokua/> messages go through addMessage()

    LLInventoryObject::object_list_t::const_iterator it = inv->begin();
    LLInventoryObject::object_list_t::const_iterator end = inv->end();
    for ( ; it != end; ++it)
    {
        LLAssetType::EType asstype = (*it)->getType();
        if(
            ( asstype == LLAssetType::AT_ANIMATION && gSavedSettings.getBOOL("BulkChangeIncludeAnimations")) ||
            ( asstype == LLAssetType::AT_BODYPART  && gSavedSettings.getBOOL("BulkChangeIncludeBodyParts" )) ||
            ( asstype == LLAssetType::AT_CLOTHING  && gSavedSettings.getBOOL("BulkChangeIncludeClothing"  )) ||
            ( asstype == LLAssetType::AT_GESTURE   && gSavedSettings.getBOOL("BulkChangeIncludeGestures"  )) ||
            ( asstype == LLAssetType::AT_NOTECARD  && gSavedSettings.getBOOL("BulkChangeIncludeNotecards" )) ||
            ( asstype == LLAssetType::AT_OBJECT    && gSavedSettings.getBOOL("BulkChangeIncludeObjects"   )) ||
            ( asstype == LLAssetType::AT_LSL_TEXT  && gSavedSettings.getBOOL("BulkChangeIncludeScripts"   )) ||
            ( asstype == LLAssetType::AT_SOUND     && gSavedSettings.getBOOL("BulkChangeIncludeSounds"    )) ||
            ( asstype == LLAssetType::AT_SETTINGS  && gSavedSettings.getBOOL("BulkChangeIncludeSettings"  )) ||
            ( asstype == LLAssetType::AT_TEXTURE   && gSavedSettings.getBOOL("BulkChangeIncludeTextures"  )))
        {
            LLViewerObject* object = gObjectList.findObject(viewer_obj->getID());

            if (object)
            {
                LLInventoryItem* item = (LLInventoryItem*)((LLInventoryObject*)(*it));
                LLViewerInventoryItem* new_item = (LLViewerInventoryItem*)item;
                LLPermissions perm(new_item->getPermissions());

                std::string invname= item->getName();

                LLUIString status_text;

                if (gAgent.allowOperation(PERM_MODIFY, perm, GP_OBJECT_MANIPULATE))
                {
                    // Do we get a match on the regex?
                    // <Kokua> compiled once in doApply(). An item boost gives up on keeps its name
                    // (ll_regex_replace() returned "regexfail" for it, which became its name)
                    //if (ll_regex_search(item->getName(), (boost::regex)mSearchRegExp))
                    bool matched = false;
                    bool too_complex = false;
                    std::string new_name;
                    try
                    {
                        matched = boost::regex_search(item->getName(), mRegex);
                        if (matched)
                        {
                            new_name = boost::regex_replace(item->getName(), mRegex, mReplaceWith);
                        }
                    }
                    catch (const std::runtime_error& e)
                    {
                        LL_WARNS() << "Bulk rename gave up on '" << item->getName() << "': " << e.what() << LL_ENDL;
                        too_complex = true;
                    }
                    if (too_complex)
                    {
                        showRegexState(REGEX_TOO_COMPLEX);
                        status_text = getString("too_complex_text");
                        ++mTooComplexCount;
                    }
                    else if (matched)
                    // </Kokua>
                    {
                        //LL_INFOS() << "Got a hit on " << item->getName() << " with " << mSearchRegExp << " renamed to " << new_name << LL_ENDL;
                        new_item->rename(new_name);
                        status_text = getString("renaming_text");
                        status_text.setArg("[NEWNAME]", new_name);
                    }
                    if (!too_complex)   // <Kokua/> a skipped item is left alone
                    {
                        updateInventory(object,new_item,TASK_INVENTORY_ITEM_KEY,false);
                    }
                }
                else
                {
                    status_text = getString("nomod_text");
                }
                status_text.setArg("[NAME]", invname.c_str());

                //list->addCommentText(status_text.getString());
                // <Kokua> the items the search term does not match have no message: they added empty lines
                if (!status_text.getString().empty())
                {
                    addMessage(status_text.getString());
                }
                // </Kokua>
            }
        }
    }
    nextObject();
}

// Avoid inventory callbacks etc by just fire and forgetting the message with the name update
// we could do this via LLViewerObject::updateInventory but that uses inventory call backs and
// we would have a dodgy item iterator

void KokuaFloaterBulkRename::updateInventory(LLViewerObject* object, LLViewerInventoryItem* item, U8 key, bool is_new)
{
    // This slices the object into what we're concerned about on the viewer.
    // The simulator will take the permissions and transfer ownership.
    //LL_INFOS() << "Processing " << item->getName() << LL_ENDL;
    LLPointer<LLViewerInventoryItem> task_item =
        new LLViewerInventoryItem(item->getUUID(), mID, item->getPermissions(),
                                  item->getAssetUUID(), item->getType(),
                                  item->getInventoryType(),
                                  item->getName(), item->getDescription(),
                                  item->getSaleInfo(),
                                  item->getFlags(),
                                  item->getCreationDate());
    task_item->setTransactionID(item->getTransactionID());
    LLMessageSystem* msg = gMessageSystem;
    msg->newMessageFast(_PREHASH_UpdateTaskInventory);
    msg->nextBlockFast(_PREHASH_AgentData);
    msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
    msg->nextBlockFast(_PREHASH_UpdateData);
    msg->addU32Fast(_PREHASH_LocalID, object->mLocalID);
    msg->addU8Fast(_PREHASH_Key, key);
    msg->nextBlockFast(_PREHASH_InventoryData);
    task_item->packMessage(msg);
    msg->sendReliable(object->getRegion()->getHost());
}
