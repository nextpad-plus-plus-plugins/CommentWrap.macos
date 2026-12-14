#ifndef SCINTILLA_UTILS_H
#define SCINTILLA_UTILS_H

#include <string>
#include <string_view>
#include <vector>

#include "ScintillaTypes.h"


// Interface to a Scintilla editor, so the wrapping logic runs against the
// real editor in the plugin and against an in-memory fake in the tests.
// This is the subset of upstream NppUtils/ScintillaUtils.h that Comment Wrap
// uses (upstream's version also serves an LSP plugin). For documentation on
// each command see https://www.scintilla.org/ScintillaDoc.html
class Scintilla {
public:
	// A helper class that uses RAII to begin and end undo actions.
	class ScopedUndoAction {
	public:
		explicit ScopedUndoAction(Scintilla& scintilla) : scintilla_(scintilla) {
			scintilla_.beginUndoAction();
		}
		ScopedUndoAction(const ScopedUndoAction&) = delete;
		ScopedUndoAction operator=(const ScopedUndoAction&) = delete;

		~ScopedUndoAction() {
			scintilla_.endUndoAction();
		}

	private:
		Scintilla& scintilla_;
	};


	Scintilla() {}
	virtual ~Scintilla() {}

	// Text retrieval and modification.
	virtual std::string getTextRange(Position start, Position end) const = 0;
	virtual void deleteRange(Position start, Position length) = 0;
	virtual std::vector<StyledChar> getStyledText(Position start, Position end) const = 0;
	virtual char getCharAt(Position position) const = 0;

	// Insert the given text at the given position. The text does not need to be
	// null-terminated, but insertion will stop at the first null character. If
	// position is -1 text is inserted at the current position. If the position
	// is at or before the current position, the current position is moved. If
	// position is out of bounds behavior is undefined.
	//
	// Returns the new position at the end of text insertion.
	template<typename... Args>
	Position insertText(Position position, std::string_view text, Args... moreText) {
		const Position new_position = doInsertText(position, text);
		// If position is -1 then don't change it.
		return insertText(position == -1 ? Position(-1) : new_position, moreText...);
	}

	// Inserts a line end the way the Enter key does (SCI_NEWLINE).
	virtual void newLine() = 0;

protected:
	virtual void beginUndoAction() = 0;
	virtual void endUndoAction() = 0;

public:
	// Selection and information.
	virtual Position getTextLength() const = 0;
	virtual LineNumber getLineCount() const = 0;
	virtual void setSelection(Position anchor, Position caret);
	virtual void gotoPos(Position caret);
	virtual void setCurrentPos(Position position) = 0;
	virtual Position getCurrentPos() const = 0;
	virtual void setAnchor(Position anchor) = 0;
	virtual Position getAnchor() const = 0;
	virtual Position getSelectionStart() const = 0;
	virtual Position getSelectionEnd() const = 0;
	virtual LineNumber lineFromPosition(Position position) const = 0;
	virtual Position positionFromLine(LineNumber lineNumber) const = 0;
	virtual Position getLineEndPosition(LineNumber lineNumber) const = 0;
	virtual Position findColumn(LineNumber lineNumber, Column column) const = 0;

	// Line endings.
	virtual EolMode getEolMode() const = 0;

	// Indent.
	virtual Position getLineIndentPosition(LineNumber lineNumber) const = 0;

	// Lexers.
	virtual Lexer getLexer() const = 0;


	// Additional utility functions not defined by Scintilla.

	// Returns the given line without any end of line characters. If the
	// lineNumber is outside of the document returns an empty string.
	std::string getLine(LineNumber lineNumber) const;
	std::vector<StyledChar> getStyledLine(LineNumber lineNumber) const;

	// Returns an object that captures all modifications to this document during
	// it's lifetime as an undo action.
	ScopedUndoAction getUndoAction();

	// Returns the leading white space of the given line. If lineNumber is
	// negative returns an empty string. If lineNumber is greater than the document
	// returns the indentation of the last line.
	std::string getLineIndent(LineNumber lineNumber) const;

	// Set the indentation on the given line to the given string (ideally
	// consisting of spaces and tabs). This will replace any existing
	// indentation. Returns the position at the end of the new indentation.
	Position setLineIndent(LineNumber lineNumber, std::string_view indent);

	// Returns the EOL as a string view.
	std::string_view getEol() const;

protected:
	// Overloadable implementation of insertText.
	virtual Position doInsertText(Position position, std::string_view text) = 0;

private:
	// Base case for insertText.
	inline Position insertText(Position position) {
		return position;
	}
};

#endif  // SCINTILLA_UTILS_H
