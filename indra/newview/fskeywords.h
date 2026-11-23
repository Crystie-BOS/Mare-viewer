/**
 * @file fskeywords.h
 *
 * $LicenseInfo:firstyear=2011&license=fsviewerlgpl$
 * Phoenix Firestorm Viewer Source Code
 * Copyright (C) 2011, The Phoenix Firestorm Project, Inc.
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
 *
 * The Phoenix Firestorm Project, Inc., 1831 Oakwood Drive, Fairmont, Minnesota 56031-3225 USA
 * http://www.firestormviewer.org
 * $/LicenseInfo$
 */

#ifndef FS_KEYWORDS_H
#define FS_KEYWORDS_H

#include "llsingleton.h"
#include <boost/regex.hpp> // <Kokua/> keywords as regular expressions
#include <set>

class LLChat;

class FSKeywords : public LLSingleton<FSKeywords>
{
    LLSINGLETON(FSKeywords);
    virtual ~FSKeywords();

public:
    void updateKeywords();
    bool chatContainsKeyword(const LLChat& chat, bool is_local);
    void static notify(const LLChat& chat); // <FS:PP> FIRE-10178: Keyword Alerts in group IM do not work unless the group is in the foreground

    // <Kokua> keywords as regular expressions (KokuaKeywordRegex)
    enum ECheckResult
    {
        CHECK_OK,
        CHECK_INVALID,      // a keyword is not a valid regular expression
        CHECK_TOO_COMPLEX   // boost gave up on a keyword while checking a message, and it was turned off
    };
    // Checks the keywords as they are being typed; error names the keyword and the problem
    static ECheckResult checkRegexKeywords(const std::string& keywords, std::string& error);
    // Splits at the commas that are not escaped (\,) nor inside [] or {}, so a{2,3} stays whole
    static std::vector<std::string> splitRegexKeywords(const std::string& keywords);
    // </Kokua>

private:
    std::vector<std::string> mWordList;

    // <Kokua> keywords as regular expressions
    struct RegexKeyword
    {
        std::string  mPattern;
        boost::regex mRegex;
    };
    bool                      mUseRegex = false;
    std::vector<RegexKeyword> mRegexList;
    std::set<std::string>     mTooComplex;
    // </Kokua>
};

#endif // FS_KEYWORDS_H
