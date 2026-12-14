#include "Wrapper.h"

#include <assert.h>
#include <iterator>

#include "StringUtils.h"


// Returns a new vector containing a copy of the trimmed text to wrap. If there
// is nothing to wrap then an empty vector is returned.
static std::string_view getTrimmedWrap(std::string_view text) {
	return stripLeadingWhitespace(stripTrailingWhitespace(text));
}

void Wrapper::wrapSelection() const {
	const Position selectionStart = scintilla_.getSelectionStart();
	LineNumber lineNumber = scintilla_.lineFromPosition(selectionStart);

	// Check if the selection ends at the start of the last line. If not, or if the
	// start and end are the same, we wrap the last line as well.
	const Position selectionEnd = scintilla_.getSelectionEnd();
	const LineNumber fudge =
		selectionStart != selectionEnd && selectionEnd == scintilla_.positionFromLine(scintilla_.lineFromPosition(selectionEnd)) ?
		0 : 1;
	// Get the selection end again on each loop because wrapping may make it
	// move.
	while(lineNumber < scintilla_.lineFromPosition(scintilla_.getSelectionEnd()) + fudge) {
		if(isLineLong(lineNumber) && commentStyle_->isComment(scintilla_, lineNumber)) {
			const CommentStyle* style = commentStyle_->getCommentStyle(scintilla_, lineNumber);
			lineNumber = wrapLine(lineNumber, *style);
		} else {
			lineNumber++;
		}
	}
}

// Calculate a new position from the given position accounting for the deleted
// and inserted text. There are several cases.
Position calculateNewPosition(
	// Input position before deletion and insertion.
	const Position oldPosition,
	const PreWrapPositions preWrap,
	const PostWrapPositions postWrap) {
	const Position deletedPositions = preWrap.lineEnd - preWrap.wrapStart;
	// The characters that were moved to the next line.
	const Position insertedTextPositions = preWrap.trimmedEnd - preWrap.trimmedStart;
	// Includes inserted newline, whitespace, and in prefix characters.
	const Position totalInsertedPositions = postWrap.insertEnd - postWrap.insertStart;

	// There are two cases:
	// 1. The lined wrapped into a new line. Then lineEnd == insertStart + deletedPositions.
	// 2. The line wrapped into an existing line. Then insertStart == textStart.
	assert(preWrap.lineEnd == postWrap.insertStart + deletedPositions ||
	       postWrap.insertStart == postWrap.textStart);

	// We could let Scintilla handle the first and last case automatically, but
	// it simplifies the other logic to just do them here.

	// Position before wrap: Do nothing.
	if(oldPosition <= preWrap.wrapStart) {
		return oldPosition;
	}
	// Position in deleted whitespace before wrap: Beginning of new line.
	else if(oldPosition < preWrap.trimmedStart) {
		return postWrap.textStart;
	}
	// Position in wrapped text: Same position relative to wrapped text on new line.
	else if(oldPosition < preWrap.trimmedEnd) {
		return postWrap.textStart + (oldPosition - preWrap.trimmedStart);
	}
	// Position in deleted whitespace after wrap: End of wrapped text on new line.
	else if(oldPosition <= preWrap.lineEnd) {
		return postWrap.textStart + insertedTextPositions;
	}
	// Position is after old text position but before new text position.
	// This can only happen when wrapping into an existing line.
	else if(oldPosition < postWrap.insertStart + deletedPositions) {
		return postWrap.insertEnd;
	}
	// Position after wrapped text:
	else {
		return oldPosition - deletedPositions + totalInsertedPositions;
	}
}

LineNumber Wrapper::wrapLine(const LineNumber lineNumber, const CommentStyle& style) const {
	const Position position = scintilla_.getCurrentPos();
	const Position anchor = scintilla_.getAnchor();

	const Position lineStart = scintilla_.positionFromLine(lineNumber);
	const std::string line = scintilla_.getLine(lineNumber);
	const std::string nextLine = scintilla_.getLine(lineNumber + 1);

	auto wrapStart = getWrapStart(lineNumber, line);
	std::string_view wrappedText = getTrimmedWrap(subStr(wrapStart, line.end()));

	const Position wrapStartPosition = lineStart + Position(wrapStart - line.begin());
	// We can't compare or subtract iterators from different objects, but
	// strings and views are guaranteed to be contiguous, so this
	// subtraction is valid.
	const Position trimmedStartPosition = lineStart + Position(wrappedText.data() - line.data());
	const Position trimmedEndPosition = trimmedStartPosition + Position(wrappedText.size());
	const Position lineEndPosition = lineStart + Position(line.size());

	// Delete the wrapping text.
	scintilla_.deleteRange(wrapStartPosition, lineEndPosition - wrapStartPosition);

	if(wrappedText.empty()) {
		return lineNumber + 1;
	}

	const std::string prefix = style.getNewlinePrefixWithPadding(line);
	// macOS port: only merge into the next line when it continues the same
	// kind of comment. Upstream merged into any comment line, inserting the
	// text at this line's prefix width, which corrupts a following line of a
	// different style (e.g. a # comment followed by a """ docstring).
	const bool sameStyleNext = commentStyle_->getCommentStyle(scintilla_, lineNumber + 1) == &style;
	const PostWrapPositions postWrap = sameStyleNext && isNonEmptyComment(nextLine, lineNumber + 1, prefix, style) ?
		wrapIntoNextLine(lineNumber, prefix, wrappedText) :
		wrapIntoNewLine(lineNumber, prefix, wrappedText);

	// Update anchor and position.
	const Position newPosition = calculateNewPosition(position,
		{wrapStartPosition, trimmedStartPosition, trimmedEndPosition, lineEndPosition}, postWrap);
	const Position newAnchor = calculateNewPosition(anchor,
		{wrapStartPosition, trimmedStartPosition, trimmedEndPosition, lineEndPosition}, postWrap);
	scintilla_.setCurrentPos(newPosition);
	scintilla_.setAnchor(newAnchor);

	// Either way, next line may need to be wrapped now.
	const LineNumber nextLineNumber = lineNumber + 1;
	return isLineLong(nextLineNumber) ?
		wrapLine(nextLineNumber, style) :
		nextLineNumber;
}

PostWrapPositions Wrapper::wrapIntoNextLine(LineNumber lineNumber, std::string_view prefix, std::string_view wrappedText) const {
	const Position insertStartPosition = scintilla_.getLineIndentPosition(lineNumber + 1) + Position(prefix.size());
	const Position insertTextStartPosition = insertStartPosition;
	const Position insertEndPosition = scintilla_.insertText(insertStartPosition, wrappedText, " ");
	return {insertStartPosition, insertTextStartPosition, insertEndPosition};
}

PostWrapPositions Wrapper::wrapIntoNewLine(LineNumber lineNumber, std::string_view prefix, std::string_view wrappedText) const {
	const Position insertStartPosition = scintilla_.getLineEndPosition(lineNumber);
	const Position insertTextStartPosition = insertNewlineAfter(lineNumber, prefix);
	const Position insertEndPosition = scintilla_.insertText(insertTextStartPosition, wrappedText);
	return {insertStartPosition, insertTextStartPosition, insertEndPosition};
}

Position Wrapper::insertNewlineAfter(const LineNumber lineNumber, std::string_view prefix) const {
	const std::string indent = scintilla_.getLineIndent(lineNumber);
	const Position insertPosition = scintilla_.getLineEndPosition(lineNumber);
	return scintilla_.insertText(insertPosition, scintilla_.getEol(), indent, prefix);
}

std::string::const_iterator Wrapper::getWrapStart(const LineNumber lineNumber, const std::string& line) const {
	// First, find the first position that can be wrapped. We don't want to wrap
	// words that consume the entire line, as this would lead to an infinite
	// loop.
	auto iter = line.begin();
	iter = skipWhitespace(iter, line.end());
	// First "word" is the comment prefix.
	iter = skipWord(iter, line.end());
	iter = skipWhitespace(iter, line.end());
	// Finally the first real word. We don't want to wrap this.
	iter = skipWord(iter, line.end());

	auto wrapStart = iter;

	// Start iter at the wrap column.
	const Position lineStart = scintilla_.positionFromLine(lineNumber);
	const Position lineWrap = scintilla_.findColumn(lineNumber, wrapColumn_);
	iter = line.begin() + (lineWrap - lineStart);

	// wrapStart may be past the wrap column, in that case just return wrapStart.
	// If this is the end of the line then nothing will be wrapped.
	if(iter <= wrapStart) {
		return wrapStart;
	}

	// Find the end of the current word.
	while(iter > wrapStart && !isWhitespace(*iter)) {
		--iter;
	}
	// Find the beginning of the next word.
	while(iter > wrapStart && isWhitespace(*(iter-1))) {
		--iter;
	}
	return iter;
}

bool Wrapper::isLineLong(const LineNumber lineNumber) const {
	const Position lineBegin = scintilla_.positionFromLine(lineNumber);
	Position lineEnd = scintilla_.getLineEndPosition(lineNumber);
	// Find the last non-whitespace character.
	while (lineEnd > lineBegin && isWhitespace(scintilla_.getCharAt(lineEnd - 1))) {
		--lineEnd;
	}
	const Position lineWrap = scintilla_.findColumn(lineNumber, wrapColumn_);
	return lineWrap < lineEnd;
}

bool Wrapper::isNonEmptyComment(std::string_view line, const LineNumber lineNumber, std::string_view prefix, const CommentStyle& style) const {
	if(!commentStyle_->isComment(scintilla_, lineNumber)) {
		return false;
	}
	const auto strippedPrefix = stripTrailingWhitespace(prefix);
	std::string_view trimmedLine = stripLeadingWhitespace(line);
	if(trimmedLine.size() < strippedPrefix.size()) {
		return false;
	}
	for(auto iter = trimmedLine.begin() + strippedPrefix.size(); iter != trimmedLine.end(); ++iter) {
		if(!isWhitespace(*iter) && !isNullChar(*iter)) {
			// Additionally check that the line is not a comment closer.
			return !style.isCloser(trimmedLine);
		}
	}
	return false;
}
