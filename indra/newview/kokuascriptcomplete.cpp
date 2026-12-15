/**
 * @file kokuascriptcomplete.cpp
 * @author Kentron Katana
 * @brief Autocomplete for the LSL script editor [Experimental]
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

#include "kokuascriptcomplete.h"

#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llkeywords.h"
#include "llscripteditor.h"
#include "llscrolllistctrl.h"
#include "llscrolllistitem.h"
#include "lltextbox.h"
#include "llviewercontrol.h"

#include <algorithm>
#include <map>
#include <set>

namespace
{
    constexpr char FLOATER_NAME[] = "kokua_script_complete";
    constexpr S32 MIN_WORD_LENGTH = 2;
    constexpr size_t MAX_SUGGESTIONS = 100;
    const std::string INDENT = "    ";

    bool is_word_char(llwchar c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    }

    // A word or a single punctuation character of the script, outside comments and strings
    struct Token
    {
        std::string mText;
        S32         mStart;
        bool        mWord;
    };

    // The tokens of text before end. False when end is inside a comment or a string.
    bool tokenize(const LLWString& text, S32 end, std::vector<Token>& tokens)
    {
        S32 i = 0;
        while (i < end)
        {
            const llwchar c = text[i];
            if (c == '/' && i + 1 < (S32)text.size() && text[i + 1] == '/')
            {
                while (i < (S32)text.size() && text[i] != '\n')
                {
                    if (i >= end) return false;
                    ++i;
                }
                if (i >= end) return false;
                continue;
            }
            if (c == '/' && i + 1 < (S32)text.size() && text[i + 1] == '*')
            {
                i += 2;
                while (i < (S32)text.size() && !(text[i] == '*' && i + 1 < (S32)text.size() && text[i + 1] == '/'))
                {
                    ++i;
                }
                if (i >= end) return false;
                i += 2;
                continue;
            }
            if (c == '"')
            {
                const S32 start = i;
                ++i;
                while (i < (S32)text.size() && text[i] != '"' && text[i] != '\n')
                {
                    if (text[i] == '\\') ++i;
                    ++i;
                }
                if (i >= end) return false;
                ++i;
                tokens.push_back({ "\"\"", start, false });  // a string, as a whole
                continue;
            }
            if (is_word_char(c))
            {
                const S32 start = i;
                while (i < (S32)text.size() && is_word_char(text[i]))
                {
                    ++i;
                }
                tokens.push_back({ wstring_to_utf8str(text.substr(start, i - start)), start, true });
                continue;
            }
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
            {
                tokens.push_back({ std::string(1, (char)c), i, false });
            }
            ++i;
        }
        return true;
    }

    const std::set<std::string>& lsl_types()
    {
        static const std::set<std::string> types = { "integer", "float", "string", "key", "vector", "rotation", "quaternion", "list" };
        return types;
    }

    bool is_type(const std::string& word)
    {
        return lsl_types().count(word) > 0;
    }

    // Leading blanks of the line that holds pos
    std::string line_indent(const LLWString& text, S32 pos)
    {
        S32 start = pos;
        while (start > 0 && text[start - 1] != '\n')
        {
            --start;
        }
        std::string indent;
        for (S32 i = start; i < pos && (text[i] == ' ' || text[i] == '\t'); ++i)
        {
            indent += (char)text[i];
        }
        return indent;
    }

    std::string first_line(const std::string& text)
    {
        return text.substr(0, text.find('\n'));
    }

    // The names of the parameters of a signature: "integer llSay(integer channel, string msg);" gives channel, msg
    std::vector<std::string> parameter_names(const std::string& signature)
    {
        std::vector<std::string> names;
        const std::string line = first_line(signature);
        const size_t open = line.find('(');
        const size_t close = line.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close <= open + 1)
        {
            return names;
        }
        std::string params = line.substr(open + 1, close - open - 1);
        size_t start = 0;
        while (start <= params.size())
        {
            size_t comma = params.find(',', start);
            if (comma == std::string::npos)
            {
                comma = params.size();
            }
            std::string param = params.substr(start, comma - start);
            LLStringUtil::trim(param);
            const size_t space = param.find_last_of(" \t");
            const std::string name = space == std::string::npos ? param : param.substr(space + 1);
            if (!name.empty())
            {
                names.push_back(name);
            }
            start = comma + 1;
        }
        return names;
    }

    // "name(first, second)" with the parameters named after the signature, to be replaced one after the other,
    // or "name()" when there are none
    void call_insert(KokuaScriptCompleter::Suggestion& suggestion, const std::string& name, const std::string& signature)
    {
        const std::vector<std::string> names = parameter_names(signature);
        std::string call = name + "(";
        for (size_t i = 0; i < names.size(); ++i)
        {
            call += (i > 0 ? ", " : "") + names[i];
        }
        call += ")";
        suggestion.mInsert = utf8str_to_wstring(call);
        suggestion.mCursor = -1;
        suggestion.mCallOpen = names.empty() ? -1 : (S32)utf8str_to_wstring(name).size();
    }

    // The parameters between the parentheses that open at tokens[open]
    std::string parameters(const std::vector<Token>& tokens, size_t open)
    {
        std::string params;
        for (size_t i = open + 1; i < tokens.size() && tokens[i].mText != ")"; ++i)
        {
            if (tokens[i].mText == ",")
            {
                params += ", ";
            }
            else
            {
                if (!params.empty() && params.back() != ' ')
                {
                    params += ' ';
                }
                params += tokens[i].mText;
            }
        }
        return params;
    }

    // The blocks open at the end of tokens: a state body, or code (an event, a function, an if...)
    enum EBlock { BLOCK_STATE, BLOCK_CODE };
    std::vector<EBlock> open_blocks(const std::vector<Token>& tokens)
    {
        std::vector<EBlock> blocks;
        std::vector<std::string> header;    // the words since the last ; { or }
        for (const Token& token : tokens)
        {
            if (token.mText == "{")
            {
                const bool state = blocks.empty() && !header.empty() && (header.front() == "default" || header.front() == "state");
                blocks.push_back(state ? BLOCK_STATE : BLOCK_CODE);
                header.clear();
            }
            else if (token.mText == "}")
            {
                if (!blocks.empty())
                {
                    blocks.pop_back();
                }
                header.clear();
            }
            else if (token.mText == ";")
            {
                header.clear();
            }
            else
            {
                header.push_back(token.mText);
            }
        }
        return blocks;
    }

    // The variables, functions and states the script defines, but the word being typed
    void collect_names(const LLWString& text, S32 word_start,
                       std::map<std::string, KokuaScriptCompleter::Suggestion>& variables,
                       std::map<std::string, KokuaScriptCompleter::Suggestion>& functions,
                       std::map<std::string, KokuaScriptCompleter::Suggestion>& states)
    {
        std::vector<Token> tokens;
        tokenize(text, (S32)text.size(), tokens);
        S32 depth = 0;
        for (size_t i = 0; i < tokens.size(); ++i)
        {
            const Token& token = tokens[i];
            if (token.mText == "{") { ++depth; continue; }
            if (token.mText == "}") { depth = llmax(0, depth - 1); continue; }
            if (!token.mWord)
            {
                continue;
            }
            const Token* next = i + 1 < tokens.size() ? &tokens[i + 1] : nullptr;
            const Token* after = i + 2 < tokens.size() ? &tokens[i + 2] : nullptr;
            if (token.mText == "state" && depth == 0 && next && next->mWord && next->mStart != word_start)
            {
                KokuaScriptCompleter::Suggestion& state = states[next->mText];
                state.mLabel = next->mText;
                state.mDetail = "state " + next->mText;
                state.mInsert = utf8str_to_wstring(next->mText);
                continue;
            }
            if (is_type(token.mText) && next && next->mWord && next->mStart != word_start && !is_type(next->mText))
            {
                if (depth == 0 && after && after->mText == "(")
                {
                    const std::string params = parameters(tokens, i + 2);
                    KokuaScriptCompleter::Suggestion& function = functions[next->mText];
                    function.mLabel = next->mText;
                    function.mDetail = token.mText + " " + next->mText + "(" + params + ")";
                    call_insert(function, next->mText, function.mDetail);
                }
                else
                {
                    KokuaScriptCompleter::Suggestion& variable = variables[next->mText];
                    variable.mLabel = next->mText;
                    variable.mDetail = token.mText + " " + next->mText;
                    variable.mInsert = utf8str_to_wstring(next->mText);
                    variable.mKindText = token.mText;
                }
                continue;
            }
            // A function without a return type: a name that opens parentheses at the top of the script
            const bool starts_statement = i == 0 || tokens[i - 1].mText == ";" || tokens[i - 1].mText == "}";
            if (depth == 0 && starts_statement && next && next->mText == "(" && token.mStart != word_start
                && token.mText != "default" && token.mText != "state")
            {
                const std::string params = parameters(tokens, i + 1);
                KokuaScriptCompleter::Suggestion& function = functions[token.mText];
                function.mLabel = token.mText;
                function.mDetail = token.mText + "(" + params + ")";
                call_insert(function, token.mText, function.mDetail);
            }
        }
    }
}

//static
bool KokuaScriptCompleter::suggest(const LLWString& text, S32 pos, const LLKeywords& keywords,
                                   S32& word_start, suggestions_t& suggestions)
{
    suggestions.clear();
    if (pos <= 0 || pos > (S32)text.size())
    {
        return false;
    }
    // The word ends at the cursor
    if (pos < (S32)text.size() && is_word_char(text[pos]))
    {
        return false;
    }
    word_start = pos;
    while (word_start > 0 && is_word_char(text[word_start - 1]))
    {
        --word_start;
    }
    if (pos - word_start < MIN_WORD_LENGTH || (text[word_start] >= '0' && text[word_start] <= '9'))
    {
        return false;
    }
    const std::string word = wstring_to_utf8str(text.substr(word_start, pos - word_start));

    // Where the word is: outside any block, in the body of a state, or in code
    std::vector<Token> tokens;
    if (!tokenize(text, word_start, tokens))
    {
        return false;   // inside a comment or a string
    }
    const std::vector<EBlock> blocks = open_blocks(tokens);
    const std::string previous = tokens.empty() ? std::string() : tokens.back().mText;
    if (previous == "." || is_type(previous) || previous == "jump" || previous == "@")
    {
        return false;   // a member of a vector, a new name, a label
    }

    std::map<std::string, Suggestion> variables, functions, states;
    collect_names(text, word_start, variables, functions, states);

    const std::string word_lower = utf8str_tolower(word);
    auto add = [&](Suggestion suggestion)
    {
        if (suggestion.mLabel.compare(0, word.size(), word) == 0)
        {
            suggestion.mSameCase = true;
        }
        else if (utf8str_tolower(suggestion.mLabel).compare(0, word_lower.size(), word_lower) == 0)
        {
            suggestion.mSameCase = false;
        }
        else
        {
            return;
        }
        if (suggestion.mInsert.empty())
        {
            suggestion.mInsert = utf8str_to_wstring(suggestion.mLabel);
        }
        if (wstring_to_utf8str(suggestion.mInsert) == word)
        {
            return;     // nothing to add
        }
        suggestions.push_back(suggestion);
    };
    auto block = [](const std::string& head, const std::string& indent, Suggestion& suggestion)
    {
        // head
        // {
        //     |
        // }
        const std::string before = head + "\n" + indent + "{\n" + indent + INDENT;
        suggestion.mInsert = utf8str_to_wstring(before + "\n" + indent + "}");
        suggestion.mCursor = (S32)utf8str_to_wstring(before).size();
    };
    const std::string indent = line_indent(text, word_start);
    // After the "=" of a global variable: its value
    bool global_value = false;
    for (auto it = tokens.rbegin(); it != tokens.rend() && it->mText != ";" && it->mText != "{" && it->mText != "}"; ++it)
    {
        if (it->mText == "=")
        {
            global_value = true;
            break;
        }
    }

    if (previous == "state")
    {
        // state <name>;
        Suggestion state;
        state.mLabel = "default";
        state.mDetail = "default";
        state.mKind = KIND_STRUCTURE;
        add(state);
        for (auto& entry : states)
        {
            entry.second.mKind = KIND_USER;
            entry.second.mKindText = "state";
            add(entry.second);
        }
    }
    else if (blocks.empty() && global_value)
    {
        // The value of a global variable: the LSL constants and the other global variables
        for (LLKeywords::keyword_iterator_t it = keywords.begin(); it != keywords.end(); ++it)
        {
            const LLKeywordToken* token = it->second;
            if (token->getType() != LLKeywordToken::TT_CONSTANT)
            {
                continue;
            }
            Suggestion suggestion;
            suggestion.mLabel = wstring_to_utf8str(token->getToken());
            suggestion.mDetail = wstring_to_utf8str(token->getToolTip());
            suggestion.mKind = KIND_CONSTANT;
            suggestion.mKindText = "constant";
            add(suggestion);
        }
        for (auto& entry : variables)
        {
            entry.second.mKind = KIND_USER;
            add(entry.second);
        }
    }
    else if (blocks.empty())
    {
        // Outside any block: the states, global variables and functions
        Suggestion state_default;
        state_default.mLabel = "default";
        state_default.mKindText = "state";
        state_default.mDetail = "default\n{\n}";
        state_default.mKind = KIND_STRUCTURE;
        block("default", indent, state_default);
        add(state_default);

        Suggestion state;
        state.mLabel = "state";
        state.mKindText = "state";
        state.mDetail = "state name\n{\n}";
        state.mKind = KIND_STRUCTURE;
        state.mInsert = utf8str_to_wstring("state ");
        add(state);

        for (const std::string& type : lsl_types())
        {
            Suggestion suggestion;
            suggestion.mLabel = type;
            suggestion.mKindText = "type";
            suggestion.mDetail = type;
            suggestion.mKind = KIND_TYPE;
            suggestion.mInsert = utf8str_to_wstring(type + " ");
            add(suggestion);
        }
    }
    else if (blocks.back() == BLOCK_STATE)
    {
        // In a state: its events, with their parameters and their braces
        for (LLKeywords::keyword_iterator_t it = keywords.begin(); it != keywords.end(); ++it)
        {
            const LLKeywordToken* token = it->second;
            if (token->getType() != LLKeywordToken::TT_EVENT)
            {
                continue;
            }
            Suggestion suggestion;
            suggestion.mLabel = wstring_to_utf8str(token->getToken());
            suggestion.mKindText = "event";
            suggestion.mDetail = wstring_to_utf8str(token->getToolTip());
            suggestion.mKind = KIND_STRUCTURE;
            std::string head = first_line(suggestion.mDetail);
            if (head.find('(') == std::string::npos)
            {
                head = suggestion.mLabel + "()";
            }
            block(head, indent, suggestion);
            add(suggestion);
        }
    }
    else
    {
        // In code: the flow control, the types, the script's names, the LSL functions and constants
        for (LLKeywords::keyword_iterator_t it = keywords.begin(); it != keywords.end(); ++it)
        {
            const LLKeywordToken* token = it->second;
            Suggestion suggestion;
            suggestion.mLabel = wstring_to_utf8str(token->getToken());
            suggestion.mDetail = wstring_to_utf8str(token->getToolTip());
            switch (token->getType())
            {
            case LLKeywordToken::TT_CONTROL:
                if (is_type(suggestion.mLabel) || suggestion.mLabel == "event")
                {
                    continue;   // the types come below; "event" is not LSL
                }
                suggestion.mKind = KIND_STRUCTURE;
                suggestion.mKindText = "control";
                if (suggestion.mLabel == "if" || suggestion.mLabel == "while" || suggestion.mLabel == "for")
                {
                    suggestion.mInsert = utf8str_to_wstring(suggestion.mLabel + " ()");
                    suggestion.mCursor = (S32)suggestion.mInsert.size() - 1;
                }
                else if (suggestion.mLabel == "print")
                {
                    suggestion.mInsert = utf8str_to_wstring("print()");
                    suggestion.mCursor = (S32)suggestion.mInsert.size() - 1;
                }
                else
                {
                    suggestion.mInsert = utf8str_to_wstring(suggestion.mLabel + " ");
                }
                break;
            case LLKeywordToken::TT_FUNCTION:
                suggestion.mKind = KIND_FUNCTION;
                suggestion.mKindText = "function";
                call_insert(suggestion, suggestion.mLabel, suggestion.mDetail);
                break;
            case LLKeywordToken::TT_CONSTANT:
                suggestion.mKind = KIND_CONSTANT;
                suggestion.mKindText = "constant";
                break;
            default:
                continue;
            }
            add(suggestion);
        }
        for (const std::string& type : lsl_types())
        {
            Suggestion suggestion;
            suggestion.mLabel = type;
            suggestion.mKindText = "type";
            suggestion.mDetail = type;
            suggestion.mKind = KIND_TYPE;
            // In code, a type right after "(" is a cast: (string)value
            if (previous == "(")
            {
                suggestion.mKindText = "cast";
                suggestion.mDetail = "(" + type + ")value";
                suggestion.mInsert = utf8str_to_wstring(type + ")");
            }
            else
            {
                suggestion.mInsert = utf8str_to_wstring(type + " ");
            }
            add(suggestion);
        }
        for (auto& entry : variables)
        {
            entry.second.mKind = KIND_USER;
            add(entry.second);
        }
        for (auto& entry : functions)
        {
            entry.second.mKind = KIND_USER;
            entry.second.mKindText = "function";
            add(entry.second);
        }
    }

    std::stable_sort(suggestions.begin(), suggestions.end(), [](const Suggestion& a, const Suggestion& b)
        {
            if (a.mSameCase != b.mSameCase) return a.mSameCase;
            if (a.mKind != b.mKind) return a.mKind < b.mKind;
            return a.mLabel < b.mLabel;
        });
    if (suggestions.size() > MAX_SUGGESTIONS)
    {
        suggestions.resize(MAX_SUGGESTIONS);
    }
    return !suggestions.empty();
}

//static
bool KokuaScriptCompleter::needsSemicolon(const LLWString& text, S32 pos)
{
    if (pos <= 0 || pos > (S32)text.size())
    {
        return false;
    }
    // Only at the end of the line
    for (S32 i = pos; i < (S32)text.size() && text[i] != '\n'; ++i)
    {
        if (text[i] != ' ' && text[i] != '\t' && text[i] != '\r')
        {
            return false;
        }
    }
    std::vector<Token> tokens;
    if (!tokenize(text, pos, tokens) || tokens.empty())
    {
        return false;   // in a comment or a string
    }
    // Something of the statement must be on this line
    S32 line_start = pos;
    while (line_start > 0 && text[line_start - 1] != '\n')
    {
        --line_start;
    }
    if (tokens.back().mStart < line_start)
    {
        return false;   // nothing on the line, or only a comment
    }
    // The whole statement, maybe on several lines: from the last ; { or } that is not inside parentheses
    // (the ones of a for), with nothing left open
    size_t first = tokens.size();
    S32 depth = 0;
    while (first > 0)
    {
        const std::string& t = tokens[first - 1].mText;
        if (t == ")" || t == "]")
        {
            ++depth;
        }
        else if (t == "(" || t == "[")
        {
            if (--depth < 0)
            {
                return false;   // a call or a list still open
            }
        }
        else if (depth == 0 && (t == ";" || t == "{" || t == "}"))
        {
            break;
        }
        --first;
    }
    if (first == tokens.size() || depth != 0)
    {
        return false;
    }

    const std::string head = tokens[first].mText;   // what the statement starts with
    const Token last = tokens.back();
    const bool increment = tokens.size() - first >= 2 && !last.mWord && (last.mText == "+" || last.mText == "-")
                        && tokens[tokens.size() - 2].mText == last.mText && tokens[tokens.size() - 2].mStart + 1 == last.mStart;
    const bool ends_value = last.mWord || last.mText == ")" || last.mText == "]" || last.mText == "\"\"" || last.mText == ">" || increment;
    if (!ends_value)
    {
        return false;   // an operator or a comma: the statement goes on
    }

    const std::vector<Token> statement(tokens.begin() + first, tokens.end());
    tokens.resize(first);
    const std::vector<EBlock> blocks = open_blocks(tokens);
    if (blocks.empty())
    {
        // A global variable: a type, a name and maybe a value; not the head of a function
        return is_type(head) && last.mText != ")";
    }
    if (blocks.back() == BLOCK_STATE)
    {
        return false;   // between events
    }
    // In code: a statement, not only the head of an if, else, for, while or do;
    // "if (x) llSay(0, s)" and "else llOwnerSay(s)" are statements after their head
    size_t i = 0;
    while (i < statement.size())
    {
        const std::string& word = statement[i].mText;
        if (word == "else")
        {
            ++i;
        }
        else if (word == "if" || word == "while" || word == "for")
        {
            // past the parentheses of the condition
            if (i + 1 >= statement.size() || statement[i + 1].mText != "(")
            {
                return false;
            }
            S32 parens = 0;
            for (++i; i < statement.size(); ++i)
            {
                if (statement[i].mText == "(") ++parens;
                else if (statement[i].mText == ")" && --parens == 0) break;
            }
            ++i;
        }
        else
        {
            break;
        }
    }
    return i < statement.size() && statement[i].mText != "do" && statement[i].mText != "@" && statement[i].mText != "default";
}

KokuaFloaterScriptComplete::KokuaFloaterScriptComplete(const LLSD& key)
:   LLFloater(key),
    mList(nullptr),
    mDetail(nullptr),
    mWordStart(0),
    mShownDetail(-1)
{
    setFocusStealsFrontmost(false);
    setBackgroundVisible(false);
    setAutoFocus(false);
}

KokuaFloaterScriptComplete::~KokuaFloaterScriptComplete()
{
    mHostFocusLost.disconnect();
}

bool KokuaFloaterScriptComplete::postBuild()
{
    mList = getChild<LLScrollListCtrl>("suggestions");
    mList->setCommitOnKeyboardMovement(false);
    mList->setCommitCallback(boost::bind(&KokuaFloaterScriptComplete::commitSelected, this));
    mDetail = getChild<LLTextBox>("detail");
    return LLFloater::postBuild();
}

//static
bool KokuaFloaterScriptComplete::enabled()
{
    static LLCachedControl<bool> autocomplete(gSavedSettings, "KokuaScriptAutocomplete", true);
    return autocomplete;
}

//static
void KokuaFloaterScriptComplete::update(LLScriptEditor* editor)
{
    if (!editor || !enabled() || editor->getIsLuauLanguage() || editor->getReadOnly())
    {
        hide(editor);
        return;
    }
    S32 word_start = 0;
    KokuaScriptCompleter::suggestions_t suggestions;
    if (!KokuaScriptCompleter::suggest(editor->getWText(), editor->getCursorPos(), editor->getKeywords(), word_start, suggestions))
    {
        hide(editor);
        return;
    }

    KokuaFloaterScriptComplete* floater = LLFloaterReg::getTypedInstance<KokuaFloaterScriptComplete>(FLOATER_NAME);
    if (!floater)
    {
        return;
    }
    floater->setHost(editor);
    floater->mSuggestions.swap(suggestions);
    floater->mWordStart = word_start;

    // Under the line of the cursor, or above it when there is no room below
    const LLRect cursor_rect = editor->getLocalRectFromDocIndex(editor->getCursorPos());
    S32 x = 0, y = 0;
    if (!editor->localPointToOtherView(cursor_rect.mLeft, cursor_rect.mBottom, &x, &y, gFloaterView))
    {
        return;
    }
    LLRect rect = floater->getRect();
    const S32 width = rect.getWidth();
    const S32 height = rect.getHeight();
    rect.setLeftTopAndSize(x, y, width, height);
    if (rect.mBottom < gFloaterView->getRect().mBottom)
    {
        S32 top_x = 0, top_y = 0;
        editor->localPointToOtherView(cursor_rect.mLeft, cursor_rect.mTop, &top_x, &top_y, gFloaterView);
        rect.setOriginAndSize(top_x, top_y, width, height);
    }
    floater->setRect(rect);

    if (!floater->isShown())
    {
        floater->openFloater(LLSD());
    }
    floater->fill();
    gFloaterView->adjustToFitScreen(floater, false);
}

//static
void KokuaFloaterScriptComplete::hide(const LLScriptEditor* editor)
{
    KokuaFloaterScriptComplete* floater = LLFloaterReg::findTypedInstance<KokuaFloaterScriptComplete>(FLOATER_NAME);
    if (floater && (!editor || floater->getHost() == editor) && floater->isShown())
    {
        floater->closeFloater();
    }
}

//static
bool KokuaFloaterScriptComplete::isActive(const LLScriptEditor* editor)
{
    KokuaFloaterScriptComplete* floater = LLFloaterReg::findTypedInstance<KokuaFloaterScriptComplete>(FLOATER_NAME);
    return floater && editor && floater->isShown() && floater->getHost() == editor;
}

//static
bool KokuaFloaterScriptComplete::handleEditorKey(const LLScriptEditor* editor, KEY key, MASK mask)
{
    if (!isActive(editor))
    {
        return false;
    }
    return LLFloaterReg::findTypedInstance<KokuaFloaterScriptComplete>(FLOATER_NAME)->handleKey(key, mask, true);
}

void KokuaFloaterScriptComplete::fill()
{
    mList->clearRows();
    for (size_t i = 0; i < mSuggestions.size(); ++i)
    {
        const KokuaScriptCompleter::Suggestion& suggestion = mSuggestions[i];
        LLSD element;
        element["value"] = (S32)i;
        element["columns"][0]["column"] = "name";
        element["columns"][0]["value"] = suggestion.mLabel;
        element["columns"][1]["column"] = "kind";
        element["columns"][1]["value"] = suggestion.mKindText;
        mList->addElement(element);
    }
    mList->selectFirstItem();
    mList->scrollToShowSelected();
    mShownDetail = -1;
}

void KokuaFloaterScriptComplete::draw()
{
    if (!getHost())
    {
        closeFloater();
        return;
    }
    // The signature of the selected suggestion
    const S32 selected = mList->getFirstSelectedIndex();
    if (selected != mShownDetail)
    {
        mShownDetail = selected;
        mDetail->setText(selected >= 0 && selected < (S32)mSuggestions.size() ? mSuggestions[selected].mDetail : LLStringUtil::null);
    }
    LLFloater::draw();
}

bool KokuaFloaterScriptComplete::handleKey(KEY key, MASK mask, bool called_from_parent)
{
    if (mask == MASK_NONE)
    {
        switch (key)
        {
        case KEY_UP:
            mList->selectPrevItem();
            mList->scrollToShowSelected();
            return true;
        case KEY_DOWN:
            mList->selectNextItem();
            mList->scrollToShowSelected();
            return true;
        case KEY_PAGE_UP:
        case KEY_PAGE_DOWN:
            return mList->handleKeyHere(key, mask);
        case KEY_RETURN:
        case KEY_TAB:
            return commitSelected();
        case KEY_ESCAPE:
            closeFloater();
            return true;
        default:
            break;
        }
    }
    return false;
}

bool KokuaFloaterScriptComplete::commitSelected()
{
    const S32 selected = mList->getFirstSelectedIndex();
    LLScriptEditor* editor = getHost();
    if (!editor || selected < 0 || selected >= (S32)mSuggestions.size())
    {
        return false;
    }
    const KokuaScriptCompleter::Suggestion suggestion = mSuggestions[selected];
    const S32 word_start = mWordStart;
    closeFloater();
    editor->setFocus(true);
    editor->kokuaApplyCompletion(word_start, suggestion.mInsert, suggestion.mCursor, suggestion.mCallOpen);
    return true;
}

void KokuaFloaterScriptComplete::onClose(bool app_quitting)
{
    setHost(nullptr);
}

void KokuaFloaterScriptComplete::goneFromFront()
{
    closeFloater();
}

LLScriptEditor* KokuaFloaterScriptComplete::getHost() const
{
    return static_cast<LLScriptEditor*>(mHost.get());
}

void KokuaFloaterScriptComplete::setHost(LLScriptEditor* editor)
{
    if (getHost() == editor)
    {
        return;
    }
    mHostFocusLost.disconnect();
    mHost.markDead();
    if (editor)
    {
        mHost = editor->getHandle();
        mHostFocusLost = editor->setFocusLostCallback([this](LLFocusableElement*)
            {
                // A click on the list takes the focus: give it back to the editor
                if (gFocusMgr.childHasKeyboardFocus(this))
                {
                    if (LLScriptEditor* host = getHost())
                    {
                        host->setFocus(true);
                    }
                    return;
                }
                closeFloater();
            });
    }
}
