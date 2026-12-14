#ifndef FAKE_SCINTILLA_H
#define FAKE_SCINTILLA_H

#include <algorithm>
#include <string>
#include <vector>

#include "../src/core/ScintillaUtils.h"

// In-memory editor for the core tests. Upstream's tests drive a real Win32
// Scintilla window with hand-set styles; this follows the same Scintilla
// rules for what the core touches: CR, LF and CRLF all end a line;
// FindColumn counts tabs to the next tab stop and UTF-8 sequences as one
// column; inserted text gets style 0; SCI_INSERTTEXT moves the caret and
// anchor only when they are after the insertion point.
class FakeScintilla : public Scintilla {
public:
	FakeScintilla() = default;
	explicit FakeScintilla(const std::string& text) : text_(text), styles_(text.size(), 0) {}

	EolMode eolMode = EolMode::kCrlf;   // Windows Scintilla default, as upstream's tests assume
	Lexer lexer = 0;
	int tabWidth = 8;
	int newLineCalls = 0;
	int undoDepth = 0;
	int undoGroups = 0;

	const std::string& getText() const { return text_; }

	void setStyling(Position start, Position length, char style) {
		for(Position i = start; i < start + length && i < (Position)styles_.size(); ++i) styles_[(size_t)i] = style;
	}

	std::string getTextRange(Position start, Position end) const override {
		start = std::clamp<Position>(start, 0, (Position)text_.size());
		end = std::clamp<Position>(end, start, (Position)text_.size());
		return text_.substr((size_t)start, (size_t)(end - start));
	}
	void deleteRange(Position start, Position length) override {
		if(length <= 0) return;
		text_.erase((size_t)start, (size_t)length);
		styles_.erase(styles_.begin() + start, styles_.begin() + start + length);
		auto move = [&](Position& p) {
			if(p > start) p = p >= start + length ? p - length : start;
		};
		move(caret_);
		move(anchor_);
	}
	std::vector<StyledChar> getStyledText(Position start, Position end) const override {
		std::vector<StyledChar> out;
		for(Position i = start; i < end && i < (Position)text_.size(); ++i) {
			out.push_back({text_[(size_t)i], styles_[(size_t)i]});
		}
		return out;
	}
	char getCharAt(Position position) const override {
		return position >= 0 && position < (Position)text_.size() ? text_[(size_t)position] : '\0';
	}
	void newLine() override {
		++newLineCalls;
		const Position pos = caret_;
		doInsertText(pos, getEol());
		caret_ = anchor_ = pos + (Position)getEol().size();
	}

	Position getTextLength() const override { return (Position)text_.size(); }
	LineNumber getLineCount() const override { return (LineNumber)lineStarts().size(); }
	void setCurrentPos(Position position) override { caret_ = position; }
	Position getCurrentPos() const override { return caret_; }
	void setAnchor(Position anchor) override { anchor_ = anchor; }
	Position getAnchor() const override { return anchor_; }
	Position getSelectionStart() const override { return std::min(caret_, anchor_); }
	Position getSelectionEnd() const override { return std::max(caret_, anchor_); }

	LineNumber lineFromPosition(Position position) const override {
		const auto starts = lineStarts();
		LineNumber line = 0;
		for(size_t i = 0; i < starts.size(); ++i) {
			if(starts[i] <= position) line = (LineNumber)i;
		}
		return line;
	}
	Position positionFromLine(LineNumber lineNumber) const override {
		const auto starts = lineStarts();
		if(lineNumber < 0) return 0;
		if(lineNumber > (LineNumber)starts.size()) return -1;
		if(lineNumber == (LineNumber)starts.size()) return (Position)text_.size();
		return starts[(size_t)lineNumber];
	}
	Position getLineEndPosition(LineNumber lineNumber) const override {
		const auto starts = lineStarts();
		if(lineNumber < 0) return 0;
		if(lineNumber >= (LineNumber)starts.size() - 1) return (Position)text_.size();
		Position end = starts[(size_t)lineNumber + 1];
		if(end > 0 && text_[(size_t)end - 1] == '\n') --end;
		if(end > 0 && text_[(size_t)end - 1] == '\r') --end;
		return end;
	}
	Position findColumn(LineNumber lineNumber, Column column) const override {
		Position position = positionFromLine(lineNumber);
		if(lineNumber < 0 || lineNumber >= getLineCount()) return position;
		Column current = 0;
		while(current < column && position < (Position)text_.size()) {
			const char ch = text_[(size_t)position];
			if(ch == '\t') {
				current = (current / tabWidth + 1) * tabWidth;
				if(current > column) return position;
				++position;
			} else if(ch == '\r' || ch == '\n') {
				return position;
			} else {
				++current;
				++position;
				while(position < (Position)text_.size() && (static_cast<unsigned char>(text_[(size_t)position]) & 0xC0) == 0x80) {
					++position;   // UTF-8 continuation byte
				}
			}
		}
		return position;
	}
	EolMode getEolMode() const override { return eolMode; }
	Position getLineIndentPosition(LineNumber lineNumber) const override {
		Position p = positionFromLine(lineNumber);
		const Position end = getLineEndPosition(lineNumber);
		while(p < end && (text_[(size_t)p] == ' ' || text_[(size_t)p] == '\t')) ++p;
		return p;
	}
	Lexer getLexer() const override { return lexer; }

protected:
	void beginUndoAction() override { if(undoDepth++ == 0) ++undoGroups; }
	void endUndoAction() override { --undoDepth; }
	Position doInsertText(Position position, std::string_view text) override {
		const std::string_view upToNull = text.substr(0, text.find('\0'));
		if(position == -1) position = caret_;
		text_.insert((size_t)position, upToNull);
		styles_.insert(styles_.begin() + position, upToNull.size(), 0);
		const Position length = (Position)upToNull.size();
		if(caret_ > position) caret_ += length;
		if(anchor_ > position) anchor_ += length;
		return position + (Position)text.size();
	}

private:
	std::vector<Position> lineStarts() const {
		std::vector<Position> starts{0};
		for(size_t i = 0; i < text_.size(); ++i) {
			if(text_[i] == '\r') {
				if(i + 1 < text_.size() && text_[i + 1] == '\n') ++i;
				starts.push_back((Position)i + 1);
			} else if(text_[i] == '\n') {
				starts.push_back((Position)i + 1);
			}
		}
		return starts;
	}

	std::string text_;
	std::vector<char> styles_;
	Position caret_ = 0;
	Position anchor_ = 0;
};

#endif  // FAKE_SCINTILLA_H
