/**
 * @file kokuafloatergroups.cpp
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

#include "linden_common.h"

#include "kokuafloatergroups.h"

#include "llapp.h"
#include "llfloater.h"
#include "llfocusmgr.h"
#include "llrender2dutils.h"
#include "llui.h"
#include "v4color.h"
#include "lluicolortable.h"

#include <algorithm>

// Two floaters touch only when their shared edge is at least this long
static const S32 MIN_OVERLAP = 16;

// Unlike LLRect::overlaps(), floaters that only touch do not cover each other
static bool coversArea(const LLRect& a, const LLRect& b)
{
    return llmin(a.mRight, b.mRight) > llmax(a.mLeft, b.mLeft) && llmin(a.mTop, b.mTop) > llmax(a.mBottom, b.mBottom);
}

std::vector<KokuaFloaterGroups::group_t> KokuaFloaterGroups::sGroups;
LLHandle<LLFloater> KokuaFloaterGroups::sDragged;
LLHandle<LLFloater> KokuaFloaterGroups::sCandidate;
KokuaFloaterGroups::ESide KokuaFloaterGroups::sCandidateSide = KokuaFloaterGroups::SIDE_NONE;
LLRect KokuaFloaterGroups::sCandidateRect;
KokuaFloaterGroups::group_t KokuaFloaterGroups::sCandidateLine;
LLHandle<LLFloater> KokuaFloaterGroups::sSecond;
KokuaFloaterGroups::ESide KokuaFloaterGroups::sSecondSide = KokuaFloaterGroups::SIDE_NONE;
bool KokuaFloaterGroups::sGroupDrag = false;
bool KokuaFloaterGroups::sAdjusting = false;
std::vector<KokuaFloaterGroups::MinimizedGroup> KokuaFloaterGroups::sMinimized;
bool KokuaFloaterGroups::sMinimizing = false;
bool KokuaFloaterGroups::sHidingAll = false;
bool KokuaFloaterGroups::sPlacing = false;

//static
bool KokuaFloaterGroups::enabled()
{
    static LLUICachedControl<bool> floater_groups("KokuaFloaterGroups", true);
    return floater_groups;
}

//static
bool KokuaFloaterGroups::canJoin(const LLFloater* floater)
{
    return floater
        && floater->getVisible()
        && !floater->isMinimized()
        && !const_cast<LLFloater*>(floater)->getHost()
        && !floater->isDocked()
        && !floater->isDependent()
        && floater->getParent() == gFloaterView
        && floater->getCanDrag();
}

//static
KokuaFloaterGroups::group_t* KokuaFloaterGroups::findGroup(const LLFloater* floater)
{
    if (!floater)
    {
        return nullptr;
    }
    for (group_t& group : sGroups)
    {
        for (const LLHandle<LLFloater>& handle : group)
        {
            if (handle.get() == floater)
            {
                return &group;
            }
        }
    }
    return nullptr;
}

// Drops closed and hidden floaters, and the groups left with a single floater
//static
void KokuaFloaterGroups::pruneGroups()
{
    if (sHidingAll)
    {
        return;     // hidden with the whole UI, see setHidingAll()
    }
    for (group_t& group : sGroups)
    {
        group.erase(std::remove_if(group.begin(), group.end(),
                                   [](const LLHandle<LLFloater>& handle)
                                   {
                                       // Hidden, or since hosted (an IM docked back into Conversations),
                                       // docked or made dependent: it no longer moves with the group
                                       LLFloater* floater = handle.get();
                                       return !floater || !floater->getVisible() || floater->getHost()
                                           || floater->isDocked() || floater->isDependent()
                                           || floater->getParent() != gFloaterView;
                                   }),
                    group.end());
    }
    splitGroups();
    sGroups.erase(std::remove_if(sGroups.begin(), sGroups.end(),
                                 [](const group_t& group) { return group.size() < 2; }),
                  sGroups.end());
}

// Two floaters of a group are joined when they still touch along an edge
//static
bool KokuaFloaterGroups::touching(const LLFloater* a, const LLFloater* b)
{
    // A minimized floater still holds its place: B minimized between A and C keeps them in one group
    return touchingSide(a->getRestoredRect(), b->getRestoredRect(), 1) != SIDE_NONE;
}

// As Haiku's _SplitGroupIfNecessary: a group is made of the floaters that touch each other, directly or
// through others. After one leaves (closed, hidden, dragged out) or is resized, the parts that no longer
// touch become groups of their own, or single floaters. Minimized floaters keep their place in the group.
//static
void KokuaFloaterGroups::splitGroups()
{
    std::vector<group_t> result;
    for (group_t& group : sGroups)
    {
        // Minimized floaters count with the place they are restored to (see touching())
        group_t pending;
        for (const LLHandle<LLFloater>& handle : group)
        {
            if (handle.get())
            {
                pending.push_back(handle);
            }
        }
        while (!pending.empty())
        {
            // Collect everything connected to the first floater left
            group_t part(1, pending.front());
            pending.erase(pending.begin());
            for (size_t i = 0; i < part.size(); ++i)
            {
                LLFloater* floater = part[i].get();
                for (auto it = pending.begin(); it != pending.end(); )
                {
                    if (touching(floater, it->get()))
                    {
                        part.push_back(*it);
                        it = pending.erase(it);
                    }
                    else
                    {
                        ++it;
                    }
                }
            }
            result.push_back(part);
        }
    }
    sGroups.swap(result);
}

//static
bool KokuaFloaterGroups::isGrouped(const LLFloater* floater)
{
    return enabled() && findGroup(floater) != nullptr;
}

// A user reshape (position stored, dependents moved) without LLFloater::handleReshape() fitting the floater on
// screen on its own, which would pull a member of a group away from the others: fitOnScreen() fits the group
//static
void KokuaFloaterGroups::placeInGroup(LLFloater* floater, const LLRect& rect)
{
    sPlacing = true;
    floater->setShape(rect, true);
    sPlacing = false;
}

//static
bool KokuaFloaterGroups::isPlacing()
{
    return sPlacing;
}

//static
void KokuaFloaterGroups::setHidingAll(bool hiding)
{
    sHidingAll = hiding;
    if (!hiding)
    {
        pruneGroups();  // the floaters closed while the UI was hidden leave their group now
    }
}

//static
void KokuaFloaterGroups::otherMembers(const LLFloater* floater, std::vector<LLFloater*>& members)
{
    members.clear();
    group_t* group = enabled() ? findGroup(floater) : nullptr;
    if (!group)
    {
        return;
    }
    for (const LLHandle<LLFloater>& handle : *group)
    {
        LLFloater* member = handle.get();
        if (member && member != floater && member->getVisible() && !member->getHost())
        {
            members.push_back(member);
        }
    }
}

//static
void KokuaFloaterGroups::removeFloater(const LLFloater* floater)
{
    if (sMinimizing || sHidingAll)
    {
        return;     // hidden or shown with its minimized group (see minimized()) or with the whole UI
    }
    // The bar of a minimized group closed some other way (by a script or a command): bring the others back
    for (size_t i = 0; i < sMinimized.size(); ++i)
    {
        if (sMinimized[i].mBar.get() == floater)
        {
            showMinimizedGroup(i, false);
            break;
        }
    }
    // A floater opened again and then closed while its group is minimized does not come back with the group
    for (MinimizedGroup& minimized_group : sMinimized)
    {
        minimized_group.mHidden.erase(std::remove_if(minimized_group.mHidden.begin(), minimized_group.mHidden.end(),
                                                     [floater](const LLHandle<LLFloater>& handle)
                                                     { return handle.get() == floater; }),
                                      minimized_group.mHidden.end());
    }
    group_t* group = findGroup(floater);
    if (group)
    {
        group->erase(std::remove_if(group->begin(), group->end(),
                                    [floater](const LLHandle<LLFloater>& handle) { return handle.get() == floater; }),
                     group->end());
        pruneGroups();
    }
}

// The edges of the resized floater that moved take along the edges of the group floaters that were on the same
// line: the floater across that edge and the ones beside it sharing the edge. If one of them cannot follow
// (not resizable, or below its minimum size), the resize stops there.
//static
void KokuaFloaterGroups::resized(LLFloater* floater, const LLRect& old_rect)
{
    if (sAdjusting || !enabled() || !floater || floater->isMinimized())
    {
        return;
    }
    const LLRect new_rect = floater->getRect();
    if (new_rect.getWidth() == old_rect.getWidth() && new_rect.getHeight() == old_rect.getHeight())
    {
        return;     // only moved
    }
    group_t* group = findGroup(floater);
    if (!group)
    {
        return;
    }

    std::vector<std::pair<LLFloater*, LLRect> > changes;
    bool blocked = false;
    for (const LLHandle<LLFloater>& handle : *group)
    {
        LLFloater* member = handle.get();
        if (!member || member == floater || !member->getVisible() || member->isMinimized())
        {
            continue;
        }
        const LLRect& rect = member->getRect();
        LLRect target = rect;
        // On the same vertical line: overlapping or touching the old rect from above or below
        const bool vertical_contact = rect.mBottom <= old_rect.mTop + 1 && rect.mTop >= old_rect.mBottom - 1;
        const bool horizontal_contact = rect.mLeft <= old_rect.mRight + 1 && rect.mRight >= old_rect.mLeft - 1;
        auto follow = [](S32& edge, S32 old_edge, S32 new_edge)
        {
            if (old_edge != new_edge && llabs(edge - old_edge) <= 1)
            {
                edge = new_edge;
            }
        };
        if (vertical_contact)
        {
            follow(target.mLeft, old_rect.mLeft, new_rect.mLeft);
            follow(target.mRight, old_rect.mLeft, new_rect.mLeft);
            follow(target.mLeft, old_rect.mRight, new_rect.mRight);
            follow(target.mRight, old_rect.mRight, new_rect.mRight);
        }
        if (horizontal_contact)
        {
            follow(target.mBottom, old_rect.mBottom, new_rect.mBottom);
            follow(target.mTop, old_rect.mBottom, new_rect.mBottom);
            follow(target.mBottom, old_rect.mTop, new_rect.mTop);
            follow(target.mTop, old_rect.mTop, new_rect.mTop);
        }
        if (target == rect)
        {
            continue;
        }
        if (!member->isResizable()
            || target.getWidth() < member->getMinWidth()
            || target.getHeight() < member->getMinHeight())
        {
            blocked = true;
            break;
        }
        changes.push_back(std::make_pair(member, target));
    }

    sAdjusting = true;
    if (blocked)
    {
        // A neighbour cannot follow: the shared edge stays where it was
        floater->setShape(old_rect, true);
    }
    else
    {
        for (auto& change : changes)
        {
            placeInGroup(change.first, change.second);    // a neighbour partly off screen stays there
        }
    }
    sAdjusting = false;
}

// Which side of rect touches other, within distance. gap is how much rect must move along that axis to touch exactly.
//static
KokuaFloaterGroups::ESide KokuaFloaterGroups::touchingSide(const LLRect& other, const LLRect& rect, S32 distance, S32* gap)
{
    const S32 vertical_overlap = llmin(rect.mTop, other.mTop) - llmax(rect.mBottom, other.mBottom);
    const S32 horizontal_overlap = llmin(rect.mRight, other.mRight) - llmax(rect.mLeft, other.mLeft);

    ESide side = SIDE_NONE;
    S32 best_gap = 0;
    S32 best_distance = distance + 1;
    auto check = [&](ESide candidate_side, S32 candidate_gap, S32 overlap)
    {
        if (overlap >= MIN_OVERLAP && llabs(candidate_gap) < best_distance)
        {
            side = candidate_side;
            best_gap = candidate_gap;
            best_distance = llabs(candidate_gap);
        }
    };
    check(SIDE_LEFT, other.mRight - rect.mLeft, vertical_overlap);
    check(SIDE_RIGHT, other.mLeft - rect.mRight, vertical_overlap);
    check(SIDE_TOP, other.mBottom - rect.mTop, horizontal_overlap);
    check(SIDE_BOTTOM, other.mTop - rect.mBottom, horizontal_overlap);

    if (gap)
    {
        *gap = best_gap;
    }
    return side;
}

//static
void KokuaFloaterGroups::beginDrag(LLFloater* floater, MASK mask)
{
    sDragged = floater ? floater->getHandle() : LLHandle<LLFloater>();
    sCandidate = LLHandle<LLFloater>();
    sCandidateSide = SIDE_NONE;
    sCandidateLine.clear();
    sSecond = LLHandle<LLFloater>();
    sSecondSide = SIDE_NONE;
    sGroupDrag = false;
    // A floater of the group may have been resized away from the others since the last drag
    pruneGroups();
    if (enabled() && (mask & MASK_ALT))
    {
        startGroupDrag(floater);
    }
}

// The group key went down: the floater leaves its group and looks for a floater to join.
// Its old neighbour shows as a candidate until the floater moves away from it.
//static
void KokuaFloaterGroups::startGroupDrag(LLFloater* floater)
{
    if (!canJoin(floater))
    {
        return;
    }
    sGroupDrag = true;
    removeFloater(floater);
    findCandidate(floater);
}

// The lines of other's group the floater can align with when it joins other's line by the given side: as in Haiku,
// not only the ends of that line but every edge of the group's floaters that crosses it (the top of A, or the top of
// C, for D joining A over C on their right). Without a group, just the ends of the line.
//static
void KokuaFloaterGroups::groupLines(LLFloater* other, ESide side, const LLRect& line, std::vector<S32>& lines)
{
    const bool horizontal = (side == SIDE_TOP || side == SIDE_BOTTOM);
    lines.clear();
    if (horizontal)
    {
        lines.push_back(line.mLeft);
        lines.push_back(line.mRight);
    }
    else
    {
        lines.push_back(line.mTop);
        lines.push_back(line.mBottom);
    }
    group_t* group = findGroup(other);
    if (!group)
    {
        return;
    }
    for (const LLHandle<LLFloater>& handle : *group)
    {
        const LLFloater* member = handle.get();
        if (!member || !member->getVisible() || member->isMinimized())
        {
            continue;
        }
        const LLRect& rect = member->getRect();
        const S32 first = horizontal ? rect.mLeft : rect.mTop;
        const S32 second = horizontal ? rect.mRight : rect.mBottom;
        for (const S32 value : { first, second })
        {
            const bool inside = horizontal ? (value > line.mLeft && value < line.mRight)
                                           : (value < line.mTop && value > line.mBottom);
            if (inside)
            {
                lines.push_back(value);
            }
        }
    }
}

// The group line nearest to an edge of the floater, within distance
static bool nearest_line(const std::vector<S32>& lines, S32 edge, S32 distance, S32& found)
{
    bool any = false;
    for (const S32 value : lines)
    {
        if (llabs(value - edge) <= distance && (!any || llabs(value - edge) < llabs(found - edge)))
        {
            found = value;
            any = true;
        }
    }
    return any;
}

// Where the floater goes when it joins other by its given side. As in Haiku, one of its crossing edges (top or
// bottom side by side, left or right one above the other) must be near a line of the group (see groupLines()):
// each crossing edge near a line takes it, and an edge near none takes the end of other's line, so the floater
// takes other's lines when it comes near one of its corners. It keeps its own size where it cannot be resized,
// and does not go below its minimum.
//static
bool KokuaFloaterGroups::joinRect(const LLFloater* floater, const LLRect& other, ESide side, S32 distance,
                                  const std::vector<S32>& lines, LLRect& target)
{
    const LLRect& rect = floater->getRect();
    if (side == SIDE_LEFT || side == SIDE_RIGHT)
    {
        S32 top = other.mTop;
        S32 bottom = other.mBottom;
        const bool has_top = nearest_line(lines, rect.mTop, distance, top);
        const bool has_bottom = nearest_line(lines, rect.mBottom, distance, bottom);
        if (!has_top && !has_bottom)
        {
            return false;
        }
        const S32 left = (side == SIDE_LEFT) ? other.mRight : other.mLeft - rect.getWidth();
        if (!floater->isResizable())
        {
            if (has_top)
            {
                target.setLeftTopAndSize(left, top, rect.getWidth(), rect.getHeight());
            }
            else
            {
                target.setOriginAndSize(left, bottom, rect.getWidth(), rect.getHeight());
            }
            return true;
        }
        if (top - bottom < floater->getMinHeight())
        {
            if (has_top && has_bottom)
            {
                return false;
            }
            if (has_top)
            {
                bottom = top - floater->getMinHeight();
            }
            else
            {
                top = bottom + floater->getMinHeight();
            }
        }
        target.set(left, top, left + rect.getWidth(), bottom);
    }
    else if (side == SIDE_TOP || side == SIDE_BOTTOM)
    {
        S32 left = other.mLeft;
        S32 right = other.mRight;
        const bool has_left = nearest_line(lines, rect.mLeft, distance, left);
        const bool has_right = nearest_line(lines, rect.mRight, distance, right);
        if (!has_left && !has_right)
        {
            return false;
        }
        // Below the other floater (SIDE_TOP) or above it (SIDE_BOTTOM)
        const S32 top = (side == SIDE_TOP) ? other.mBottom : other.mTop + rect.getHeight();
        if (!floater->isResizable())
        {
            const S32 x = has_left ? left : right - rect.getWidth();
            target.setLeftTopAndSize(x, top, rect.getWidth(), rect.getHeight());
            return true;
        }
        if (right - left < floater->getMinWidth())
        {
            if (has_left && has_right)
            {
                return false;
            }
            if (has_left)
            {
                right = left + floater->getMinWidth();
            }
            else
            {
                left = right - floater->getMinWidth();
            }
        }
        target.set(left, top, right, top - rect.getHeight());
    }
    else
    {
        return false;
    }
    return true;
}

// The place found by joinRect() along other's whole line may run into floaters of other's group that stand on
// the same side of that line (A and C above D after B, between them, left): the floater then takes only the free
// part from the corner it joins by, up to the next floater. No join if that corner is taken or the free part is
// below its minimum size (or not its own size, if it cannot be resized).
//static
bool KokuaFloaterGroups::clipJoinRect(const LLFloater* floater, LLFloater* other, ESide side, const LLRect& line, LLRect& target)
{
    group_t* group = findGroup(other);
    if (!group)
    {
        return true;
    }
    const bool horizontal = (side == SIDE_TOP || side == SIDE_BOTTOM);
    // The corner it joins by, the one nearer to the dragged floater: joinRect() aligned it with a line there
    const LLRect& dragged = floater->getRect();
    const bool from_start = horizontal ? llabs(target.mLeft - dragged.mLeft) <= llabs(target.mRight - dragged.mRight)
                                       : llabs(target.mTop - dragged.mTop) <= llabs(target.mBottom - dragged.mBottom);
    for (const LLHandle<LLFloater>& handle : *group)
    {
        LLFloater* member = handle.get();
        if (!member || member == floater || !member->getVisible() || member->isMinimized())
        {
            continue;
        }
        const LLRect& rect = member->getRect();
        if (!coversArea(rect, target))
        {
            continue;
        }
        if (horizontal)
        {
            if (from_start)
            {
                if (rect.mLeft <= target.mLeft)
                {
                    return false;
                }
                target.mRight = rect.mLeft;
            }
            else
            {
                if (rect.mRight >= target.mRight)
                {
                    return false;
                }
                target.mLeft = rect.mRight;
            }
        }
        else
        {
            if (from_start)
            {
                if (rect.mTop >= target.mTop)
                {
                    return false;
                }
                target.mBottom = rect.mTop;
            }
            else
            {
                if (rect.mBottom <= target.mBottom)
                {
                    return false;
                }
                target.mTop = rect.mBottom;
            }
        }
    }
    const LLRect& own = floater->getRect();
    if (horizontal)
    {
        return floater->isResizable() ? target.getWidth() >= floater->getMinWidth() : target.getWidth() == own.getWidth();
    }
    return floater->isResizable() ? target.getHeight() >= floater->getMinHeight() : target.getHeight() == own.getHeight();
}

// The line the dragged floater joins on the given side of other: as in Haiku, not just other's edge but the
// edges of the floaters of its group that continue it, in line and touching. Two floaters side by side give
// a line as wide as both to a floater joining them from below. members gets the floaters of that line.
//static
LLRect KokuaFloaterGroups::groupLine(LLFloater* other, ESide side, group_t& members)
{
    LLRect line = other->getRect();
    members.assign(1, other->getHandle());
    group_t* group = findGroup(other);
    if (!group)
    {
        return line;
    }
    const bool horizontal = (side == SIDE_TOP || side == SIDE_BOTTOM);
    bool grown = true;
    while (grown)
    {
        grown = false;
        for (const LLHandle<LLFloater>& handle : *group)
        {
            LLFloater* member = handle.get();
            if (!member || member->isMinimized() || std::find(members.begin(), members.end(), handle) != members.end())
            {
                continue;
            }
            const LLRect& rect = member->getRect();
            bool in_line = false;
            if (horizontal)
            {
                // The dragged floater touches other's bottom edge (SIDE_TOP) or top edge (SIDE_BOTTOM)
                const bool same_edge = (side == SIDE_TOP) ? llabs(rect.mBottom - line.mBottom) <= 1 : llabs(rect.mTop - line.mTop) <= 1;
                in_line = same_edge && (llabs(rect.mLeft - line.mRight) <= 1 || llabs(rect.mRight - line.mLeft) <= 1);
                if (in_line)
                {
                    line.mLeft = llmin(line.mLeft, rect.mLeft);
                    line.mRight = llmax(line.mRight, rect.mRight);
                }
            }
            else
            {
                // The dragged floater touches other's right edge (SIDE_LEFT) or left edge (SIDE_RIGHT)
                const bool same_edge = (side == SIDE_LEFT) ? llabs(rect.mRight - line.mRight) <= 1 : llabs(rect.mLeft - line.mLeft) <= 1;
                in_line = same_edge && (llabs(rect.mBottom - line.mTop) <= 1 || llabs(rect.mTop - line.mBottom) <= 1);
                if (in_line)
                {
                    line.mBottom = llmin(line.mBottom, rect.mBottom);
                    line.mTop = llmax(line.mTop, rect.mTop);
                }
            }
            if (in_line)
            {
                members.push_back(handle);
                grown = true;
            }
        }
    }
    return line;
}

//static
void KokuaFloaterGroups::findCandidate(LLFloater* floater)
{
    static LLUICachedControl<S32> join_distance("KokuaFloaterGroupDistance", 12);

    sCandidate = LLHandle<LLFloater>();
    sCandidateSide = SIDE_NONE;
    sCandidateLine.clear();
    sSecond = LLHandle<LLFloater>();
    sSecondSide = SIDE_NONE;
    S32 best_distance = join_distance + 1;
    group_t best_line_members;
    const LLRect& rect = floater->getRect();
    for (LLView* view : *gFloaterView->getChildList())
    {
        LLFloater* other = dynamic_cast<LLFloater*>(view);
        if (!other || other == floater || !canJoin(other))
        {
            continue;
        }
        S32 gap = 0;
        ESide side = touchingSide(other->getRect(), rect, join_distance, &gap);
        if (side == SIDE_NONE || llabs(gap) >= best_distance)
        {
            continue;
        }
        group_t line_members;
        const LLRect line = groupLine(other, side, line_members);
        std::vector<S32> lines;
        groupLines(other, side, line, lines);
        LLRect target;
        if (joinRect(floater, line, side, join_distance, lines, target) && clipJoinRect(floater, other, side, line, target))
        {
            sCandidate = other->getHandle();
            sCandidateSide = side;
            sCandidateRect = target;
            best_line_members.swap(line_members);
            best_distance = llabs(gap);
        }
    }
    if (!sCandidate.get())
    {
        return;
    }
    // findSecond() may move an edge of the place along the line, so the line is filtered after it:
    // only the floaters of the line the final place still touches
    findSecond(floater, join_distance);
    const bool horizontal = (sCandidateSide == SIDE_TOP || sCandidateSide == SIDE_BOTTOM);
    const LLRect& target = sCandidateRect;
    for (const LLHandle<LLFloater>& handle : best_line_members)
    {
        const LLFloater* member_floater = handle.get();
        if (!member_floater)
        {
            continue;
        }
        const LLRect& member = member_floater->getRect();
        const S32 shared = horizontal ? llmin(member.mRight, target.mRight) - llmax(member.mLeft, target.mLeft)
                                      : llmin(member.mTop, target.mTop) - llmax(member.mBottom, target.mBottom);
        if (shared > 0)
        {
            sCandidateLine.push_back(handle);
        }
    }
}

// As in Haiku, a floater dropped into a corner joins two floaters at once: once the place along the candidate is
// found, the nearest floater touching that place on a crossing side (left or right of a floater joining from
// above or below, and the other way round) gives that edge too, if the floater can be resized to reach it
// without going below its minimum size or over another floater of the groups involved.
//static
void KokuaFloaterGroups::findSecond(LLFloater* floater, S32 distance)
{
    LLFloater* candidate = sCandidate.get();
    const bool horizontal = (sCandidateSide == SIDE_TOP || sCandidateSide == SIDE_BOTTOM);
    S32 best_distance = distance + 1;
    LLRect best_rect;
    for (LLView* view : *gFloaterView->getChildList())
    {
        LLFloater* other = dynamic_cast<LLFloater*>(view);
        if (!other || other == floater || other == candidate || !canJoin(other))
        {
            continue;
        }
        S32 gap = 0;
        const ESide side = touchingSide(other->getRect(), sCandidateRect, distance, &gap);
        const bool crossing = horizontal ? (side == SIDE_LEFT || side == SIDE_RIGHT) : (side == SIDE_TOP || side == SIDE_BOTTOM);
        if (!crossing || llabs(gap) >= best_distance)
        {
            continue;
        }
        // Move only that edge to touch the other floater exactly
        LLRect target = sCandidateRect;
        const LLRect& rect = other->getRect();
        switch (side)
        {
        case SIDE_LEFT:   target.mLeft = rect.mRight;   break;
        case SIDE_RIGHT:  target.mRight = rect.mLeft;   break;
        case SIDE_TOP:    target.mTop = rect.mBottom;   break;
        case SIDE_BOTTOM: target.mBottom = rect.mTop;   break;
        default: break;
        }
        // Only the crossing axis changes, so only that size can fall below the minimum; checking both keeps it simple
        if (target != sCandidateRect)
        {
            if (!floater->isResizable()
                || target.getWidth() < floater->getMinWidth()
                || target.getHeight() < floater->getMinHeight())
            {
                continue;
            }
        }
        if (overlapsGroupFloaters(floater, target, candidate) || overlapsGroupFloaters(floater, target, other))
        {
            continue;
        }
        sSecond = other->getHandle();
        sSecondSide = side;
        best_rect = target;
        best_distance = llabs(gap);
    }
    if (sSecond.get())
    {
        sCandidateRect = best_rect;
    }
}

// Whether rect would cover a floater of the group of other (or other itself, without a group)
//static
bool KokuaFloaterGroups::overlapsGroupFloaters(const LLFloater* floater, const LLRect& rect, const LLFloater* other)
{
    group_t* group = findGroup(other);
    if (!group)
    {
        return other != floater && other->getVisible() && coversArea(other->getRestoredRect(), rect);
    }
    for (const LLHandle<LLFloater>& handle : *group)
    {
        LLFloater* member = handle.get();
        if (member && member != floater && member->getVisible() && coversArea(member->getRestoredRect(), rect))
        {
            return true;
        }
    }
    return false;
}

//static
void KokuaFloaterGroups::dragged(LLFloater* floater, S32 delta_x, S32 delta_y, MASK mask)
{
    if (!floater || floater != sDragged.get())
    {
        return;
    }
    const bool key_down = enabled() && (mask & MASK_ALT);
    if (key_down && !sGroupDrag)
    {
        startGroupDrag(floater);
        return;
    }
    if (!key_down && sGroupDrag)
    {
        // The group key went up during the drag: join now, as Haiku does
        joinCandidate(floater);
        return;
    }
    if (sGroupDrag)
    {
        findCandidate(floater);
        return;
    }
    if (!enabled() || (delta_x == 0 && delta_y == 0))
    {
        return;
    }
    group_t* group = findGroup(floater);
    if (!group)
    {
        return;
    }
    for (const LLHandle<LLFloater>& handle : *group)
    {
        LLFloater* other = handle.get();
        // Minimized floaters move too: restored, they come back in place in the group
        if (other && other != floater && other->getVisible())
        {
            LLRect rect = other->getRect();
            rect.translate(delta_x, delta_y);
            // As in Haiku, the group moves as a whole even when some of its floaters go off screen: only the
            // dragged floater is kept on screen, by LLDragHandle, so its title bar can always bring them back
            placeInGroup(other, rect);
        }
    }
}

// As in Haiku, a group moves as a whole even when some of its floaters go off screen (another floater's title
// bar can bring them back). LLFloaterView::refresh() leaves grouped floaters to this: a group only has to keep
// FLOATER_MIN_VISIBLE_PIXELS on screen, the same as a single floater.
//static
void KokuaFloaterGroups::fitOnScreen(const LLRect& screen)
{
    if (!enabled())
    {
        return;
    }
    for (const group_t& group : sGroups)
    {
        LLRect bounds;
        bool any = false;
        for (const LLHandle<LLFloater>& handle : group)
        {
            LLFloater* member = handle.get();
            if (member && member->getVisible() && !member->getHost())   // minimized ones too, to keep their place
            {
                if (any)
                {
                    bounds.unionWith(member->getRect());
                }
                else
                {
                    bounds = member->getRect();
                    any = true;
                }
            }
        }
        if (!any)
        {
            continue;
        }
        S32 shift_x = 0;
        S32 shift_y = 0;
        if (bounds.mLeft > screen.mRight - FLOATER_MIN_VISIBLE_PIXELS)
        {
            shift_x = screen.mRight - FLOATER_MIN_VISIBLE_PIXELS - bounds.mLeft;
        }
        else if (bounds.mRight < screen.mLeft + FLOATER_MIN_VISIBLE_PIXELS)
        {
            shift_x = screen.mLeft + FLOATER_MIN_VISIBLE_PIXELS - bounds.mRight;
        }
        if (bounds.mBottom > screen.mTop - FLOATER_MIN_VISIBLE_PIXELS)
        {
            // Unlike a single floater, a member may go above the top of the screen, as in Haiku: the dragged
            // floater's title bar is kept on screen by LLDragHandle
            shift_y = screen.mTop - FLOATER_MIN_VISIBLE_PIXELS - bounds.mBottom;
        }
        else if (bounds.mTop < screen.mBottom + FLOATER_MIN_VISIBLE_PIXELS)
        {
            shift_y = screen.mBottom + FLOATER_MIN_VISIBLE_PIXELS - bounds.mTop;
        }
        if (shift_x == 0 && shift_y == 0)
        {
            continue;
        }
        for (const LLHandle<LLFloater>& handle : group)
        {
            LLFloater* member = handle.get();
            if (member && member->getVisible() && !member->getHost())   // minimized ones too, to keep their place
            {
                LLRect rect = member->getRect();
                rect.translate(shift_x, shift_y);
                placeInGroup(member, rect);
            }
        }
    }
}

//static
void KokuaFloaterGroups::screenResized(const LLRect& screen, const std::function<void(LLFloater*)>& place)
{
    if (!enabled())
    {
        return;
    }
    pruneGroups();      // a member may have been hosted or docked since it joined
    for (const group_t& group : sGroups)
    {
        // The largest floater shown places the group, the way LL places a single floater
        LLFloater* reference = nullptr;
        S32 reference_area = 0;
        for (const LLHandle<LLFloater>& handle : group)
        {
            LLFloater* member = handle.get();
            if (member && member->getVisible() && !member->isMinimized() && member->getCanDrag())
            {
                const S32 area = member->getRect().getWidth() * member->getRect().getHeight();
                if (area > reference_area)
                {
                    reference = member;
                    reference_area = area;
                }
            }
        }
        if (!reference)
        {
            continue;
        }
        const LLRect old_rect = reference->getRect();
        place(reference);
        const S32 delta_x = reference->getRect().mLeft - old_rect.mLeft;
        const S32 delta_y = reference->getRect().mBottom - old_rect.mBottom;
        if (delta_x == 0 && delta_y == 0)
        {
            continue;
        }
        for (const LLHandle<LLFloater>& handle : group)
        {
            LLFloater* member = handle.get();
            if (member && member != reference && member->getVisible())   // minimized ones too, to keep their place
            {
                LLRect rect = member->getRect();
                rect.translate(delta_x, delta_y);
                placeInGroup(member, rect);
            }
        }
    }
    // A group bigger than the new screen keeps its size: as when it is dragged, it only has to stay reachable
    fitOnScreen(screen);
}

//static
void KokuaFloaterGroups::restoreMinimizedGroups()
{
    while (!sMinimized.empty())
    {
        const size_t count = sMinimized.size();
        LLFloater* bar = sMinimized.back().mBar.get();
        if (bar && bar->isMinimized())
        {
            bar->setMinimized(false);   // shows the group, see minimized()
        }
        if (sMinimized.size() == count)
        {
            showMinimizedGroup(count - 1, bar != nullptr);
        }
    }
}

//static
bool KokuaFloaterGroups::hiddenByMinimize(const LLFloater* floater)
{
    // Opened again by the user (a toolbar button, a shortcut), it brings its group back: see shown()
    if (!floater || floater->getVisible())
    {
        return false;
    }
    for (const MinimizedGroup& minimized_group : sMinimized)
    {
        for (const LLHandle<LLFloater>& handle : minimized_group.mHidden)
        {
            if (handle.get() == floater)
            {
                return true;
            }
        }
    }
    return false;
}

//static
void KokuaFloaterGroups::minimized(LLFloater* floater, bool minimize)
{
    if (sMinimizing || !floater)
    {
        return;
    }
    if (!minimize)
    {
        for (size_t i = 0; i < sMinimized.size(); ++i)
        {
            if (sMinimized[i].mBar.get() == floater)
            {
                showMinimizedGroup(i, true);
                return;
            }
        }
        return;
    }
    group_t* group = enabled() ? findGroup(floater) : nullptr;
    if (!group)
    {
        return;
    }
    MinimizedGroup minimized_group;
    minimized_group.mBar = floater->getHandle();
    minimized_group.mBarRect = floater->getRestoredRect();
    const group_t members = *group;
    sMinimizing = true;
    for (const LLHandle<LLFloater>& handle : members)
    {
        LLFloater* member = handle.get();
        if (member && member != floater && member->getVisible())
        {
            minimized_group.mHidden.push_back(handle);
            member->setVisible(false);
        }
    }
    sMinimizing = false;
    sMinimized.push_back(minimized_group);
    pruneGroups();      // the hidden floaters leave sGroups while minimized; showMinimizedGroup() joins them again
}

//static
void KokuaFloaterGroups::shown(LLFloater* floater)
{
    if (sMinimizing || sHidingAll || !floater)
    {
        return;     // shown with its minimized group or with the whole UI
    }
    for (size_t i = 0; i < sMinimized.size(); ++i)
    {
        for (const LLHandle<LLFloater>& handle : sMinimized[i].mHidden)
        {
            if (handle.get() == floater)
            {
                // The bar is restored first, so that the group comes back around it as when the bar is restored
                LLFloater* bar = sMinimized[i].mBar.get();
                if (bar && bar->isMinimized())
                {
                    sMinimizing = true;     // only the bar: minimized() would show the group without this floater
                    bar->setMinimized(false);
                    sMinimizing = false;
                }
                showMinimizedGroup(i, true, floater);
                if (gFloaterView)
                {
                    gFloaterView->sendChildToFront(floater);
                }
                return;
            }
        }
    }
}

//static
void KokuaFloaterGroups::showMinimizedGroup(size_t index, bool rejoin, const LLFloater* reopened)
{
    const MinimizedGroup minimized_group = sMinimized[index];
    sMinimized.erase(sMinimized.begin() + index);

    LLFloater* bar = minimized_group.mBar.get();
    S32 delta_x = 0;
    S32 delta_y = 0;
    if (bar)
    {
        // The bar may have been dragged while minimized: the others follow it
        const LLRect bar_rect = bar->getRestoredRect();
        delta_x = bar_rect.mLeft - minimized_group.mBarRect.mLeft;
        delta_y = bar_rect.mBottom - minimized_group.mBarRect.mBottom;
    }
    if (LLFloater::isQuitRequested() || LLApp::isExiting())
    {
        return;     // quitting: the hidden floaters are closed as they are
    }
    group_t group;
    if (bar && rejoin)
    {
        group.push_back(minimized_group.mBar);
    }
    sMinimizing = true;
    for (const LLHandle<LLFloater>& handle : minimized_group.mHidden)
    {
        LLFloater* member = handle.get();
        if (member && !member->isDead() && (!member->getVisible() || member == reopened))
        {
            if (delta_x != 0 || delta_y != 0)
            {
                LLRect rect = member->getRect();
                rect.translate(delta_x, delta_y);
                placeInGroup(member, rect);
            }
            member->setVisible(true);
            group.push_back(handle);
        }
    }
    sMinimizing = false;
    // The others come to the front with the restored floater, which stays in front of them
    if (bar && rejoin && gFloaterView)
    {
        for (const LLHandle<LLFloater>& handle : group)
        {
            if (LLFloater* member = handle.get())
            {
                if (member != bar)
                {
                    gFloaterView->sendChildToFront(member);
                }
            }
        }
        gFloaterView->sendChildToFront(bar);
    }
    if (group.size() >= 2)
    {
        sGroups.push_back(group);
        pruneGroups();  // splits it again if the floaters no longer touch
    }
}

//static
void KokuaFloaterGroups::joinCandidate(LLFloater* floater)
{
    if (sGroupDrag && floater && floater == sDragged.get())
    {
        findCandidate(floater);
        LLFloater* candidate = sCandidate.get();
        if (canJoin(candidate) && canJoin(floater))
        {
            // Take the place found: touching the other floater, aligned with it and with its height or width
            floater->setShape(sCandidateRect, true);

            group_t* group = findGroup(candidate);
            if (!group)
            {
                sGroups.push_back(group_t(1, candidate->getHandle()));
                group = &sGroups.back();
            }
            group->push_back(floater->getHandle());

            // The second floater of a corner, and its group, join too
            LLFloater* second = sSecond.get();
            if (second && canJoin(second))
            {
                group_t* second_group = findGroup(second);
                if (!second_group)
                {
                    group->push_back(second->getHandle());
                }
                else if (second_group != group)
                {
                    // Two groups become one
                    size_t index = group - sGroups.data();
                    const size_t second_index = second_group - sGroups.data();
                    const group_t moved = *second_group;
                    sGroups.erase(sGroups.begin() + second_index);
                    if (second_index < index)
                    {
                        --index;
                    }
                    sGroups[index].insert(sGroups[index].end(), moved.begin(), moved.end());
                }
            }
        }
    }
    sCandidate = LLHandle<LLFloater>();
    sCandidateSide = SIDE_NONE;
    sCandidateLine.clear();
    sSecond = LLHandle<LLFloater>();
    sSecondSide = SIDE_NONE;
    sGroupDrag = false;
}

//static
void KokuaFloaterGroups::endDrag(LLFloater* floater)
{
    joinCandidate(floater);
    sDragged = LLHandle<LLFloater>();
}

//static
void KokuaFloaterGroups::drawSide(const LLFloater* floater, const LLRect& other, ESide side, S32 thickness, const LLColor4& color)
{
    const LLRect& rect = floater->getRect();
    const S32 width = rect.getWidth();
    const S32 height = rect.getHeight();
    // The shared part of the edge, in local coordinates
    const S32 bottom = llmax(rect.mBottom, other.mBottom) - rect.mBottom;
    const S32 top = llmin(rect.mTop, other.mTop) - rect.mBottom;
    const S32 left = llmax(rect.mLeft, other.mLeft) - rect.mLeft;
    const S32 right = llmin(rect.mRight, other.mRight) - rect.mLeft;
    switch (side)
    {
    case SIDE_LEFT:
        gl_rect_2d(0, top, thickness, bottom, color, true);
        break;
    case SIDE_RIGHT:
        gl_rect_2d(width - thickness, top, width, bottom, color, true);
        break;
    case SIDE_TOP:
        gl_rect_2d(left, height, right, height - thickness, color, true);
        break;
    case SIDE_BOTTOM:
        gl_rect_2d(left, thickness, right, 0, color, true);
        break;
    default:
        break;
    }
}

//static
void KokuaFloaterGroups::drawHighlight(const LLFloater* floater)
{
    if (!enabled() || floater->isMinimized())
    {
        return;
    }
    static LLUIColor group_color = LLUIColorTable::instance().getColor("KokuaFloaterGroupColor");

    // While dragging with the group key, show where the floater will join
    LLFloater* dragged = sDragged.get();
    if (sGroupDrag && (!dragged || !gFocusMgr.childHasMouseCapture(dragged)))
    {
        // The drag ended without LLDragHandle::handleMouseUp() (the mouse capture was taken, by a modal dialog):
        // no join, and no highlight left behind
        sGroupDrag = false;
        sCandidate = LLHandle<LLFloater>();
        sCandidateLine.clear();
        sSecond = LLHandle<LLFloater>();
        return;
    }
    LLFloater* candidate = sCandidate.get();
    if (!sGroupDrag || !dragged || !candidate)
    {
        return;
    }
    // As in Haiku, the whole borders are highlighted: the dragged floater's joining side, and the line it
    // will take, made of the edges of the candidate and of the floaters of its group in line with it
    // Each floater it joins shows only the part of its edge the dragged floater will touch
    static const ESide facing[] = { SIDE_NONE, SIDE_RIGHT, SIDE_LEFT, SIDE_BOTTOM, SIDE_TOP };
    if (floater == dragged)
    {
        drawSide(floater, floater->getRect(), sCandidateSide, 4, group_color.get());
        if (sSecond.get())
        {
            drawSide(floater, floater->getRect(), sSecondSide, 4, group_color.get());
        }
    }
    else if (std::find(sCandidateLine.begin(), sCandidateLine.end(), floater->getHandle()) != sCandidateLine.end())
    {
        drawSide(floater, sCandidateRect, facing[sCandidateSide], 4, group_color.get());
    }
    if (floater == sSecond.get())
    {
        drawSide(floater, sCandidateRect, facing[sSecondSide], 4, group_color.get());
    }
}
