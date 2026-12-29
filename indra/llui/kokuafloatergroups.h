/**
 * @file kokuafloatergroups.h
 * @author Kentron Katana
 * @brief Floaters joined side by side, moved together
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

#ifndef KOKUA_FLOATERGROUPS_H
#define KOKUA_FLOATERGROUPS_H

#include "llhandle.h"
#include "llrect.h"
#include "indra_constants.h"
#include <functional>
#include <vector>

class LLColor4;
class LLFloater;

// Floaters dragged by the title bar with the group key (Option on Mac, Alt elsewhere) join the floater
// whose corner they come near, as Haiku's Stack & Tile does: side by side they take its top and bottom lines
// (the same height), one above the other they take its left and right lines (the same width).
// A group then moves as a whole when one of its floaters is dragged normally.
// As in Haiku, the key can be pressed before or during the drag: pressing it takes the floater out of its group,
// releasing it (or the mouse) joins the highlighted floater. Only the edges about to be joined are highlighted.
// Behind the setting KokuaFloaterGroups.
class KokuaFloaterGroups
{
public:
    // Called from LLDragHandle
    static void beginDrag(LLFloater* floater, MASK mask);
    static void dragged(LLFloater* floater, S32 delta_x, S32 delta_y, MASK mask);
    static void endDrag(LLFloater* floater);

    // True when the floater moves together with other floaters, so it must not snap to them
    static bool isGrouped(const LLFloater* floater);
    // The other visible floaters of the floater's group, for LLFloaterView::bringToFront(): as in Haiku, bringing
    // a floater of a group to the front brings the whole group, and that floater stays in front of it
    static void otherMembers(const LLFloater* floater, std::vector<LLFloater*>& members);
    // Each group kept on screen as a whole, like LLFloaterView::refresh() does with single floaters
    static void fitOnScreen(const LLRect& screen);
    // Called from LLFloaterView::reshape() when the viewer window or its toolbars change size: LL places each
    // floater on its own, which would pull a group apart, so each group moves as a whole instead. Its largest
    // floater is placed by LL (place() applies LL's positioning to it) and the others keep their place beside it
    static void screenResized(const LLRect& screen, const std::function<void(LLFloater*)>& place);

    // Called when a floater is hidden or closed
    static void removeFloater(const LLFloater* floater);
    // Called when a floater is shown. One hidden with its minimized group and opened again by the user (a toolbar
    // button, a shortcut) brings the whole group back, as restoring the bar does, and stays in front
    static void shown(LLFloater* floater);
    // Called around LLFloaterView::hideAllFloaters() and showHiddenFloaters() (Hide UI, mouselook): the floaters
    // hidden there keep their groups
    static void setHidingAll(bool hiding);

    // Called at the end of LLFloater::setMinimized(). As in Haiku, minimizing a floater of a group minimizes the
    // group: that floater becomes the group's minimized bar and the others are hidden until it is restored.
    // Closing the bar closes only that floater, and the others are shown again
    static void minimized(LLFloater* floater, bool minimize);
    // True for a floater hidden with its minimized group: LLFloater::setMinimized() leaves it alone
    static bool hiddenByMinimize(const LLFloater* floater);
    // Called before Close All: every minimized group is restored, so that all its floaters are closed
    static void restoreMinimizedGroups();

    // Called from LLFloater::handleReshape when the user resized a floater: the floaters of its group on the
    // moved edges follow them, as in Haiku, so the group neither overlaps nor comes apart
    static void resized(LLFloater* floater, const LLRect& old_rect);

    // Called at the end of LLFloater::draw(), in the floater's local coordinates
    static void drawHighlight(const LLFloater* floater);

    // A floater group places one of its floaters: LLFloater::handleReshape() does not fit it on screen on its own
    static bool isPlacing();

private:
    enum ESide { SIDE_NONE, SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM };

    typedef std::vector<LLHandle<LLFloater> > group_t;

    static bool enabled();
    static void placeInGroup(LLFloater* floater, const LLRect& rect);
    static bool canJoin(const LLFloater* floater);
    static group_t* findGroup(const LLFloater* floater);
    static void pruneGroups();
    static void splitGroups();
    static bool touching(const LLFloater* a, const LLFloater* b);
    static ESide touchingSide(const LLRect& other, const LLRect& rect, S32 distance, S32* gap = nullptr);
    static void startGroupDrag(LLFloater* floater);
    static void joinCandidate(LLFloater* floater);
    static void groupLines(LLFloater* other, ESide side, const LLRect& line, std::vector<S32>& lines);
    static bool joinRect(const LLFloater* floater, const LLRect& other, ESide side, S32 distance,
                         const std::vector<S32>& lines, LLRect& target);
    static bool clipJoinRect(const LLFloater* floater, LLFloater* other, ESide side, const LLRect& line, LLRect& target);
    static LLRect groupLine(LLFloater* other, ESide side, group_t& members);
    static void findCandidate(LLFloater* floater);
    static void findSecond(LLFloater* floater, S32 distance);
    static bool overlapsGroupFloaters(const LLFloater* floater, const LLRect& rect, const LLFloater* other);
    static void drawSide(const LLFloater* floater, const LLRect& other, ESide side, S32 thickness, const LLColor4& color);

    struct MinimizedGroup
    {
        LLHandle<LLFloater> mBar;                 // the floater minimized by the user
        LLRect mBarRect;                           // its rect before it was minimized
        group_t mHidden;                           // the other floaters of the group
    };
    // reopened: a hidden floater that was shown again by the user, which comes back with the group
    static void showMinimizedGroup(size_t index, bool rejoin, const LLFloater* reopened = nullptr);
    static std::vector<MinimizedGroup> sMinimized;
    static bool sMinimizing;    // while minimized() hides or shows floaters, so that they do not leave their group
    static bool sHidingAll;     // while all floaters are hidden by LLFloaterView::hideAllFloaters()
    static bool sPlacing;       // while placeInGroup() reshapes a floater

    static std::vector<group_t> sGroups;
    static LLHandle<LLFloater> sDragged;
    static LLHandle<LLFloater> sCandidate;
    static ESide sCandidateSide;
    static LLRect sCandidateRect;
    static group_t sCandidateLine;      // the floaters whose edges form the line to join
    static LLHandle<LLFloater> sSecond;     // in a corner, the floater joined on the crossing side
    static ESide sSecondSide;
    static bool sGroupDrag;
    static bool sAdjusting;     // while resized() reshapes the group, so that it is not called again
};

#endif // KOKUA_FLOATERGROUPS_H
