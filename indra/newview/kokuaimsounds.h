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
// It plays in place of the usual new conversation sound, when an incoming message opens the conversation: once it is
// closed, the next message that opens it sounds again.
namespace KokuaIMSounds
{
    // The entry of an avatar or a group, an undefined LLSD if it has none
    LLSD getEntry(const LLUUID& id);
    void setEntry(const LLUUID& id, const LLUUID& sound, const std::string& sound_name, bool play_in_dnd);
    void removeEntry(const LLUUID& id);

    // Plays a sound for this user only, like the other interface sounds (UI volume)
    void play(const LLUUID& sound);

    // For both, id is the avatar of a P2P session, the session id otherwise (a group's).
    // True when the avatar or group has a sound of its own: the usual IM sounds must not play for its messages.
    bool hasSound(const LLUUID& id);
    // Called when an incoming message opens a conversation: plays its sound (not in Do Not Disturb, unless the entry
    // allows it). True when it has one, so the usual new conversation sound must not play.
    bool playForNewSession(const LLUUID& id);
}

#endif // KOKUA_KOKUAIMSOUNDS_H
