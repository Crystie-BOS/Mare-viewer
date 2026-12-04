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
#include "llimview.h"
#include "llui.h"
#include "llviewercontrol.h"

#include <set>

namespace
{
    // The conversations whose sound has played: again only once they are closed and a new one opens
    class SoundedSessions : public LLIMSessionObserver
    {
    public:
        // True the first time for a session
        bool firstMessage(const LLUUID& session_id)
        {
            if (!mObserving)
            {
                LLIMMgr::getInstance()->addSessionObserver(this);
                mObserving = true;
            }
            return mSessions.insert(session_id).second;
        }

        void sessionAdded(const LLUUID&, const std::string&, const LLUUID&, bool) override {}
        void sessionActivated(const LLUUID&, const std::string&, const LLUUID&) override {}
        void sessionVoiceOrIMStarted(const LLUUID&) override {}
        void sessionRemoved(const LLUUID& session_id) override { mSessions.erase(session_id); }
        void sessionIDUpdated(const LLUUID& old_session_id, const LLUUID& new_session_id) override
        {
            if (mSessions.erase(old_session_id))
            {
                mSessions.insert(new_session_id);
            }
        }

    private:
        std::set<LLUUID> mSessions;
        bool mObserving = false;
    };

    SoundedSessions sSoundedSessions;
}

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

    const LLSD entry = custom_sounds ? getEntry(id) : LLSD();
    if (entry.isMap() && entry["sound"].asUUID().notNull())
    {
        // The first message of a conversation that was not open
        const bool first = sSoundedSessions.firstMessage(msg["session_id"].asUUID());
        if (first && (!gAgent.isDoNotDisturb() || entry["dnd"].asBoolean()))
        {
            play(entry["sound"].asUUID());
        }
        return true;    // its own sound, once: never the usual one
    }
    return false;
}

}
