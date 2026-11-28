/**
 * @file kokuafloaterimsound.cpp
 * @author Kentron Katana
 * @brief Sets the sound of its own of an avatar's or a group's IMs: a sound dropped from the inventory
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

#include "kokuafloaterimsound.h"

#include "kokuaimsounds.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llfloaterreg.h"
#include "llinventorymodel.h"
#include "lltextbox.h"
#include "llviewerinventory.h"

KokuaFloaterIMSound::KokuaFloaterIMSound(const LLSD& key)
:   LLFloater(key)
{
}

bool KokuaFloaterIMSound::postBuild()
{
    mSoundName = getChild<LLTextBox>("sound_name");
    mPlayInDND = getChild<LLCheckBoxCtrl>("play_in_dnd");
    mPlayInDND->setCommitCallback([this](LLUICtrl*, const LLSD&) { onDND(); });
    getChild<LLButton>("test_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onTest(); });
    getChild<LLButton>("remove_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onRemove(); });
    getChild<LLButton>("close_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { closeFloater(); });
    return true;
}

void KokuaFloaterIMSound::onOpen(const LLSD& key)
{
    mID = key["id"].asUUID();
    LLStringUtil::format_map_t args;
    args["[NAME]"] = key["name"].asString();
    setTitle(getString("title", args));
    refresh();
}

//static
void KokuaFloaterIMSound::show(const LLUUID& id, const std::string& name)
{
    if (id.notNull())
    {
        LLFloaterReg::showInstance("kokua_im_sound", LLSD().with("id", id).with("name", name));
    }
}

void KokuaFloaterIMSound::refresh()
{
    const LLSD entry = KokuaIMSounds::getEntry(mID);
    const bool has_sound = entry.isMap() && entry["sound"].asUUID().notNull();
    mSoundName->setText(has_sound ? entry["name"].asString() : getString("no_sound"));
    mPlayInDND->setValue(has_sound && entry["dnd"].asBoolean());
    mPlayInDND->setEnabled(has_sound);
    getChildView("test_btn")->setEnabled(has_sound);
    getChildView("remove_btn")->setEnabled(has_sound);
}

bool KokuaFloaterIMSound::handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop, EDragAndDropType cargo_type,
                                            void* cargo_data, EAcceptance* accept, std::string& tooltip_msg)
{
    if (cargo_type != DAD_SOUND)
    {
        *accept = ACCEPT_NO;
        return true;
    }
    const LLViewerInventoryItem* item = static_cast<const LLViewerInventoryItem*>(cargo_data);
    if (!item || !gInventory.getItem(item->getUUID()) || item->getAssetUUID().isNull())
    {
        *accept = ACCEPT_NO;    // only a sound of the user's own inventory, whose asset can be played
        return true;
    }
    *accept = ACCEPT_YES_COPY_SINGLE;
    if (drop)
    {
        const LLSD entry = KokuaIMSounds::getEntry(mID);
        KokuaIMSounds::setEntry(mID, item->getAssetUUID(), item->getName(), entry.isMap() && entry["dnd"].asBoolean());
        refresh();
    }
    return true;
}

void KokuaFloaterIMSound::onTest()
{
    KokuaIMSounds::play(KokuaIMSounds::getEntry(mID)["sound"].asUUID());
}

void KokuaFloaterIMSound::onRemove()
{
    KokuaIMSounds::removeEntry(mID);
    refresh();
}

void KokuaFloaterIMSound::onDND()
{
    const LLSD entry = KokuaIMSounds::getEntry(mID);
    if (entry.isMap())
    {
        KokuaIMSounds::setEntry(mID, entry["sound"].asUUID(), entry["name"].asString(), mPlayInDND->getValue().asBoolean());
    }
}
