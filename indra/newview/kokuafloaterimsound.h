/**
 * @file kokuafloaterimsound.h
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

#ifndef KOKUA_KOKUAFLOATERIMSOUND_H
#define KOKUA_KOKUAFLOATERIMSOUND_H

#include "llfloater.h"

class LLCheckBoxCtrl;
class LLTextBox;

// One floater per avatar or group: its key is { id, name }
class KokuaFloaterIMSound : public LLFloater
{
    friend class LLFloaterReg;
public:
    bool postBuild() override;
    void onOpen(const LLSD& key) override;
    bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop, EDragAndDropType cargo_type, void* cargo_data,
                           EAcceptance* accept, std::string& tooltip_msg) override;

    // Opens it for an avatar or a group
    static void show(const LLUUID& id, const std::string& name);

private:
    KokuaFloaterIMSound(const LLSD& key);

    void refresh() override;
    void onTest();
    void onRemove();
    void onDND();

    LLUUID          mID;
    LLTextBox*      mSoundName = nullptr;
    LLCheckBoxCtrl* mPlayInDND = nullptr;
};

#endif // KOKUA_KOKUAFLOATERIMSOUND_H
