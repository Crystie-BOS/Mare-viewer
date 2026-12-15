/**
 * @file llscripteditor.cpp
 * @author Cinder Roxley
 * @brief Text editor widget used for viewing and editing scripts
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012, Linden Research, Inc.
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
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"
#include "llscripteditor.h"

#include "llsyntaxid.h"
#include "kokuascriptcomplete.h"  // <Kokua/> script autocomplete
#include "lllocalcliprect.h"
#include "llviewercontrol.h"
#include "llworkerthread.h"
#include <algorithm>
#include <utility>

static LLWorkerThread& getSyntaxWorkerThread()
{
    static LLWorkerThread* sThread = new LLWorkerThread("SyntaxParse", true);
    return *sThread;
}

class LLScriptEditorSyntaxWorker final : public LLWorkerClass
{
public:
    struct Request
    {
        LLWString       text;
        S32             text_generation = 0;
        U32             keywords_generation = 0;
        bool            disable_highlight = false;
        LLKeywords*     keywords = nullptr;
    };

    struct Result
    {
        LLWString                   text;
        LLKeywords::segment_ops_t   ops;
        S32                         text_generation = 0;
        U32                         keywords_generation = 0;
        bool                        disable_highlight = false;
        LLKeywords*                 keywords = nullptr;
    };

    LLScriptEditorSyntaxWorker(LLWorkerThread* thread, LLScriptEditor* editor)
    :   LLWorkerClass(thread, "ScriptEditorSyntax"),
        mEditor(editor),
        mHasPending(false),
        mDropResults(false)
    {
    }

    void queueRequest(const Request& request)
    {
        bool should_add = false;
        {
            LLMutexLock lock(&mRequestMutex);
            mPendingRequest = request;
            mHasPending = true;
            should_add = (!haveWork() && !isWorking());
        }
        if (should_add)
        {
            addWork(0);
        }
    }

    void pump()
    {
        checkWork();
        bool should_add = false;
        {
            LLMutexLock lock(&mRequestMutex);
            should_add = (!haveWork() && !isWorking() && mHasPending);
        }
        if (should_add)
        {
            addWork(0);
        }
    }

    void waitForIdle(bool drop_results)
    {
        mDropResults = drop_results;
        {
            LLMutexLock lock(&mRequestMutex);
            mHasPending = false;
        }
        if (mRequestHandle != LLWorkerThread::nullHandle())
        {
            mWorkerThread->waitForResult(mRequestHandle, false);
            checkWork();
        }
        mDropResults = false;
    }

    void shutdown()
    {
        mEditor = nullptr;
        waitForIdle(true);
        scheduleDelete();
    }

private:
    void startWork(S32 param) override
    {
        LLMutexLock lock(&mRequestMutex);
        if (!mHasPending)
        {
            return;
        }
        mActiveRequest = mPendingRequest;
        mHasPending = false;
    }

    bool doWork(S32 param) override
    {
        Request request;
        {
            LLMutexLock lock(&mRequestMutex);
            request = mActiveRequest;
        }

        Result result;
        result.text = request.text;
        result.text_generation = request.text_generation;
        result.keywords_generation = request.keywords_generation;
        result.disable_highlight = request.disable_highlight;
        result.keywords = request.keywords;

        if (request.keywords)
        {
            request.keywords->collectSegmentOps(result.ops, request.text, request.disable_highlight);
        }

        {
            LLMutexLock lock(&mResultMutex);
            mResult = std::move(result);
        }
        return true;
    }

    void endWork(S32 param, bool aborted) override
    {
        if (aborted || mDropResults || !mEditor)
        {
            return;
        }

        Result result;
        {
            LLMutexLock lock(&mResultMutex);
            result = std::move(mResult);
        }

        if (mEditor->getTextGeneration() != result.text_generation)
        {
            return;
        }
        if (mEditor->getKeywordsGeneration() != result.keywords_generation)
        {
            return;
        }
        if (&mEditor->getKeywords() != result.keywords)
        {
            return;
        }

        mEditor->queueSyntaxApply(std::move(result.text),
                                  std::move(result.ops),
                                  result.text_generation,
                                  result.keywords_generation,
                                  result.disable_highlight,
                                  result.keywords);
    }

    LLScriptEditor* mEditor;
    LLMutex mRequestMutex;
    LLMutex mResultMutex;
    Request mPendingRequest;
    Request mActiveRequest;
    Result mResult;
    bool mHasPending;
    bool mDropResults;
};

// <FS:Ansariel> FIRE-23047: Increase width of line number column
//const S32 UI_TEXTEDITOR_LINE_NUMBER_MARGIN = 32;
const S32   UI_TEXTEDITOR_LINE_NUMBER_MARGIN = 40;

static LLDefaultChildRegistry::Register<LLScriptEditor> r("script_editor");

LLScriptEditor::Params::Params()
:   show_line_numbers("show_line_numbers", true),
    default_font_size("default_font_size", false)
{}


LLScriptEditor::LLScriptEditor(const Params& p)
:   LLTextEditor(p)
,   mShowLineNumbers(p.show_line_numbers),
    mUseDefaultFontSize(p.default_font_size),
    mLuauLanguage(false),
    mKeywordsGeneration(0),
    mLastQueuedTextGeneration(-1),
    mLastQueuedKeywordsGeneration(0),
    mLastQueuedDisableHighlight(false),
    mLastQueuedKeywords(nullptr),
    mSyntaxWorker(nullptr),
    mSyntaxApplyState(SyntaxApplyState::Idle),
    mPendingApplyOpIndex(0),
    mPendingApplySegmentIndex(0),
    mPendingApplyTextGeneration(-1),
    mPendingApplyKeywordsGeneration(0),
    mPendingApplyDisableHighlight(false),
    mPendingApplyKeywords(nullptr),
    mKokuaBracketsGeneration(-1)    // <Kokua/>
{
    if (mShowLineNumbers)
    {
        mHPad += UI_TEXTEDITOR_LINE_NUMBER_MARGIN;
        updateRects();
    }
}

LLScriptEditor::~LLScriptEditor()
{
    if (mSyntaxWorker)
    {
        mSyntaxWorker->shutdown();
        getSyntaxWorkerThread().update(0.f);
        mSyntaxWorker = nullptr;
    }
}

bool LLScriptEditor::postBuild()
{
//    gSavedSettings.getControl("LSLFontSizeName")->getCommitSignal()->connect(boost::bind(&LLScriptEditor::onFontSizeChange, this));
    gSavedSettings.getControl("FSScriptingFontSize")->getCommitSignal()->connect(boost::bind(&LLScriptEditor::onFontSizeChange, this));
    gSavedSettings.getControl("FSScriptingFontName")->getCommitSignal()->connect(boost::bind(&LLScriptEditor::onFontSizeChange, this));
    bool result = LLTextEditor::postBuild();
    setFont(getScriptFont());
    return result;
}

void LLScriptEditor::draw()
{
    {
        // pad clipping rectangle so that cursor can draw at full width
        // when at left edge of mVisibleTextRect
        LLRect clip_rect(mVisibleTextRect);
        clip_rect.stretch(1);
        LLLocalClipRect clip(clip_rect);
    }

    LLTextBase::draw();
    drawLineNumbers();

    drawPreeditMarker();

    //RN: the decision was made to always show the orange border for keyboard focus but do not put an insertion caret
    // when in readonly mode
    mBorder->setKeyboardFocusHighlight( hasFocus() );// && !mReadOnly);
}

void LLScriptEditor::drawLineNumbers()
{
    LLGLSUIDefault gls_ui;
    LLRect scrolled_view_rect = getVisibleDocumentRect();
    LLRect content_rect = getVisibleTextRect();
    LLLocalClipRect clip(content_rect);
    S32 first_line = getFirstVisibleLine();
    S32 num_lines = getLineCount();
    if (first_line >= num_lines)
    {
        return;
    }

    S32 cursor_line = mLineInfoList[getLineNumFromDocIndex(mCursorPos)].mLineNum;

    if (mShowLineNumbers)
    {
        S32 left = 0;
        S32 top = getRect().getHeight();
        S32 bottom = 0;

        gl_rect_2d(left, top, UI_TEXTEDITOR_LINE_NUMBER_MARGIN, bottom, mReadOnlyBgColor.get() ); // line number area always read-only
        gl_rect_2d(UI_TEXTEDITOR_LINE_NUMBER_MARGIN, top, UI_TEXTEDITOR_LINE_NUMBER_MARGIN-1, bottom, LLColor4::grey3); // separator

        S32 last_line_num = -1;

        for (S32 cur_line = first_line; cur_line < num_lines; cur_line++)
        {
            line_info& line = mLineInfoList[cur_line];

            if ((line.mRect.mTop - scrolled_view_rect.mBottom) < mVisibleTextRect.mBottom)
            {
                break;
            }

            S32 line_bottom = line.mRect.mBottom - scrolled_view_rect.mBottom + mVisibleTextRect.mBottom;
            // draw the line numbers
            if(line.mLineNum != last_line_num && line.mRect.mTop <= scrolled_view_rect.mTop)
            {
                const LLWString ltext = utf8str_to_wstring(llformat("%d", mLuauLanguage ? line.mLineNum + 1 : line.mLineNum));
                bool is_cur_line = cursor_line == line.mLineNum;
                const U8 style = is_cur_line ? LLFontGL::BOLD : LLFontGL::NORMAL;
                const LLColor4& fg_color = is_cur_line ? mCursorColor : mReadOnlyFgColor;
                getScriptFont()->render(
                                 ltext, // string to draw
                                 0, // begin offset
                                 UI_TEXTEDITOR_LINE_NUMBER_MARGIN - 2, // x
                                 (F32)line_bottom, // y
                                 fg_color,
                                 LLFontGL::RIGHT, // horizontal alignment
                                 LLFontGL::BOTTOM, // vertical alignment
                                 style,
                                 LLFontGL::NO_SHADOW,
                                 S32_MAX, // max chars
                                 UI_TEXTEDITOR_LINE_NUMBER_MARGIN - 2); // max pixels
                last_line_num = line.mLineNum;
            }
        }
    }
}

void LLScriptEditor::initKeywords(bool luau_language)
{
    mKeywordsLua.initialize(LLSyntaxDefCache::getInstance()->getLuaKeywords(), true);
    mKeywordsLSL.initialize(LLSyntaxDefCache::getInstance()->getLSLKeywords(), false);

    mLuauLanguage = luau_language;

}

void LLScriptEditor::loadKeywords()
{
    LL_PROFILE_ZONE_SCOPED;
    ensureSyntaxWorker();
    mSyntaxWorker->waitForIdle(true);
    resetPendingSyntaxApply();
    getKeywords().processTokens();
    ++mKeywordsGeneration;

    LLKeywords::segment_ops_t ops;
    const LLWString& text = getWText();
    const llwchar* base = text.c_str();
    for (const llwchar* cur = base; *cur; ++cur)
    {
        if (*cur == '\n')
        {
            ops.push_back({LLKeywords::SegmentOp::OP_LINE_BREAK, (S32)(cur - base), 0, nullptr});
        }
    }
    applySyntaxSegments(text, ops);
    queueSyntaxParse();
}

void LLScriptEditor::updateSegments()
{
    if (getKeywords().isLoaded() && mParseOnTheFly)
    {
        LL_PROFILE_ZONE_SCOPED;
        ensureSyntaxWorker();
        mSyntaxWorker->pump();
        if (mReflowIndex < S32_MAX)
        {
            queueSyntaxParse();
        }
        processPendingSyntaxApply();
    }

    LLTextBase::updateSegments();
}

void LLScriptEditor::ensureSyntaxWorker()
{
    if (!mSyntaxWorker)
    {
        mSyntaxWorker = new LLScriptEditorSyntaxWorker(&getSyntaxWorkerThread(), this);
    }
}

void LLScriptEditor::queueSyntaxParse()
{
    static LLCachedControl<bool> sDisableSyntaxHighlighting(gSavedSettings, "ScriptEditorDisableSyntaxHighlight", false);
    const bool disable_syntax_highlighting = sDisableSyntaxHighlighting;

    LLKeywords* keywords = &getKeywords();
    const S32 text_generation = getTextGeneration();

    if (mLastQueuedTextGeneration == text_generation
        && mLastQueuedKeywordsGeneration == mKeywordsGeneration
        && mLastQueuedDisableHighlight == disable_syntax_highlighting
        && mLastQueuedKeywords == keywords)
    {
        return;
    }

    mLastQueuedTextGeneration = text_generation;
    mLastQueuedKeywordsGeneration = mKeywordsGeneration;
    mLastQueuedDisableHighlight = disable_syntax_highlighting;
    mLastQueuedKeywords = keywords;

    LLScriptEditorSyntaxWorker::Request request;
    request.text = getWText();
    request.text_generation = text_generation;
    request.keywords_generation = mKeywordsGeneration;
    request.disable_highlight = disable_syntax_highlighting;
    request.keywords = keywords;
    mSyntaxWorker->queueRequest(request);
}

void LLScriptEditor::queueSyntaxApply(LLWString text,
                                      LLKeywords::segment_ops_t ops,
                                      S32 text_generation,
                                      U32 keywords_generation,
                                      bool disable_highlight,
                                      LLKeywords* keywords)
{
    if (text_generation != getTextGeneration()
        || keywords_generation != mKeywordsGeneration
        || keywords != &getKeywords())
    {
        return;
    }

    resetPendingSyntaxApply();

    // Small updates can apply synchronously; larger ones use background slices.
    constexpr size_t kImmediateOpsThreshold = 500;
    if (ops.size() <= kImmediateOpsThreshold)
    {
        applySyntaxSegments(text, ops);
        return;
    }

    mPendingApplyText = std::move(text);
    mPendingApplyOps = std::move(ops);
    mPendingApplyTextGeneration = text_generation;
    mPendingApplyKeywordsGeneration = keywords_generation;
    mPendingApplyDisableHighlight = disable_highlight;
    mPendingApplyKeywords = keywords;
    mPendingApplyOpIndex = 0;
    mPendingApplySegmentIndex = 0;
    mPendingApplySegments.clear();
    mPendingApplySegmentSet.clear();
    mPendingApplyStyle = new LLStyle(LLStyle::Params().font(getScriptFont()).color(mDefaultColor.get()));
    mSyntaxApplyState = SyntaxApplyState::Building;
}

void LLScriptEditor::processPendingSyntaxApply()
{
    if (mSyntaxApplyState == SyntaxApplyState::Idle)
    {
        return;
    }

    static LLCachedControl<bool> sDisableSyntaxHighlighting(gSavedSettings, "ScriptEditorDisableSyntaxHighlight", false);
    if (mPendingApplyTextGeneration != getTextGeneration()
        || mPendingApplyKeywordsGeneration != mKeywordsGeneration
        || mPendingApplyKeywords != &getKeywords()
        || mPendingApplyDisableHighlight != sDisableSyntaxHighlighting)
    {
        resetPendingSyntaxApply();
        return;
    }

    // Slice sizes control UI budget while applying large highlight updates.
    constexpr size_t kOpsPerSlice = 250;
    constexpr size_t kSegmentsPerSlice = 250;

    if (mSyntaxApplyState == SyntaxApplyState::Building)
    {
        if (mPendingApplyStyle.isNull())
        {
            mPendingApplyStyle = new LLStyle(LLStyle::Params().font(getScriptFont()).color(mDefaultColor.get()));
        }
        bool done = getKeywords().applySegmentOpsRange(&mPendingApplySegments,
                                                      mPendingApplyText,
                                                      mPendingApplyOps,
                                                      mPendingApplyOpIndex,
                                                      kOpsPerSlice,
                                                      *this,
                                                      mPendingApplyStyle);
        if (done)
        {
            mSyntaxApplyState = SyntaxApplyState::Inserting;
        }
        return;
    }

    size_t end_index = std::min(mPendingApplySegmentIndex + kSegmentsPerSlice, mPendingApplySegments.size());
    for (; mPendingApplySegmentIndex < end_index; ++mPendingApplySegmentIndex)
    {
        LLTextSegmentPtr segment = mPendingApplySegments[mPendingApplySegmentIndex];
        segment->linkToDocument(this);
        mPendingApplySegmentSet.insert(segment);
    }

    if (mPendingApplySegmentIndex >= mPendingApplySegments.size())
    {
        S32 saved_scroll_index = mScrollIndex;
        segment_set_t old_segments;
        old_segments.swap(mSegments);
        mSegments.swap(mPendingApplySegmentSet);
        mScrollIndex = saved_scroll_index;
        needsReflow(0);
        resetPendingSyntaxApply();
    }
}

void LLScriptEditor::resetPendingSyntaxApply()
{
    mSyntaxApplyState = SyntaxApplyState::Idle;
    mPendingApplyText.clear();
    mPendingApplyOps.clear();
    mPendingApplySegments.clear();
    mPendingApplySegmentSet.clear();
    mPendingApplyOpIndex = 0;
    mPendingApplySegmentIndex = 0;
    mPendingApplyStyle = LLStyleConstSP();
    mPendingApplyTextGeneration = -1;
    mPendingApplyKeywordsGeneration = 0;
    mPendingApplyDisableHighlight = false;
    mPendingApplyKeywords = nullptr;
}

void LLScriptEditor::applySyntaxSegments(const LLWString& text, const LLKeywords::segment_ops_t& ops)
{
    LLStyleConstSP style = new LLStyle(LLStyle::Params().font(getScriptFont()).color(mDefaultColor.get()));

    segment_vec_t segment_list;
    getKeywords().applySegmentOps(&segment_list, text, ops, *this, style);

    clearSegments();
    for (segment_vec_t::iterator list_it = segment_list.begin(); list_it != segment_list.end(); ++list_it)
    {
        insertSegment(*list_it);
    }
}

void LLScriptEditor::clearSegments()
{
    if (!mSegments.empty())
    {
        mSegments.clear();
    }
}

LLKeywords::keyword_iterator_t LLScriptEditor::keywordsBegin()
{
    return getKeywords().begin();
}

LLKeywords::keyword_iterator_t LLScriptEditor::keywordsEnd()
{
    return getKeywords().end();
}

LLKeywords& LLScriptEditor::getKeywords()
{
    return mLuauLanguage ? mKeywordsLua : mKeywordsLSL;
}

// Most of this is shamelessly copied from LLTextBase
void LLScriptEditor::drawSelectionBackground()
{
    // Draw selection even if we don't have keyboard focus for search/replace
    if( hasSelection() && !mLineInfoList.empty())
    {
        std::vector<LLRect> selection_rects = getSelectionRects();

        gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
        const LLColor4& color = mReadOnly ? mReadOnlyFgColor : mFgColor;
        F32 alpha = hasFocus() ? 0.7f : 0.3f;
        alpha *= getDrawContext().mAlpha;
        // We want to shift the color to something readable but distinct
        LLColor4 selection_color((1.f + color.mV[VRED]) * 0.5f,
                                 (1.f + color.mV[VGREEN]) * 0.5f,
                                 (1.f + color.mV[VBLUE]) * 0.5f,
                                 alpha);
        LLRect content_display_rect = getVisibleDocumentRect();

        for (std::vector<LLRect>::iterator rect_it = selection_rects.begin();
             rect_it != selection_rects.end();
             ++rect_it)
        {
            LLRect selection_rect = *rect_it;
            selection_rect.translate(mVisibleTextRect.mLeft - content_display_rect.mLeft, mVisibleTextRect.mBottom - content_display_rect.mBottom);
            gl_rect_2d(selection_rect, selection_color);
        }
    }
    kokuaDrawMatchingBrackets();    // <Kokua/>
}

std::string LLScriptEditor::getScriptFontSize()
{
//    static LLCachedControl<std::string> size_name(gSavedSettings, "LSLFontSizeName", "Monospace");
//    return size_name;
        return gSavedSettings.getString("FSScriptingFontSize");
}

LLFontGL* LLScriptEditor::getScriptFont()
{
    std::string font_size_name = mUseDefaultFontSize ? "Monospace" : getScriptFontSize();
    //return LLFontGL::getFont(LLFontDescriptor("Monospace", font_size_name, 0));
    return LLFontGL::getFont(LLFontDescriptor(gSavedSettings.getString("FSScriptingFontName"), font_size_name, 0));
}

void LLScriptEditor::onFontSizeChange()
{
//    if (!mUseDefaultFontSize)
    {
        setFont(getScriptFont());
        needsReflow();
    }
}

// <Kokua> script autocomplete [Experimental]
bool LLScriptEditor::handleKeyHere(KEY key, MASK mask)
{
    // Up, Down, Tab, Return and Escape go to the list of suggestions while it is shown
    if (KokuaFloaterScriptComplete::handleEditorKey(this, key, mask))
    {
        return true;
    }
    // Tab and Shift+Tab go through the parameters of a completed call
    if (key == KEY_TAB && (mask == MASK_NONE || mask == MASK_SHIFT) && !mKokuaCalls.empty() && !mReadOnly
        && kokuaSelectParameter(mask == MASK_NONE))
    {
        return true;
    }
    if (key == KEY_ESCAPE)
    {
        mKokuaCalls.clear();
    }
    // Return after a statement that has no ";" puts it [Experimental]
    static LLCachedControl<bool> auto_semicolon(gSavedSettings, "KokuaScriptAutoSemicolon", true);
    if (key == KEY_RETURN && mask == MASK_NONE && auto_semicolon && !mReadOnly && !mLuauLanguage && !hasSelection()
        && KokuaScriptCompleter::needsSemicolon(getWText(), mCursorPos))
    {
        LLWString semicolon = utf8str_to_wstring(";");
        insertText(semicolon);
    }
    const bool handled = LLTextEditor::handleKeyHere(key, mask);
    if (handled && KokuaFloaterScriptComplete::isActive(this))
    {
        if (key == KEY_BACKSPACE || key == KEY_DELETE)
        {
            KokuaFloaterScriptComplete::update(this);
        }
        else
        {
            KokuaFloaterScriptComplete::hide(this);  // the cursor moved away
        }
    }
    return handled;
}

bool LLScriptEditor::handleUnicodeCharHere(llwchar uni_char)
{
    const bool handled = LLTextEditor::handleUnicodeCharHere(uni_char);
    if (handled)
    {
        const bool word_char = (uni_char >= 'a' && uni_char <= 'z') || (uni_char >= 'A' && uni_char <= 'Z')
                            || (uni_char >= '0' && uni_char <= '9') || uni_char == '_';
        if (word_char)
        {
            KokuaFloaterScriptComplete::update(this);
        }
        else
        {
            KokuaFloaterScriptComplete::hide(this);
        }
    }
    return handled;
}

bool LLScriptEditor::handleMouseDown(S32 x, S32 y, MASK mask)
{
    KokuaFloaterScriptComplete::hide(this);
    mKokuaCalls.clear();
    return LLTextEditor::handleMouseDown(x, y, mask);
}

void LLScriptEditor::kokuaApplyCompletion(S32 word_start, const LLWString& text, S32 cursor, S32 call_open)
{
    const S32 word_end = mCursorPos;
    if (mReadOnly || word_start < 0 || word_start > word_end)
    {
        return;
    }
    if (word_end > word_start)
    {
        mSelectionStart = word_start;
        mSelectionEnd = word_end;
        mIsSelecting = false;
        deleteSelection(false);
    }
    LLWString insert_text = text;
    insertText(insert_text);
    setCursorPos(word_start + (cursor < 0 ? (S32)text.size() : cursor));
    if (call_open >= 0 && call_open < (S32)text.size())
    {
        // The cursor goes into the parentheses, on the first parameter
        mKokuaCalls.push_back(word_start + call_open);
        setCursorPos(word_start + call_open + 1);
        kokuaSelectParameter(true);
    }
}

bool LLScriptEditor::kokuaSelectParameter(bool forward)
{
    const LLWString& text = getWText();
    const S32 length = (S32)text.size();
    while (!mKokuaCalls.empty())
    {
        const S32 open = mKokuaCalls.back();
        // The parameters of the call, separated by the commas that are not inside other parentheses or strings
        std::vector<std::pair<S32, S32>> parameters;
        S32 close = -1;
        if (open >= 0 && open < length && text[open] == '(')
        {
            S32 depth = 0;
            S32 start = open + 1;
            for (S32 i = open; i < length && close < 0; ++i)
            {
                const llwchar c = text[i];
                if (c == '"')
                {
                    for (++i; i < length && text[i] != '"' && text[i] != '\n'; ++i)
                    {
                        if (text[i] == '\\') ++i;
                    }
                }
                else if (c == '(' || c == '[' || c == '{')
                {
                    ++depth;
                }
                else if (c == ')' || c == ']' || c == '}')
                {
                    if (--depth == 0)
                    {
                        parameters.emplace_back(start, i);
                        close = i;
                    }
                }
                else if (c == ',' && depth == 1)
                {
                    parameters.emplace_back(start, i);
                    start = i + 1;
                }
                else if (c == ';')
                {
                    break;  // the call was not closed
                }
            }
        }
        // The cursor is no longer in this call: go on with the call around it
        if (close < 0 || mCursorPos <= open || mCursorPos > close)
        {
            mKokuaCalls.pop_back();
            continue;
        }
        S32 current = 0;
        for (S32 i = 0; i < (S32)parameters.size(); ++i)
        {
            if (mCursorPos >= parameters[i].first && mCursorPos <= parameters[i].second)
            {
                current = i;
                break;
            }
        }
        const S32 next = current + (forward ? 1 : -1);
        if (next < 0)
        {
            return true;    // already on the first one
        }
        if (next >= (S32)parameters.size())
        {
            // After the last one: out of the call, on to the call around it
            mKokuaCalls.pop_back();
            deselect();
            setCursorPos(close + 1);
            return true;
        }
        S32 start = parameters[next].first;
        S32 end = parameters[next].second;
        while (start < end && (text[start] == ' ' || text[start] == '\t'))
        {
            ++start;
        }
        while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t'))
        {
            --end;
        }
        setCursorPos(end);
        if (end > start)
        {
            mSelectionStart = start;
            mSelectionEnd = end;
            mIsSelecting = false;
        }
        return true;
    }
    return false;
}
// </Kokua>

// <Kokua> the bracket next to the cursor and the one that matches it, like emacs [Experimental]
void LLScriptEditor::kokuaDrawMatchingBrackets()
{
    static LLCachedControl<bool> match_brackets(gSavedSettings, "KokuaScriptMatchBrackets", true);
    if (!match_brackets || !hasFocus() || mLuauLanguage || mLineInfoList.empty())
    {
        return;
    }
    const LLWString& text = getWText();
    const S32 length = (S32)text.size();
    auto is_bracket = [](llwchar c) { return c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}' || c == '<' || c == '>'; };

    // The bracket just before the cursor, or else the one just after it
    S32 pos = -1;
    if (mCursorPos > 0 && mCursorPos <= length && is_bracket(text[mCursorPos - 1]))
    {
        pos = mCursorPos - 1;
    }
    else if (mCursorPos < length && is_bracket(text[mCursorPos]))
    {
        pos = mCursorPos;
    }
    if (pos < 0)
    {
        return;
    }

    // Every bracket of the script with its match, again only when the text changed; comments and strings do not count
    if (mKokuaBracketsGeneration != getTextGeneration())
    {
        mKokuaBracketsGeneration = getTextGeneration();
        mKokuaBrackets.clear();
        std::vector<S32> open;
        for (S32 i = 0; i < length; ++i)
        {
            const llwchar c = text[i];
            if (c == '/' && i + 1 < length && text[i + 1] == '/')
            {
                while (i < length && text[i] != '\n') ++i;
            }
            else if (c == '/' && i + 1 < length && text[i + 1] == '*')
            {
                for (i += 2; i < length && !(text[i] == '*' && i + 1 < length && text[i + 1] == '/'); ++i);
                ++i;
            }
            else if (c == '"')
            {
                for (++i; i < length && text[i] != '"' && text[i] != '\n'; ++i)
                {
                    if (text[i] == '\\') ++i;
                }
            }
            else if (c == '<')
            {
                // A vector or a rotation, <x, y, z> or <x, y, z, s>, and not a comparison or a shift:
                // the "<" comes where a value starts, and its ">" follows on the same level with 2 or 3 commas between
                S32 before = i - 1;
                while (before >= 0 && (text[before] == ' ' || text[before] == '\t' || text[before] == '\n' || text[before] == '\r'))
                {
                    --before;
                }
                bool starts_value = before < 0 || wcschr(L"=(,[{;!+-*/%&|^~?:<>", (wchar_t)text[before]) != nullptr;
                if (!starts_value && before >= 5 && text.compare(before - 5, 6, utf8str_to_wstring("return")) == 0
                    && (before < 6 || !LLStringOps::isAlnum((char)text[before - 6])))
                {
                    starts_value = true;
                }
                if (starts_value && i + 1 < length && text[i + 1] != '<' && text[i + 1] != '=')
                {
                    S32 depth = 0;
                    S32 commas = 0;
                    for (S32 j = i + 1; j < length; ++j)
                    {
                        const llwchar d = text[j];
                        if (d == '"')
                        {
                            for (++j; j < length && text[j] != '"' && text[j] != '\n'; ++j)
                            {
                                if (text[j] == '\\') ++j;
                            }
                        }
                        else if (d == '(' || d == '[') ++depth;
                        else if (d == ')' || d == ']')
                        {
                            if (--depth < 0) break;
                        }
                        else if (d == ';' || d == '{' || d == '}') break;
                        else if (depth == 0 && d == ',') ++commas;
                        else if (depth == 0 && d == '>' && (commas == 2 || commas == 3))
                        {
                            mKokuaBrackets[i] = j;
                            mKokuaBrackets[j] = i;
                            break;
                        }
                    }
                }
            }
            else if (c == '(' || c == '[' || c == '{')
            {
                open.push_back(i);
                mKokuaBrackets[i] = -1;
            }
            else if (c == ')' || c == ']' || c == '}')
            {
                const llwchar opener = c == ')' ? '(' : (c == ']' ? '[' : '{');
                if (!open.empty() && text[open.back()] == opener)
                {
                    mKokuaBrackets[open.back()] = i;
                    mKokuaBrackets[i] = open.back();
                    open.pop_back();
                }
                else
                {
                    mKokuaBrackets[i] = -1;     // closes nothing, or not what is open
                }
            }
        }
    }
    auto found = mKokuaBrackets.find(pos);
    if (found == mKokuaBrackets.end())
    {
        return;     // in a comment or a string
    }

    // A box behind each bracket: the pair, or only this one in red when it has no match
    static LLUIColor match_color = LLUIColorTable::instance().getColor("KokuaScriptBracketMatch", LLColor4(0.55f, 0.8f, 1.f, 0.6f));
    static LLUIColor mismatch_color = LLUIColorTable::instance().getColor("KokuaScriptBracketMismatch", LLColor4(1.f, 0.45f, 0.45f, 0.6f));
    const LLColor4 color = (found->second >= 0 ? match_color.get() : mismatch_color.get()) % getDrawContext().mAlpha;
    gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
    for (S32 bracket : { pos, found->second })
    {
        if (bracket < 0)
        {
            continue;
        }
        LLRect rect = getLocalRectFromDocIndex(bracket);
        const LLRect next = getLocalRectFromDocIndex(bracket + 1);
        rect.mRight = next.mBottom == rect.mBottom && next.mLeft > rect.mLeft
                    ? next.mLeft
                    : rect.mLeft + getScriptFont()->getWidth(text.c_str(), bracket, 1);
        if (rect.overlaps(mVisibleTextRect))
        {
            gl_rect_2d(rect, color);
        }
    }
}
// </Kokua>
