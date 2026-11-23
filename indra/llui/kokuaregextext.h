/**
 * @file kokuaregextext.h
 * @author Kentron Katana
 * @brief Viewer text for boost::wregex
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

#ifndef KOKUA_REGEXTEXT_H
#define KOKUA_REGEXTEXT_H

#include "llmath.h"
#include "llstring.h"
#include <algorithm>
#include <string>
#include <vector>

// boost::wregex works on std::wstring, which holds UTF-16 on Windows (UTF-32 elsewhere), while the viewer
// keeps text as UTF-8 or LLWString. These convert between them.
namespace KokuaRegex
{
    inline void appendWide(std::wstring& wide, llwchar wc)
    {
        if (sizeof(wchar_t) == 2 && wc > 0xFFFF)
        {
            wc -= 0x10000;
            wide.push_back((wchar_t)(0xD800 + (wc >> 10)));
            wide.push_back((wchar_t)(0xDC00 + (wc & 0x3FF)));
        }
        else
        {
            wide.push_back((wchar_t)wc);
        }
    }

    inline std::wstring toWide(const std::string& utf8)
    {
        std::wstring wide;
        for (llwchar wc : utf8str_to_wstring(utf8))
        {
            appendWide(wide, wc);
        }
        return wide;
    }

    inline LLWString fromWide(const std::wstring& wide)
    {
        LLWString text;
        for (size_t i = 0; i < wide.size(); ++i)
        {
            llwchar wc = (llwchar)wide[i];
            if (sizeof(wchar_t) == 2 && wc >= 0xD800 && wc < 0xDC00 && i + 1 < wide.size())
            {
                wc = 0x10000 + ((wc - 0xD800) << 10) + ((llwchar)wide[++i] - 0xDC00);
            }
            text.push_back(wc);
        }
        return text;
    }

    // Characters between two positions of a toWide() string
    inline size_t charCount(std::wstring::const_iterator from, std::wstring::const_iterator to)
    {
        size_t count = 0;
        for (; from != to; ++from)
        {
            if (sizeof(wchar_t) != 2 || *from < 0xDC00 || *from > 0xDFFF)
            {
                ++count;
            }
        }
        return count;
    }
}

// A text converted for boost::wregex that keeps where each of its characters starts in the std::wstring,
// so matches can be turned back into character positions.
struct KokuaRegexText
{
    std::wstring        mWide;
    std::vector<size_t> mOffsets;   // mOffsets[i]: index in mWide of character i; the last one is mWide.size()

    explicit KokuaRegexText(const LLWString& text)
    {
        mWide.reserve(text.size());
        mOffsets.reserve(text.size() + 1);
        for (llwchar wc : text)
        {
            mOffsets.push_back(mWide.size());
            KokuaRegex::appendWide(mWide, wc);
        }
        mOffsets.push_back(mWide.size());
    }

    S32 length() const { return (S32)mOffsets.size() - 1; }

    // Character index of a position in mWide
    S32 charIndex(std::wstring::const_iterator it) const
    {
        size_t pos = it - mWide.cbegin();
        return (S32)(std::lower_bound(mOffsets.begin(), mOffsets.end(), pos) - mOffsets.begin());
    }

    std::wstring::const_iterator at(S32 index) const
    {
        return mWide.cbegin() + mOffsets[llclamp(index, 0, length())];
    }
};

#endif // KOKUA_REGEXTEXT_H
