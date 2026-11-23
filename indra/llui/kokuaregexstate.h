/**
 * @file kokuaregexstate.h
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

#ifndef KOKUA_REGEXSTATE_H
#define KOKUA_REGEXSTATE_H

#include "lluicolor.h"
#include <string>

// The fields that take a regular expression (script / notecard search, inventory search, keyword alerts,
// Bulk Rename) show it the same way: red with boost's error in the tooltip when it is invalid, orange when
// boost gave up on it while matching. Each field chooses where the color and the tooltip go.
namespace KokuaRegex
{
    enum EState
    {
        STATE_OK,
        STATE_INVALID,      // boost::regex_error when compiling it
        STATE_TOO_COMPLEX   // std::runtime_error while matching: boost gave up on it
    };

    // KokuaRegexErrorColor, KokuaRegexTooComplexColor, or the field's own normal_color
    LLUIColor stateColor(EState state, const std::string& normal_color);

    // "Invalid regular expression: [ERROR]" (strings.xml, the same for every field), too_complex_text
    // (each field says what was skipped), or nothing
    std::string stateToolTip(EState state, const std::string& error, const std::string& too_complex_text);
}

#endif // KOKUA_REGEXSTATE_H
