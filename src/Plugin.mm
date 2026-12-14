// Comment Wrap - Nextpad++ plugin (macOS port of the Notepad++ plugin by
// Derek, https://sourceforge.net/projects/kered13-notepad-plugins/).
// Wraps comments as you type and continues comments onto new lines, for
// C-style, Python-style, Lua-style and similar comments.
//
// src/core holds the upstream wrapping logic (Wrapper, LanguageCommentStyle
// and the commands of upstream CommentWrap.cpp). This file replaces the
// Windows shell: the same menu, the same "Comment Wrap.ini" settings and the
// same notification handling, routed through NppData._sendMessage, with
// NSAlert in place of MessageBox.
#import <Cocoa/Cocoa.h>
#include <string>
#include <vector>
#include "NppPluginInterfaceMac.h"
#include "Scintilla.h"
#include "core/CommentWrapCore.h"
#include "core/IniSettings.h"

// ---------------------------------------------------------------------------
static const char PLUGIN_NAME[] = "Comment Wrap";
static const char INI_SECTION[] = "Settings";
static struct NppData g_npp;

static bool g_continueComments = false;   // ContinueComments
static bool g_autoWrap = false;           // EnableAutoWrap
static int  g_wrapAtColumn = 0;           // WrapAtColumn (0 = vertical edge)
static std::string g_iniPath;
static bool g_ready = false;
static bool g_styleEventsRequested = false;
static AutoTrigger g_trigger;

// ---------------------------------------------------------------- editor
static intptr_t npp(uint32_t msg, uintptr_t w = 0, intptr_t l = 0) {
    return g_npp._sendMessage(g_npp._nppHandle, msg, w, l);
}

static NppHandle currentScintillaHandle(void) {
    int which = -1;
    npp(NPPM_GETCURRENTSCINTILLA, 0, (intptr_t)&which);
    if (which < 0) return 0;
    return which == 0 ? g_npp._scintillaMainHandle : g_npp._scintillaSecondHandle;
}

// The Scintilla interface of the core, over the host's message function.
class MacScintilla : public Scintilla {
public:
    explicit MacScintilla(NppHandle h) : h_(h) {}

    std::string getTextRange(Position start, Position end) const override {
        if (end <= start) return std::string();
        std::string text((size_t)(end - start) + 1, '\0');
        Sci_TextRangeFull range{{start, end}, text.data()};
        send(SCI_GETTEXTRANGEFULL, 0, (intptr_t)&range);
        text.resize((size_t)(end - start));
        return text;
    }
    void deleteRange(Position start, Position length) override {
        send(SCI_DELETERANGE, (uintptr_t)start, length);
    }
    std::vector<StyledChar> getStyledText(Position start, Position end) const override {
        std::vector<StyledChar> cells;
        if (end <= start) return cells;
        // Character/style byte pairs, plus a two-byte terminator.
        cells.resize((size_t)(end - start) + 1);
        Sci_TextRangeFull range{{start, end}, reinterpret_cast<char *>(cells.data())};
        send(SCI_GETSTYLEDTEXTFULL, 0, (intptr_t)&range);
        cells.pop_back();
        return cells;
    }
    char getCharAt(Position position) const override {
        return (char)send(SCI_GETCHARAT, (uintptr_t)position);
    }
    void newLine() override { send(SCI_NEWLINE); }

    Position getTextLength() const override { return send(SCI_GETTEXTLENGTH); }
    LineNumber getLineCount() const override { return send(SCI_GETLINECOUNT); }
    void setCurrentPos(Position position) override { send(SCI_SETCURRENTPOS, (uintptr_t)position); }
    Position getCurrentPos() const override { return send(SCI_GETCURRENTPOS); }
    void setAnchor(Position anchor) override { send(SCI_SETANCHOR, (uintptr_t)anchor); }
    Position getAnchor() const override { return send(SCI_GETANCHOR); }
    Position getSelectionStart() const override { return send(SCI_GETSELECTIONSTART); }
    Position getSelectionEnd() const override { return send(SCI_GETSELECTIONEND); }
    LineNumber lineFromPosition(Position position) const override {
        return send(SCI_LINEFROMPOSITION, (uintptr_t)position);
    }
    Position positionFromLine(LineNumber lineNumber) const override {
        return send(SCI_POSITIONFROMLINE, (uintptr_t)lineNumber);
    }
    Position getLineEndPosition(LineNumber lineNumber) const override {
        return send(SCI_GETLINEENDPOSITION, (uintptr_t)lineNumber);
    }
    Position findColumn(LineNumber lineNumber, Column column) const override {
        return send(SCI_FINDCOLUMN, (uintptr_t)lineNumber, column);
    }
    EolMode getEolMode() const override { return (EolMode)send(SCI_GETEOLMODE); }
    Position getLineIndentPosition(LineNumber lineNumber) const override {
        return send(SCI_GETLINEINDENTPOSITION, (uintptr_t)lineNumber);
    }
    Lexer getLexer() const override { return send(SCI_GETLEXER); }

    intptr_t edgeColumn() const { return send(SCI_GETEDGECOLUMN); }

    // Brings the lexer's styles up to date for the given lines, so the
    // comment test does not read styles from before the latest edit.
    void ensureStyled(LineNumber first, LineNumber last) const {
        const LineNumber count = getLineCount();
        if (count <= 0) return;
        if (first < 0) first = 0;
        if (last >= count) last = count - 1;
        if (last < first) return;
        send(SCI_COLOURISE, (uintptr_t)positionFromLine(first), getLineEndPosition(last));
    }

protected:
    void beginUndoAction() override { send(SCI_BEGINUNDOACTION); }
    void endUndoAction() override { send(SCI_ENDUNDOACTION); }
    Position doInsertText(Position position, std::string_view text) override {
        if (!text.empty()) {
            // SCI_INSERTTEXT needs a null-terminated string.
            const std::string copy(text);
            send(SCI_INSERTTEXT, (uintptr_t)position, (intptr_t)copy.c_str());
        }
        return position + (Position)text.size();
    }

private:
    intptr_t send(uint32_t msg, uintptr_t w = 0, intptr_t l = 0) const {
        return g_npp._sendMessage(h_, msg, w, l);
    }
    NppHandle h_;
};

static Column wrapColumnFor(const MacScintilla &s) {
    return resolveWrapColumn(g_wrapAtColumn, s.edgeColumn());
}

// ---------------------------------------------------------------- settings
static void loadSettings(void) {
    char dir[1024] = {0};   // the host copies up to 1024 bytes
    npp(NPPM_GETPLUGINSCONFIGDIR, sizeof(dir), (intptr_t)dir);
    if (!dir[0]) return;
    g_iniPath = std::string(dir) + "/" + PLUGIN_NAME + ".ini";
    g_continueComments = ini::readInt(g_iniPath, INI_SECTION, "ContinueComments", 0) != 0;
    g_autoWrap = ini::readInt(g_iniPath, INI_SECTION, "EnableAutoWrap", 0) != 0;
    g_wrapAtColumn = ini::readInt(g_iniPath, INI_SECTION, "WrapAtColumn", 0);
}

// Like upstream, WrapAtColumn is never overwritten: the user edits it by hand,
// possibly in the editor. It is only added when missing, so there is a line
// to edit.
static void saveSettings(void) {
    if (g_iniPath.empty()) return;
    ini::writeInt(g_iniPath, INI_SECTION, "ContinueComments", g_continueComments ? 1 : 0);
    ini::writeInt(g_iniPath, INI_SECTION, "EnableAutoWrap", g_autoWrap ? 1 : 0);
    if (!ini::hasKey(g_iniPath, INI_SECTION, "WrapAtColumn"))
        ini::writeInt(g_iniPath, INI_SECTION, "WrapAtColumn", g_wrapAtColumn);
}

// Wrapping as you type waits for the lexer's restyle (SC_MOD_CHANGESTYLE),
// which the host forwards only on request. Asked once, and only when
// automatic wrapping is on, since the event fires on every restyle.
static void requestStyleEvents(void) {
    if (g_styleEventsRequested || !g_ready) return;
    g_styleEventsRequested = true;
    const bool delivered = npp(NPPM_ADDSCNMODIFIEDFLAGS, 0, SC_MOD_CHANGESTYLE) != 0;
    g_trigger.setStyleEventsDelivered(delivered);
}

// ---------------------------------------------------------------- commands
static void cmdWrapSelection(void);
static void cmdToggleAutoWrap(void);
static void cmdInsertCommentLine(void);
static void cmdToggleContinueComments(void);
static void cmdShowWrapColumnMessage(void);

enum { kItemWrap, kItemAutoWrap, kItemInsertLine, kItemContinue, kItemWrapColumn, kItemCount };

static struct FuncItem g_funcs[kItemCount] = {
    { "Wrap Current or Selected Lines",         cmdWrapSelection,          0, false, nullptr },
    { "Automatically Wrap Comments",            cmdToggleAutoWrap,         0, false, nullptr },
    { "Insert New Comment Line",                cmdInsertCommentLine,      0, false, nullptr },
    { "Automatically Insert New Comment Lines", cmdToggleContinueComments, 0, false, nullptr },
    { "",                                       cmdShowWrapColumnMessage,  0, false, nullptr },
};

static void cmdWrapSelection(void) {
    NppHandle h = currentScintillaHandle();
    if (!h) return;
    MacScintilla s(h);
    // Lines outside the visible area may not be styled yet.
    s.ensureStyled(s.lineFromPosition(s.getSelectionStart()),
                   s.lineFromPosition(s.getSelectionEnd()) + 1);
    wrapSelection(s, wrapColumnFor(s));
}

static void cmdInsertCommentLine(void) {
    NppHandle h = currentScintillaHandle();
    if (!h) return;
    MacScintilla s(h);
    const LineNumber line = s.lineFromPosition(s.getCurrentPos());
    s.ensureStyled(line, line + 1);
    insertCommentLine(s);
}

static void setChecked(int item, bool checked) {
    g_funcs[item]._init2Check = checked;
    npp(NPPM_SETMENUITEMCHECK, (uintptr_t)g_funcs[item]._cmdID, checked ? 1 : 0);
}

static void cmdToggleAutoWrap(void) {
    g_autoWrap = !g_autoWrap;
    setChecked(kItemAutoWrap, g_autoWrap);
    if (g_autoWrap) requestStyleEvents();
    saveSettings();
}

static void cmdToggleContinueComments(void) {
    g_continueComments = !g_continueComments;
    setChecked(kItemContinue, g_continueComments);
    saveSettings();
}

static void cmdShowWrapColumnMessage(void) {
    NSAlert *alert = [NSAlert new];
    alert.alertStyle = NSAlertStyleInformational;
    alert.messageText = @"Comment Wrap";
    alert.informativeText =
        @"To set the wrap column edit the WrapAtColumn field in \"Comment Wrap.ini\" "
        @"in your plugins config folder and restart Nextpad++.\n\n"
        @"Set WrapAtColumn=0 to wrap at the vertical edge (Preferences > Margins), "
        @"or at column 80 when no vertical edge column is set.\n\n"
        @"\"Comment Wrap.ini\" will now open.";
    [alert runModal];
    if (g_iniPath.empty()) return;
    saveSettings();   // make sure the file and its WrapAtColumn line exist
    npp(NPPM_DOOPEN, 0, (intptr_t)g_iniPath.c_str());
}

// ------------------------------------------------------- as-you-type actions
static void runAutoActions(AutoTrigger::Actions actions) {
    if (!(actions.autoComment && g_continueComments) && !(actions.autoWrap && g_autoWrap)) return;
    NppHandle h = currentScintillaHandle();
    if (!h) return;
    MacScintilla s(h);
    const LineNumber line = s.lineFromPosition(s.getCurrentPos());
    s.ensureStyled(line - 1, line + 2);
    if (actions.autoComment && g_continueComments) autoComment(s);
    if (actions.autoWrap && g_autoWrap) wrapSelection(s, wrapColumnFor(s));
}

// ---------------------------------------------------------------- exports
extern "C" {

NPP_EXPORT void setInfo(struct NppData data) {
    g_npp = data;
    loadSettings();
    g_funcs[kItemAutoWrap]._init2Check = g_autoWrap;
    g_funcs[kItemContinue]._init2Check = g_continueComments;
    // The label shows the setting read at launch, as on Windows.
    std::string label = g_wrapAtColumn == 0
        ? std::string("Wrap at Column: 0 (Vertical Edge)")
        : "Wrap at Column: " + std::to_string(g_wrapAtColumn);
    strlcpy(g_funcs[kItemWrapColumn]._itemName, label.c_str(), sizeof(g_funcs[kItemWrapColumn]._itemName));
}

NPP_EXPORT const char *getName(void) { return PLUGIN_NAME; }

NPP_EXPORT struct FuncItem *getFuncsArray(int *nbF) {
    *nbF = kItemCount;
    return g_funcs;
}

NPP_EXPORT void beNotified(struct SCNotification *n) {
    switch (n->nmhdr.code) {
        case NPPN_READY:
            g_ready = true;
            if (g_autoWrap) requestStyleEvents();
            break;
        case NPPN_SHUTDOWN:
            saveSettings();
            break;
        case SCN_CHARADDED:
            g_trigger.onCharAdded(n->ch);
            break;
        case SCN_MODIFIED:
            g_trigger.onModified(n->modificationType);
            break;
        case SCN_UPDATEUI:
            runAutoActions(g_trigger.onUpdateUI());
            break;
    }
}

NPP_EXPORT intptr_t messageProc(uint32_t, uintptr_t, intptr_t) { return 0; }

}
