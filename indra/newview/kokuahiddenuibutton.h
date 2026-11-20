/**
 * @file kokuahiddenuibutton.h
 * @author Kentron Katana
 * @brief Keeps the "Hide controls" toolbar button on screen while the UI hides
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

#ifndef KOKUA_KOKUAHIDDENUIBUTTON_H
#define KOKUA_KOKUAHIDDENUIBUTTON_H

#include "llframetimer.h"
#include "llview.h"

#include <functional>

// When the UI is hidden and the "Hide controls" button is on a toolbar, the button
// flashes, the UI hides and the button fades out where it was. While the UI stays
// hidden, the button fades in when the mouse comes back to that spot, fades out when
// it leaves, and a click on it shows the UI again.
class KokuaHiddenUIButton : public LLView
{
public:
    // Starts hiding the UI from the toolbar button. Returns false when no toolbar shows
    // the button; the caller then hides the UI right away.
    static bool startHiding(const std::function<void()>& toggle_ui);
    // The UI is back: stop showing the button
    static void onUIShown();

    void draw() override;
    bool handleMouseDown(S32 x, S32 y, MASK mask) override;

private:
    KokuaHiddenUIButton();

    enum EPhase { PHASE_IDLE, PHASE_FLASH, PHASE_HIDDEN };

    EPhase                  mPhase;
    LLFrameTimer            mTimer;
    LLHandle<LLView>        mButton;        // a copy of the toolbar button, drawn while the UI is hidden
    std::function<void()>   mToggleUI;
    F32                     mAlpha;
    bool                    mHoverArmed;    // the mouse left the spot once since the UI hid

    static KokuaHiddenUIButton* sInstance;
};

#endif // KOKUA_KOKUAHIDDENUIBUTTON_H
