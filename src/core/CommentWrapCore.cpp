#include "CommentWrapCore.h"

#include "Wrapper.h"

// Scintilla notification values (identical on every platform).
static constexpr int kModInsertText = 0x1;     // SC_MOD_INSERTTEXT
static constexpr int kModChangeStyle = 0x4;    // SC_MOD_CHANGESTYLE
static constexpr int kPerformedUser = 0x10;    // SC_PERFORMED_USER
static constexpr int kPerformedUndo = 0x20;    // SC_PERFORMED_UNDO


Column resolveWrapColumn(int wrapAtColumnSetting, intptr_t edgeColumn) {
	if(wrapAtColumnSetting > 0) {
		return wrapAtColumnSetting;
	}
	return edgeColumn > 0 ? edgeColumn : kFallbackWrapColumn;
}

const LanguageCommentStyle* commentStyleFor(const Scintilla& scintilla) {
	return LanguageCommentStyle::getLanguageCommentStyle(scintilla.getLexer());
}

void commentLine(Scintilla& scintilla, const LanguageCommentStyle& commentStyle, const LineNumber lineNumber) {
	const auto undo = scintilla.getUndoAction();

	const std::string indent = scintilla.getLineIndent(lineNumber - 1);
	const Position insertPosition = scintilla.setLineIndent(lineNumber, indent);
	const CommentStyle* style = commentStyle.getCommentStyle(scintilla, lineNumber - 1);
	std::string prefix = style ? style->getNewlinePrefixWithPadding(scintilla.getLine(lineNumber - 1)) : "";
	const Position newPosition = scintilla.insertText(insertPosition, prefix);
	scintilla.gotoPos(newPosition);
}

bool wrapSelection(Scintilla& scintilla, Column wrapColumn) {
	const LanguageCommentStyle* const commentStyle = commentStyleFor(scintilla);
	if(!commentStyle) {
		return false;
	}
	const auto undo = scintilla.getUndoAction();
	Wrapper wrapper(scintilla, commentStyle, wrapColumn);
	wrapper.wrapSelection();
	return true;
}

bool autoComment(Scintilla& scintilla) {
	const LanguageCommentStyle* const commentStyle = commentStyleFor(scintilla);
	const LineNumber lineNumber = scintilla.lineFromPosition(scintilla.getCurrentPos());
	if(commentStyle && commentStyle->shouldAutoComment(scintilla, lineNumber - 1)) {
		commentLine(scintilla, *commentStyle, lineNumber);
		return true;
	}
	return false;
}

void insertCommentLine(Scintilla& scintilla) {
	const LanguageCommentStyle* const commentStyle = commentStyleFor(scintilla);
	const LineNumber lineNumber = scintilla.lineFromPosition(scintilla.getCurrentPos());
	if(commentStyle && commentStyle->isComment(scintilla, lineNumber)) {
		const Position newPosition = scintilla.insertText(scintilla.getCurrentPos(), scintilla.getEol());
		scintilla.gotoPos(newPosition);
		commentLine(scintilla, *commentStyle, lineNumber + 1);
	} else {
		// Insert a new line normally. This ensures all the normal new line behavior
		// applies.
		scintilla.newLine();
	}
}


void AutoTrigger::onCharAdded(int ch) {
	if(ch == '\n') {
		newlineAdded_ = true;
	}
}

void AutoTrigger::onModified(int modificationType) {
	if((modificationType & (kModInsertText | kPerformedUser)) == (kModInsertText | kPerformedUser)) {
		charAdded_ = CharAddedState::kArmed;
	}
	if(modificationType & kPerformedUndo) {
		charAdded_ = CharAddedState::kIdle;
	}
	if(charAdded_ == CharAddedState::kArmed && (modificationType & (kModChangeStyle | kPerformedUser)) == (kModChangeStyle | kPerformedUser)) {
		charAdded_ = CharAddedState::kAdded;
	}
}

AutoTrigger::Actions AutoTrigger::onUpdateUI() {
	Actions actions;
	if(newlineAdded_) {
		actions.autoComment = true;
		newlineAdded_ = false;
	}
	const bool styled = charAdded_ == CharAddedState::kAdded;
	const bool armedWithoutStyleEvents = !styleEventsDelivered_ && charAdded_ == CharAddedState::kArmed;
	if(styled || armedWithoutStyleEvents) {
		actions.autoWrap = true;
		charAdded_ = CharAddedState::kIdle;
	}
	return actions;
}
