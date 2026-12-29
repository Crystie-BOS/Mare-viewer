/**
 * @file kokuaregexstate.cpp
 * @author Kentron Katana
 * @brief How a field shows its regular expression: invalid, too complex or fine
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

#include "kokuaregexstate.h"

#include "lltrans.h"
#include "lluicolortable.h"

LLUIColor KokuaRegex::stateColor(EState state, const std::string& normal_color)
{
    switch (state)
    {
    case STATE_INVALID:
        return LLUIColorTable::instance().getColor("KokuaRegexErrorColor");
    case STATE_TOO_COMPLEX:
        return LLUIColorTable::instance().getColor("KokuaRegexTooComplexColor");
    default:
        return LLUIColorTable::instance().getColor(normal_color);
    }
}

std::string KokuaRegex::stateToolTip(EState state, const std::string& error, const std::string& too_complex_text)
{
    switch (state)
    {
    case STATE_INVALID:
    {
        LLStringUtil::format_map_t args;
        args["[ERROR]"] = error;
        return LLTrans::getString("KokuaRegexInvalid", args);
    }
    case STATE_TOO_COMPLEX:
        return too_complex_text;
    default:
        return LLStringUtil::null;
    }
}
