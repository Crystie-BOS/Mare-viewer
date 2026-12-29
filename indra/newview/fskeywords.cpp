/**
 * @file fskeywords.cpp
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

#include "llviewerprecompiledheaders.h"

#include "fscommon.h"
#include "fskeywords.h"
#include "llagent.h"
#include "llchat.h"
#include "llinstantmessage.h"
#include "llmutelist.h"
#include "llui.h"
#include "llviewercontrol.h"

#include <boost/regex.hpp>

FSKeywords::FSKeywords()
{
    gSavedPerAccountSettings.getControl("FSKeywords")->getSignal()->connect(boost::bind(&FSKeywords::updateKeywords, this));
    gSavedPerAccountSettings.getControl("FSKeywordCaseSensitive")->getSignal()->connect(boost::bind(&FSKeywords::updateKeywords, this));
    gSavedPerAccountSettings.getControl("FSKeywordMatchWholeWords")->getSignal()->connect(boost::bind(&FSKeywords::updateKeywords, this));
    gSavedPerAccountSettings.getControl("KokuaKeywordRegex")->getSignal()->connect(boost::bind(&FSKeywords::updateKeywords, this)); // <Kokua/>
    updateKeywords();
}

FSKeywords::~FSKeywords()
{
}

// <Kokua> keywords as regular expressions
namespace
{
    boost::regex kokua_keyword_regex(const std::string& pattern, bool case_sensitive, bool match_whole_words)
    {
        boost::regex::flag_type flags = case_sensitive ? boost::regex::perl : boost::regex::perl | boost::regex::icase;
        return boost::regex(match_whole_words ? "\\b(?:" + pattern + ")\\b" : pattern, flags);
    }
}

// static
std::vector<std::string> FSKeywords::splitRegexKeywords(const std::string& keywords)
{
    std::vector<std::string> patterns;
    std::string pattern;
    bool escaped = false, in_class = false;
    S32 braces = 0;
    for (char c : keywords)
    {
        if (escaped)
        {
            escaped = false;
        }
        else if (c == '\\')
        {
            escaped = true;
        }
        else if (in_class)
        {
            in_class = (c != ']');
        }
        else if (c == '[')
        {
            in_class = true;
        }
        else if (c == '{')
        {
            ++braces;
        }
        else if (c == '}' && braces > 0)
        {
            --braces;
        }
        else if (c == ',' && braces == 0)
        {
            LLStringUtil::trim(pattern);
            if (!pattern.empty())
            {
                patterns.push_back(pattern);
            }
            pattern.clear();
            continue;
        }
        pattern += c;
    }
    LLStringUtil::trim(pattern);
    if (!pattern.empty())
    {
        patterns.push_back(pattern);
    }
    return patterns;
}

// static
KokuaRegex::EState FSKeywords::checkRegexKeywords(const std::string& keywords, std::string& error)
{
    bool case_sensitive = gSavedPerAccountSettings.getBOOL("FSKeywordCaseSensitive");
    bool match_whole_words = gSavedPerAccountSettings.getBOOL("FSKeywordMatchWholeWords");
    KokuaRegex::EState result = KokuaRegex::STATE_OK;
    for (const std::string& pattern : splitRegexKeywords(keywords))
    {
        try
        {
            kokua_keyword_regex(pattern, case_sensitive, match_whole_words);
        }
        catch (const boost::regex_error& e)
        {
            error = pattern + ": " + e.what();
            return KokuaRegex::STATE_INVALID;
        }
        if (result == KokuaRegex::STATE_OK && instanceExists() && getInstance()->mTooComplex.count(pattern))
        {
            error = pattern;
            result = KokuaRegex::STATE_TOO_COMPLEX;
        }
    }
    return result;
}
// </Kokua>

void FSKeywords::updateKeywords()
{
    bool match_whole_words = gSavedPerAccountSettings.getBOOL("FSKeywordMatchWholeWords");
    std::string s = gSavedPerAccountSettings.getString("FSKeywords");

    // <Kokua> keywords as regular expressions: compiled once here, the invalid ones are left out
    mRegexList.clear();
    mTooComplex.clear();
    mUseRegex = gSavedPerAccountSettings.getBOOL("KokuaKeywordRegex");
    if (mUseRegex)
    {
        bool case_sensitive = gSavedPerAccountSettings.getBOOL("FSKeywordCaseSensitive");
        for (const std::string& pattern : splitRegexKeywords(s))
        {
            try
            {
                mRegexList.push_back({ pattern, kokua_keyword_regex(pattern, case_sensitive, match_whole_words) });
            }
            catch (const boost::regex_error& e)
            {
                LL_WARNS("Keywords") << "Keyword '" << pattern << "' is not a valid regular expression: " << e.what() << LL_ENDL;
            }
        }
        return;
    }
    // </Kokua>
    if (!gSavedPerAccountSettings.getBOOL("FSKeywordCaseSensitive"))
    {
        LLStringUtil::toLower(s);
    }
    boost::regex re(",");
    boost::sregex_token_iterator begin(s.begin(), s.end(), re, -1), end;
    mWordList.clear();
    while (begin != end)
    {
        if (match_whole_words)
        {
            mWordList.push_back(boost::regex_replace(std::string(*begin++), boost::regex("[.^$|()\\[\\]{}*+?\\\\]"), "\\\\&", boost::match_default|boost::format_sed));
        }
        else
        {
            mWordList.push_back(*begin++);
        }
    }
}

bool FSKeywords::chatContainsKeyword(const LLChat& chat, bool is_local)
{

    // Don't check if message is from us - unless it's a radar notification
    if (chat.mFromID == gAgentID && chat.mFromName != SYSTEM_FROM)
    {
        return false;
    }

    static LLCachedControl<bool> sFSKeywordOn(gSavedPerAccountSettings, "FSKeywordOn", false);
    static LLCachedControl<bool> sFSKeywordInChat(gSavedPerAccountSettings, "FSKeywordInChat", false);
    static LLCachedControl<bool> sFSKeywordInIM(gSavedPerAccountSettings, "FSKeywordInIM", false);

    if (!sFSKeywordOn ||
        (is_local && !sFSKeywordInChat) ||
        (!is_local && !sFSKeywordInIM))
    {
        return false;
    }

    static LLCachedControl<bool> sFSKeywordSpeakersName(gSavedPerAccountSettings, "FSKeywordSpeakersName", false);

    std::string source;
    if (sFSKeywordSpeakersName)
    {
        source = chat.mFromName + " " + chat.mText;
    }
    else
    {
        source = chat.mText;
    }

    // <Kokua> keywords as regular expressions; one that boost gives up on is turned off until the keywords change
    if (mUseRegex)
    {
        for (const RegexKeyword& keyword : mRegexList)
        {
            if (mTooComplex.count(keyword.mPattern))
            {
                continue;
            }
            try
            {
                if (boost::regex_search(source, keyword.mRegex))
                {
                    return true;
                }
            }
            catch (const std::runtime_error& e)
            {
                LL_WARNS("Keywords") << "Keyword '" << keyword.mPattern << "' is too complex, turned off: " << e.what() << LL_ENDL;
                mTooComplex.insert(keyword.mPattern);
            }
        }
        return false;
    }
    // </Kokua>

    static LLCachedControl<bool> sFSKeywordCaseSensitive(gSavedPerAccountSettings, "FSKeywordCaseSensitive", false);

    if (!sFSKeywordCaseSensitive)
    {
        LLStringUtil::toLower(source);
    }

    static LLCachedControl<bool> sFSKeywordMatchWholeWords(gSavedPerAccountSettings, "FSKeywordMatchWholeWords", false);

    if (sFSKeywordMatchWholeWords)
    {
        for (std::vector<std::string>::iterator it = mWordList.begin(); it != mWordList.end(); ++it)
        {
            if (boost::regex_search(source, boost::regex("\\b" + (*it) + "\\b")))
            {
                return true;
            }
        }
    }
    else
    {
        for (std::vector<std::string>::iterator it = mWordList.begin(); it != mWordList.end(); ++it)
        {
            if (source.find((*it)) != std::string::npos)
            {
                return true;
            }
        }
    }

    return false;
}

// <FS:PP> FIRE-10178: Keyword Alerts in group IM do not work unless the group is in the foreground
void FSKeywords::notify(const LLChat& chat)
{
    if (chat.mFromID != gAgentID || chat.mFromName == SYSTEM_FROM)
    {
        if (!chat.mMuted && !LLMuteList::getInstance()->isMuted(chat.mFromID))
        {
            static LLCachedControl<bool> PlayModeUISndFSKeywordSound(gSavedPerAccountSettings, "PlayModeUISndFSKeywordSound");
            if (PlayModeUISndFSKeywordSound)
            {
                LLUI::getInstance()->mAudioCallback(LLUUID(gSavedPerAccountSettings.getString("UISndFSKeywordSound")));
            }
        }
    }
}
// </FS:PP>
