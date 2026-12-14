#ifndef COMMENT_WRAP_CORE_H
#define COMMENT_WRAP_CORE_H

#include "LanguageCommentStyle.h"
#include "ScintillaUtils.h"

// The editor-level commands of upstream CommentWrap.cpp, without the
// Notepad++/Win32 shell, so they can be unit tested.

// Wrap column used when WrapAtColumn is 0 and the editor has no vertical edge
// column (Nextpad++ ships with the edge at 0). Wrapping at column 0 would put
// every word of a comment on its own line.
constexpr Column kFallbackWrapColumn = 80;

// WrapAtColumn from the settings wins; 0 means "use the vertical edge".
Column resolveWrapColumn(int wrapAtColumnSetting, intptr_t edgeColumn);

// Comment Wrap's language rules for the document's lexer, or nullptr.
const LanguageCommentStyle* commentStyleFor(const Scintilla& scintilla);

// Continues the comment from the previous line onto lineNumber (the new,
// freshly indented line): copies the indent and inserts the comment prefix.
void commentLine(Scintilla& scintilla, const LanguageCommentStyle& commentStyle, LineNumber lineNumber);

// "Wrap Current or Selected Lines". Returns false if the language has no
// comment rules.
bool wrapSelection(Scintilla& scintilla, Column wrapColumn);

// Called after Enter: continues the comment the caret just left, if any.
// Returns true if a prefix was inserted.
bool autoComment(Scintilla& scintilla);

// "Insert New Comment Line": on a comment line, breaks the line and continues
// the comment; anywhere else, a plain Enter.
void insertCommentLine(Scintilla& scintilla);


// Decides when the as-you-type actions run, from the editor notifications.
// Mirrors upstream beNotified(): a newline arms comment continuation; a user
// insertion arms wrapping, which fires once the lexer has restyled the text
// (SC_MOD_CHANGESTYLE), so the comment test sees the new characters.
//
// SC_MOD_CHANGESTYLE only reaches plugins that ask for it with
// NPPM_ADDSCNMODIFIEDFLAGS (Notepad++ 8.7.7 and later). When the host does
// not accept that request, styleEventsDelivered stays false and wrapping
// fires on the next SCN_UPDATEUI instead; the caller then restyles the caret
// lines itself (SCI_COLOURISE) before wrapping.
class AutoTrigger {
public:
	struct Actions {
		bool autoComment = false;
		bool autoWrap = false;
	};

	void setStyleEventsDelivered(bool delivered) { styleEventsDelivered_ = delivered; }
	bool styleEventsDelivered() const { return styleEventsDelivered_; }

	void onCharAdded(int ch);
	void onModified(int modificationType);
	Actions onUpdateUI();

private:
	enum class CharAddedState {
		kIdle, kArmed, kAdded
	};

	bool styleEventsDelivered_ = false;
	bool newlineAdded_ = false;
	CharAddedState charAdded_ = CharAddedState::kIdle;
};

#endif  // COMMENT_WRAP_CORE_H
