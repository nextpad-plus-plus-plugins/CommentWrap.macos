#include "ScintillaUtils.h"

#include <string>
#include <vector>


void Scintilla::setSelection(Position anchor, Position caret) {
	if(caret < 0) {
		caret = getTextLength();
	}
	if(anchor < 0) {
		anchor = caret;
	}
	setAnchor(anchor);
	setCurrentPos(caret);
}

void Scintilla::gotoPos(Position caret) {
	setSelection(caret, caret);
}

std::string Scintilla::getLine(LineNumber lineNumber) const {
	if(lineNumber < 0 || lineNumber >= getLineCount()) {
		return "";
	}
	return getTextRange(positionFromLine(lineNumber), getLineEndPosition(lineNumber));
}

std::vector<StyledChar> Scintilla::getStyledLine(LineNumber lineNumber) const {
	return getStyledText(positionFromLine(lineNumber), getLineEndPosition(lineNumber));
}

Scintilla::ScopedUndoAction Scintilla::getUndoAction() {
	return ScopedUndoAction(*this);
}

std::string Scintilla::getLineIndent(LineNumber lineNumber) const {
	if(lineNumber < 0) {
		// Anything before the start of the document is considered to have no indent.
		return "";
	}
	const LineNumber lineCount = getLineCount();
	if(lineNumber >= lineCount) {
		// Return the indent of the last line.
		return getLineIndent(lineCount - 1);
	}
	return getTextRange(positionFromLine(lineNumber), getLineIndentPosition(lineNumber));
}

Position Scintilla::setLineIndent(LineNumber lineNumber, std::string_view indent) {
	const Position lineStart = positionFromLine(lineNumber);
	deleteRange(lineStart, getLineIndentPosition(lineNumber) - lineStart);
	return insertText(lineStart, indent);
}

std::string_view Scintilla::getEol() const {
	switch(getEolMode()) {
		case EolMode::kCrlf:
			return "\r\n";
		case EolMode::kCr:
			return "\r";
		case EolMode::kLf:
			return "\n";
		default:
			// This should never happen.
			return "\n";
	}
}
