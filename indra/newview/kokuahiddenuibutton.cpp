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

#include "llrootview.h"
#include "lltoolbarview.h"
#include "llviewerwindow.h"

static const std::string HIDE_UI_COMMAND("hide_ui");
static const F32 FLASH_SECONDS = 1.f;       // one flash of the toolbar buttons (0.5 s on, 0.5 s off)
static const F32 FADE_OUT_SECONDS = 0.5f;

KokuaHiddenUIButton* KokuaHiddenUIButton::sInstance = nullptr;

static LLView::Params hidden_ui_button_params()
{
    LLView::Params p;
    p.name("kokua_hidden_ui_button");
    return p;
}

KokuaHiddenUIButton::KokuaHiddenUIButton()
:   LLView(hidden_ui_button_params()),
    mPhase(PHASE_IDLE)
{
    setMouseOpaque(false);
    setVisible(false);
}

// static
bool KokuaHiddenUIButton::startHiding(const std::function<void()>& hide_ui)
{
    if (!gToolBarView || !gViewerWindow)
    {
        return false;
    }
    const LLCommandId command_id(HIDE_UI_COMMAND);
    if (gToolBarView->hasCommand(command_id) == LLToolBarEnums::TOOLBAR_NONE)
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
    sInstance->mButton = button->getHandle();
    sInstance->mHideUI = hide_ui;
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
        if (mHideUI)
        {
            mHideUI();
        }
        mPhase = PHASE_FADE_OUT;
        mTimer.reset();
    }

    if (mPhase == PHASE_FADE_OUT)
    {
        F32 alpha = 1.f - mTimer.getElapsedTimeF32() / FADE_OUT_SECONDS;
        LLView* button = mButton.get();
        if (alpha <= 0.f || !button)
        {
            mPhase = PHASE_IDLE;
            setVisible(false);
            return;
        }
        // Draw the real button, hidden with its toolbar, over the spot where it was
        LLViewDrawContext context(alpha);
        button->draw();
    }
}
