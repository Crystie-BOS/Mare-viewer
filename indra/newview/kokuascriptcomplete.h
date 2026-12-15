/**
 * @file kokuascriptcomplete.h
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

#ifndef KOKUA_KOKUASCRIPTCOMPLETE_H
#define KOKUA_KOKUASCRIPTCOMPLETE_H

#include "llfloater.h"

#include <vector>

class LLKeywords;
class LLScriptEditor;
class LLScrollListCtrl;
class LLTextBox;

// What fits where the cursor is, while a word is typed in an LSL script:
// first the script structure (default, the events of a state with their parameters, if, for...),
// then the types, then the names the script defines (variables, functions, states),
// then the LSL functions and constants.
class KokuaScriptCompleter
{
public:
    // In this order in the list, after the suggestions that match the case of the typed word
    enum EKind
    {
        KIND_STRUCTURE,
        KIND_TYPE,
        KIND_USER,
        KIND_FUNCTION,
        KIND_CONSTANT
    };

    struct Suggestion
    {
        std::string mLabel;     // the word, in the list
        std::string mKindText;  // what it is, next to the word
        std::string mDetail;    // the signature and its description, under the list
        LLWString   mInsert;    // replaces the typed word
        S32         mCursor = -1;   // where the cursor goes in mInsert, -1 at its end
        S32         mCallOpen = -1; // the "(" of a call whose parameters are written by name, to go through them with Tab
        EKind       mKind = KIND_STRUCTURE;
        bool        mSameCase = true;
    };
    typedef std::vector<Suggestion> suggestions_t;

    // The word typed just before pos, and what can complete it. False when there is nothing to suggest:
    // a word too short, inside a comment or a string, a new name being declared...
    static bool suggest(const LLWString& text, S32 pos, const LLKeywords& keywords,
                        S32& word_start, suggestions_t& suggestions);

    // True when Return at pos ends a statement that has no ";" yet: a line of code that ends a value,
    // a call, an assignment, a return... and not the head of an if, a for, a function or a state
    static bool needsSemicolon(const LLWString& text, S32 pos);
};

// The list of suggestions, under the cursor of the script editor that has the focus
class KokuaFloaterScriptComplete : public LLFloater
{
public:
    KokuaFloaterScriptComplete(const LLSD& key);
    ~KokuaFloaterScriptComplete() override;

    bool postBuild() override;
    void draw() override;
    bool handleKey(KEY key, MASK mask, bool called_from_parent) override;
    void onClose(bool app_quitting) override;
    void goneFromFront() override;

    static bool enabled();
    // Shows what completes the word before the cursor of the editor, or hides the list when nothing does
    static void update(LLScriptEditor* editor);
    static void hide(const LLScriptEditor* editor = nullptr);
    static bool isActive(const LLScriptEditor* editor);
    // Up, Down, Tab, Return and Escape go to the list while it is shown
    static bool handleEditorKey(const LLScriptEditor* editor, KEY key, MASK mask);

private:
    void fill();
    bool commitSelected();
    void setHost(LLScriptEditor* editor);
    LLScriptEditor* getHost() const;

    LLScrollListCtrl*   mList;
    LLTextBox*          mDetail;
    KokuaScriptCompleter::suggestions_t mSuggestions;
    S32                 mWordStart;
    S32                 mShownDetail;
    LLHandle<LLUICtrl>  mHost;
    boost::signals2::connection mHostFocusLost;
};

#endif // KOKUA_KOKUASCRIPTCOMPLETE_H
