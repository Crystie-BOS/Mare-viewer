/**
 * @file kokuaimsounds.h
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

#ifndef KOKUA_KOKUAIMSOUNDS_H
#define KOKUA_KOKUAIMSOUNDS_H

#include "llsd.h"
#include "lluuid.h"

// The sounds are kept per account in KokuaIMSounds: avatar or group id -> { sound, name, dnd }.
// Only the first unread message of a conversation plays it: once the conversation has been looked at, the next
// message sounds again.
namespace KokuaIMSounds
{
    // The entry of an avatar or a group, an undefined LLSD if it has none
    LLSD getEntry(const LLUUID& id);
    void setEntry(const LLUUID& id, const LLUUID& sound, const std::string& sound_name, bool play_in_dnd);
    void removeEntry(const LLUUID& id);

    // Plays a sound for this user only, like the other interface sounds (UI volume)
    void play(const LLUUID& sound);

    // Called by notify_of_message() for a message of another participant; id is the avatar of a P2P session, the
    // session id otherwise (a group's). True when the usual IM sound must not play for this message.
    bool handleMessage(const LLSD& msg, const LLUUID& id);
}

#endif // KOKUA_KOKUAIMSOUNDS_H
