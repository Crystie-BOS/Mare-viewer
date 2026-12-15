/**
 * @file kokuatime.h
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

#ifndef KOKUA_KOKUATIME_H
#define KOKUA_KOKUATIME_H

#include <string>

// The clock of the status bar and the dates of Places > Visited show the time in the zone chosen in
// Preferences > General, or with a click on the clock (KokuaClockTimeZone). Chat logs keep Second Life time.
class KokuaTime
{
public:
    enum EZone
    {
        ZONE_SLT,       // Second Life time, the US Pacific time
        ZONE_UTC,
        ZONE_LOCAL,     // the computer's time
        ZONE_COUNT
    };

    static EZone zone();
    // The next zone, for a click on the clock
    static void nextZone();
    // What follows the time: SLT, UTC, or the computer's zone ("-03", "CET"...)
    static std::string zoneLabel(S32 utc_seconds);

    // An LL date format, whose tokens say "datetime, slt", in the chosen zone; its timezone tokens are left out,
    // zoneLabel() says it
    static std::string format(std::string format, S32 utc_seconds);
    // A strftime() format ("%H:%M:%S") in the chosen zone
    static std::string formatCustom(const std::string& format, S32 utc_seconds);
};

#endif // KOKUA_KOKUATIME_H
