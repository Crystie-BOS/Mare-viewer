/**
 * @file kokuahiddenuibutton.cpp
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

#include "llviewerprecompiledheaders.h"

#include "kokuahiddenuibutton.h"

#include "llcallbacklist.h"
#include "llrootview.h"
#include "lltoolbarview.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"

static const std::string HIDE_UI_COMMAND("hide_ui");
static const F32 FLASH_SECONDS = 1.f;       // one flash of the toolbar buttons (0.5 s on, 0.5 s off)
static const F32 FADE_SECONDS = 0.5f;      // fade in and fade out

KokuaHiddenUIButton* KokuaHiddenUIButton::sInstance = nullptr;

static LLView::Params hidden_ui_button_params()
{
    LLView::Params p;
    p.name("kokua_hidden_ui_button");
    return p;
}

KokuaHiddenUIButton::KokuaHiddenUIButton()
:   LLView(hidden_ui_button_params()),
    mPhase(PHASE_IDLE),
    mAlpha(0.f),
    mHoverArmed(false)
{
    setMouseOpaque(false);
    setVisible(false);
}

// static
bool KokuaHiddenUIButton::startHiding(const std::function<void()>& toggle_ui)
{
    static LLCachedControl<bool> enabled(gSavedSettings, "KokuaHideUIButtonFade", true);
    if (!enabled || !gToolBarView || !gViewerWindow)
    {
        return false;
    }
    const LLCommandId command_id(HIDE_UI_COMMAND);
    const S32 location = gToolBarView->hasCommand(command_id);
    LLToolBar* toolbar = (location == LLToolBarEnums::TOOLBAR_NONE) ? nullptr : gToolBarView->getToolbar((LLToolBarEnums::EToolBarLocation)location);
    if (!toolbar)
    {
        return false;
    }
    LLView* button = gToolBarView->findChildView(HIDE_UI_COMMAND, true);
    if (!button || !button->isInVisibleChain())
    {
        return false;
    }

    if (!sInstance)
    {
        sInstance = new KokuaHiddenUIButton();
        gViewerWindow->getRootView()->addChild(sInstance);
    }
    if (sInstance->mPhase == PHASE_FLASH)
    {
        // Already on its way out
        return true;
    }

    LLRect rect;
    button->localRectToOtherView(button->getLocalRect(), &rect, gViewerWindow->getRootView());
    sInstance->setRect(rect);

    // The toolbar hides with the rest of the UI and can change its buttons meanwhile:
    // draw our own copy of the button, made by the same toolbar, with the size it had
    if (LLView* old_copy = sInstance->mButton.get())
    {
        sInstance->removeChild(old_copy);
        delete old_copy;
    }
    LLView* copy = toolbar->createButton(command_id);
    if (!copy)
    {
        return false;
    }
    copy->setRect(LLRect(0, rect.getHeight(), rect.getWidth(), 0));
    copy->setMouseOpaque(false);
    sInstance->addChild(copy);
    sInstance->mButton = copy->getHandle();
    sInstance->mToggleUI = toggle_ui;
    sInstance->mPhase = PHASE_FLASH;
    sInstance->mTimer.reset();
    sInstance->setVisible(true);
    gToolBarView->flashCommand(command_id, true, true);
    return true;
}

// static
void KokuaHiddenUIButton::onUIShown()
{
    if (sInstance)
    {
        sInstance->mPhase = PHASE_IDLE;
        sInstance->mAlpha = 0.f;
        sInstance->setMouseOpaque(false);
        sInstance->setVisible(false);
    }
}

void KokuaHiddenUIButton::draw()
{
    if (mPhase == PHASE_FLASH)
    {
        // The toolbar is still visible and shows the button flashing
        if (mTimer.getElapsedTimeF32() < FLASH_SECONDS)
        {
            return;
        }
        if (gToolBarView)
        {
            gToolBarView->flashCommand(LLCommandId(HIDE_UI_COMMAND), false);
        }
        // Hide the UI between frames, not in the middle of drawing it
        std::function<void()> toggle_ui = mToggleUI;
        if (toggle_ui)
        {
            doOnIdleOneTime(toggle_ui);
        }
        mPhase = PHASE_HIDDEN;
        mAlpha = 1.f;
        mHoverArmed = false;
        mTimer.reset();
    }

    if (mPhase != PHASE_HIDDEN)
    {
        return;
    }

    LLView* button = mButton.get();
    if (!button)
    {
        onUIShown();
        return;
    }

    // Fade towards visible while the mouse is on the spot, towards invisible otherwise.
    // Right after hiding, the mouse is usually still there (it clicked the button), so the
    // button first fades out and only reacts after the mouse has left the spot once.
    S32 mouse_x, mouse_y;
    LLUI::getInstance()->getMousePositionLocal(this, &mouse_x, &mouse_y);
    const bool mouse_inside = pointInView(mouse_x, mouse_y);
    if (!mouse_inside)
    {
        mHoverArmed = true;
    }
    const F32 target = (mHoverArmed && mouse_inside) ? 1.f : 0.f;
    const F32 step = mTimer.getElapsedTimeF32() / FADE_SECONDS;
    mTimer.reset();
    mAlpha = (target > mAlpha) ? llmin(target, mAlpha + step) : llmax(target, mAlpha - step);

    // Only catch clicks while the button can be seen
    setMouseOpaque(mAlpha > 0.f);
    if (mAlpha <= 0.f)
    {
        return;
    }

    // Draw the real button, hidden with its toolbar, over the spot where it was
    LLViewDrawContext context(mAlpha);
    button->draw();
}

bool KokuaHiddenUIButton::handleMouseDown(S32 x, S32 y, MASK mask)
{
    if (mPhase != PHASE_HIDDEN || mAlpha <= 0.f)
    {
        return false;
    }
    std::function<void()> toggle_ui = mToggleUI;
    onUIShown();
    if (toggle_ui)
    {
        toggle_ui();
    }
    return true;
}
