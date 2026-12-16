/**
 * @file kokuatime.cpp
 * @author Kentron Katana
 * @brief The time zone of the clock: Second Life time, UTC or the computer's time [Experimental]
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

#include "kokuatime.h"

#include "lldate.h"
#include "llviewercontrol.h"

#include <boost/regex.hpp>
#include <ctime>

//static
KokuaTime::EZone KokuaTime::zone()
{
    static LLCachedControl<U32> time_zone(gSavedSettings, "KokuaClockTimeZone", 0);
    return time_zone < ZONE_COUNT ? (EZone)(U32)time_zone : ZONE_SLT;
}

//static
void KokuaTime::nextZone()
{
    gSavedSettings.setU32("KokuaClockTimeZone", (zone() + 1) % ZONE_COUNT);
}

//static
std::string KokuaTime::zoneLabel(S32 utc_seconds)
{
    switch (zone())
    {
    case ZONE_UTC:
        return "UTC";
    case ZONE_LOCAL:
    {
        // The computer's own name for its zone
        const time_t seconds = utc_seconds;
        char name[32] = "";
        if (const struct tm* local = std::localtime(&seconds))
        {
            strftime(name, sizeof(name), "%Z", local);
        }
        return name;
    }
    default:
        return "SLT";   // as LL's clock says it
    }
}

//static
std::string KokuaTime::format(std::string format, S32 utc_seconds)
{
    // Without the timezone tokens, and in the chosen zone
    static const boost::regex timezone_token("\\s*\\[\\s*timezone\\s*,[^\\]]*\\]");
    static const boost::regex slt_param("(datetime\\s*,\\s*)slt(\\s*\\])");
    format = boost::regex_replace(format, timezone_token, "");
    const char* param = zone() == ZONE_UTC ? "utc" : (zone() == ZONE_LOCAL ? "local" : "slt");
    format = boost::regex_replace(format, slt_param, std::string("$1") + param + "$2");

    LLSD substitution;
    substitution["datetime"] = utc_seconds;
    LLStringUtil::format(format, substitution);
    return format;
}

//static
std::string KokuaTime::formatCustom(const std::string& format, S32 utc_seconds)
{
    // The time of the zone, read as if it were UTC
    S32 seconds = utc_seconds;
    switch (zone())
    {
    case ZONE_SLT:
        seconds -= LLStringOps::getPacificTimeOffset();
        break;
    case ZONE_LOCAL:
        seconds -= LLStringOps::getLocalTimeOffset();
        break;
    default:
        break;
    }
    return LLDate((F64)llmax(seconds, 0)).toHTTPDateString(format);
}
