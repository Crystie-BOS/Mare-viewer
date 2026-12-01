/**
 * @file kokuaimsounds.cpp
 * @author Kentron Katana
 * @brief A sound of its own for the IMs of a chosen avatar or group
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

#include "kokuaimsounds.h"

#include "llagent.h"
#include "llui.h"
#include "llviewercontrol.h"

namespace KokuaIMSounds
{

LLSD getEntry(const LLUUID& id)
{
    if (id.isNull())
    {
        return LLSD();
    }
    const LLSD sounds = gSavedPerAccountSettings.getLLSD("KokuaIMSounds");
    return sounds.has(id.asString()) ? sounds[id.asString()] : LLSD();
}

void setEntry(const LLUUID& id, const LLUUID& sound, const std::string& sound_name, bool play_in_dnd)
{
    if (id.isNull() || sound.isNull())
    {
        return;
    }
    LLSD sounds = gSavedPerAccountSettings.getLLSD("KokuaIMSounds");
    if (!sounds.isMap())
    {
        sounds = LLSD::emptyMap();
    }
    LLSD entry;
    entry["sound"] = sound;
    entry["name"] = sound_name;
    entry["dnd"] = play_in_dnd;
    sounds[id.asString()] = entry;
    gSavedPerAccountSettings.setLLSD("KokuaIMSounds", sounds);
}

void removeEntry(const LLUUID& id)
{
    LLSD sounds = gSavedPerAccountSettings.getLLSD("KokuaIMSounds");
    if (sounds.isMap() && sounds.has(id.asString()))
    {
        sounds.erase(id.asString());
        gSavedPerAccountSettings.setLLSD("KokuaIMSounds", sounds);
    }
}

void play(const LLUUID& sound)
{
    if (sound.notNull() && LLUI::getInstance()->mAudioCallback)
    {
        LLUI::getInstance()->mAudioCallback(sound);
    }
}

bool handleMessage(const LLSD& msg, const LLUUID& id)
{
    static LLCachedControl<bool> custom_sounds(gSavedSettings, "KokuaIMCustomSounds", true);

    // The first message of the other participants since the conversation was last looked at
    const bool first = msg["participant_unread"].asInteger() <= 1;

    const LLSD entry = custom_sounds ? getEntry(id) : LLSD();
    if (entry.isMap() && entry["sound"].asUUID().notNull())
    {
        if (first && (!gAgent.isDoNotDisturb() || entry["dnd"].asBoolean()))
        {
            play(entry["sound"].asUUID());
        }
        return true;    // its own sound, once: never the usual one
    }
    return false;
}

}
