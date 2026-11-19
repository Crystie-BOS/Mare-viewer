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

#include "llfloater.h"
#include "llrender2dutils.h"
#include "llui.h"
#include "lluicolortable.h"

// Two floaters touch only when their shared edge is at least this long
static const S32 MIN_OVERLAP = 16;
// Distance at which floaters already in a group count as touching
static const S32 GROUP_TOUCH_DISTANCE = 2;

std::vector<KokuaFloaterGroups::group_t> KokuaFloaterGroups::sGroups;
LLHandle<LLFloater> KokuaFloaterGroups::sDragged;
LLHandle<LLFloater> KokuaFloaterGroups::sCandidate;
KokuaFloaterGroups::ESide KokuaFloaterGroups::sCandidateSide = KokuaFloaterGroups::SIDE_NONE;
S32 KokuaFloaterGroups::sCandidateGap = 0;
bool KokuaFloaterGroups::sGroupDrag = false;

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
    for (group_t& group : sGroups)
    {
        group.erase(std::remove_if(group.begin(), group.end(),
                                   [](const LLHandle<LLFloater>& handle)
                                   {
                                       LLFloater* floater = handle.get();
                                       return !floater || !floater->getVisible();
                                   }),
                    group.end());
    }
    sGroups.erase(std::remove_if(sGroups.begin(), sGroups.end(),
                                 [](const group_t& group) { return group.size() < 2; }),
                  sGroups.end());
}

//static
bool KokuaFloaterGroups::isGrouped(const LLFloater* floater)
{
    return enabled() && findGroup(floater) != nullptr;
}

//static
void KokuaFloaterGroups::removeFloater(const LLFloater* floater)
{
    group_t* group = findGroup(floater);
    if (group)
    {
        group->erase(std::remove_if(group->begin(), group->end(),
                                    [floater](const LLHandle<LLFloater>& handle) { return handle.get() == floater; }),
                     group->end());
        pruneGroups();
    }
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
    sGroupDrag = enabled() && (mask & MASK_ALT) && canJoin(floater);
    if (sGroupDrag)
    {
        // Dragging with the group key takes the floater out of its group
        removeFloater(floater);
    }
}

//static
void KokuaFloaterGroups::findCandidate(LLFloater* floater)
{
    static LLUICachedControl<S32> join_distance("KokuaFloaterGroupDistance", 12);

    sCandidate = LLHandle<LLFloater>();
    sCandidateSide = SIDE_NONE;
    S32 best_distance = join_distance + 1;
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
        if (side != SIDE_NONE && llabs(gap) < best_distance)
        {
            sCandidate = other->getHandle();
            sCandidateSide = side;
            sCandidateGap = gap;
            best_distance = llabs(gap);
        }
    }
}

//static
void KokuaFloaterGroups::dragged(LLFloater* floater, S32 delta_x, S32 delta_y)
{
    if (!floater || floater != sDragged.get())
    {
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
        if (other && other != floater && other->getVisible() && !other->isMinimized())
        {
            LLRect rect = other->getRect();
            rect.translate(delta_x, delta_y);
            other->setShape(rect, true);
        }
    }
}

//static
void KokuaFloaterGroups::endDrag(LLFloater* floater)
{
    LLFloater* candidate = sCandidate.get();
    if (sGroupDrag && floater && floater == sDragged.get() && canJoin(candidate) && canJoin(floater))
    {
        // Close the gap, so that the two floaters touch exactly
        LLRect rect = floater->getRect();
        if (sCandidateSide == SIDE_LEFT || sCandidateSide == SIDE_RIGHT)
        {
            rect.translate(sCandidateGap, 0);
        }
        else
        {
            rect.translate(0, sCandidateGap);
        }
        floater->setShape(rect, true);

        group_t* group = findGroup(candidate);
        if (!group)
        {
            sGroups.push_back(group_t(1, candidate->getHandle()));
            group = &sGroups.back();
        }
        group->push_back(floater->getHandle());
    }
    sDragged = LLHandle<LLFloater>();
    sCandidate = LLHandle<LLFloater>();
    sCandidateSide = SIDE_NONE;
    sGroupDrag = false;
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
    LLFloater* candidate = sCandidate.get();
    if (sGroupDrag && dragged && candidate && (floater == dragged || floater == candidate))
    {
        const LLFloater* other = (floater == dragged) ? candidate : dragged;
        static LLUICachedControl<S32> join_distance("KokuaFloaterGroupDistance", 12);
        ESide side = touchingSide(other->getRect(), floater->getRect(), join_distance);
        drawSide(floater, other->getRect(), side, 4, group_color.get());
    }

    // Mark the edges shared with the other floaters of the group
    group_t* group = findGroup(floater);
    if (group)
    {
        LLColor4 color = group_color.get();
        color.mV[VALPHA] *= 0.6f;
        for (const LLHandle<LLFloater>& handle : *group)
        {
            const LLFloater* other = handle.get();
            if (other && other != floater && other->getVisible() && !other->isMinimized())
            {
                ESide side = touchingSide(other->getRect(), floater->getRect(), GROUP_TOUCH_DISTANCE);
                drawSide(floater, other->getRect(), side, 2, color);
            }
        }
    }
}
