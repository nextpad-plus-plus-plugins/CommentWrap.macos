#include "LanguageCommentStyle.h"

#include <algorithm>
#include <memory>
#include <sstream>
#include <vector>

#include "SciLexer.h"
#include "StringUtils.h"


// If you would like support for additional langauges please create a pull
// request.

SingleLine doubleSlash("//");
SingleLine tripleSlash("///");
SingleLine singleHash("#");
SingleLine doubleHash("##");
SingleLine luaSingleLine("--");
MultiLine cMultiLine("/*", " *", "*/");
MultiLine dNestedMultiLine("/+", " +", "+/");
MultiLine pythonDocString("\"\"\"", "", "\"\"\"");

// A fallback style used when text is marked as a comment but no other style
// matches.
SingleLine empty("");

// Some common recurring patterns.
#define C_STYLE &tripleSlash, &doubleSlash, &cMultiLine
#define HASH_STYLE &doubleHash, &singleHash

// C, C++, C#, Objective-C, Java, Javascript, Swift, JSON, etc.
LanguageCommentStyle cStyleComment(
	{SCE_C_COMMENT, SCE_C_COMMENTLINE, SCE_C_COMMENTDOC, SCE_C_COMMENTLINEDOC, SCE_C_COMMENTDOCKEYWORD, SCE_C_COMMENTDOCKEYWORDERROR},
	{C_STYLE});

LanguageCommentStyle rustComment(
	{SCE_RUST_COMMENTBLOCK, SCE_RUST_COMMENTBLOCKDOC, SCE_RUST_COMMENTLINE, SCE_RUST_COMMENTLINEDOC},
	{C_STYLE});

LanguageCommentStyle dComment(
	{SCE_D_COMMENT, SCE_D_COMMENTLINE, SCE_D_COMMENTDOC, SCE_D_COMMENTNESTED, SCE_D_COMMENTLINEDOC, SCE_D_COMMENTDOCKEYWORD,
	 SCE_D_COMMENTDOCKEYWORDERROR},
	{C_STYLE, &dNestedMultiLine});

LanguageCommentStyle pythonComment(
	{SCE_P_COMMENTLINE, SCE_P_COMMENTBLOCK, SCE_P_TRIPLEDOUBLE},
	{HASH_STYLE, &pythonDocString});

LanguageCommentStyle rubyComment(
	{SCE_RB_COMMENTLINE, SCE_RB_POD},
	{HASH_STYLE});

LanguageCommentStyle luaComment(
	{SCE_LUA_COMMENT, SCE_LUA_COMMENTLINE, SCE_LUA_COMMENTDOC},
	{&luaSingleLine});

LanguageCommentStyle perlComment(
	{SCE_PL_COMMENTLINE, SCE_PL_POD, SCE_PL_POD_VERB},
	{HASH_STYLE});

// HTML and XML.
LanguageCommentStyle htmlComment(
	{SCE_H_COMMENT, SCE_H_SGML_COMMENT, SCE_H_SGML_1ST_PARAM_COMMENT, SCE_HJ_COMMENT, SCE_HJ_COMMENTLINE, SCE_HJ_COMMENTDOC,
	 SCE_HB_COMMENTLINE, SCE_HBA_COMMENTLINE, SCE_HP_COMMENTLINE, SCE_HPA_COMMENTLINE, SCE_HPHP_COMMENT, SCE_HPHP_COMMENTLINE},
	{});

LanguageCommentStyle cssComment(
	{SCE_CSS_COMMENT},
	{C_STYLE});


std::string CommentStyle::getNewlinePrefixWithPadding(const std::string_view line) const {
	const std::string_view lineWithoutIndent = stripLeadingWhitespace(line);
	const std::string_view prefix = getNewlinePrefix(lineWithoutIndent);
	const auto prefixBegin = lineWithoutIndent.begin();
	const auto prefixEnd = skipWhitespace(prefixBegin + prefix.size(), lineWithoutIndent.end());
	const size_t padding = std::max<size_t>(std::distance(prefixBegin, prefixEnd) - prefix.size(), 0);

	std::ostringstream os;
	os << prefix << std::string(padding, ' ');
	return os.str();
}

bool SingleLine::matchLine(const std::string_view line) const {
	return startsWith(stripLeadingWhitespace(line), prefix_);
}

std::string_view SingleLine::getNewlinePrefix(const std::string_view /*lineWithoutIndent*/) const {
	return prefix_;
}

bool SingleLine::shouldAutoComment(const LanguageCommentStyle& languageStyle, const Scintilla& scintilla, const LineNumber lineNumber) const {
	// The next line is the newline, so it will never be a comment (yet). We
	// check the line after that. Implicitely, if this is the end of the
	// document we do not continue the comment block.
	return languageStyle.isComment(scintilla, lineNumber + 2);
}

bool SingleLine::isCloser(std::string_view /*line*/) const {
	return false;
}


bool MultiLine::matchLine(const std::string_view line) const {
	const std::string_view lineWithoutIndent = stripLeadingWhitespace(line);
	return startsWith(lineWithoutIndent, begin_) || startsWith(lineWithoutIndent, stripLeadingWhitespace(continue_));
}

std::string_view MultiLine::getNewlinePrefix(std::string_view lineWithoutIndent) const {
	// Leading whitespace is used in continue_ to control alignment with begin_,
	// but if the previous line was a continue_ then autoindent will have
	// already included this whitespace, so we strip it from the prefix.
	if(startsWith(lineWithoutIndent, begin_)) {
		return continue_;
	} else {
		// macOS port: never step past the end of the line. A bare continuation
		// line such as " *" (indent stripped: "*") is shorter than continue_
		// (" *"), and upstream read past the end of the line there.
		auto iter = lineWithoutIndent.begin() + std::min(continue_.size(), lineWithoutIndent.size());
		if (!continue_.empty()) {
			for (; iter != lineWithoutIndent.end() && *iter == continue_.back(); ++iter) {
				// Allow repetitions of the last character of the continuation.
			}
		}
		return std::string_view(lineWithoutIndent.begin(), iter);
	}
}

bool MultiLine::shouldAutoComment(const LanguageCommentStyle& languageStyle, const Scintilla& scintilla, const LineNumber lineNumber) const {
	// The next line is the newline, so it will never be a comment (yet). We
	// check the line after that. If the document ends then there must be no
	// comment end sequence, so we continue the comment block.
	return lineNumber + 2 >= scintilla.getLineCount() || languageStyle.isComment(scintilla, lineNumber + 2);
}

bool MultiLine::isCloser(std::string_view line) const {
	for (auto iter = line.begin(); iter != line.end(); ++iter) {
		if (std::string_view(iter, line.end()).starts_with(end_)) {
			return true;
		} else if (*iter != end_[0] && !isWhitespace(*iter) && !isNullChar(*iter)) {
			return false;
		}
	}
	return false;
}


LanguageCommentStyle* LanguageCommentStyle::getLanguageCommentStyle(const Lexer lexer) {
	switch(lexer) {
		case SCLEX_CPP:
		// macOS port: Objective-C now has its own lexer in Notepad++ and
		// Nextpad++, which this plugin predates. It reuses the SCE_C_* styles,
		// so it shares the C comment rules.
		case SCLEX_OBJC:
			return &cStyleComment;
		case SCLEX_RUST:
			return &rustComment;
		case SCLEX_D:
			return &dComment;
		case SCLEX_PYTHON:
			return &pythonComment;
		case SCLEX_RUBY:
			return &rubyComment;
		case SCLEX_LUA:
			return &luaComment;
		case SCLEX_PERL:
			return &perlComment;
		case SCLEX_HTML:
		case SCLEX_XML:
			return &htmlComment;
		case SCLEX_CSS:
			return &cssComment;
		default:
			return nullptr;
	}
}

bool LanguageCommentStyle::isComment(const Scintilla& scintilla, const LineNumber lineNumber) const {
	if(lineNumber >= scintilla.getLineCount()) {
		return false;
	}

	// We don't need to be exact here. Trim left and right whitespace, then check
	// that every character in between is some type of comment. The lexer may
	// change styles in the middle of a comment (ex, for javadoc reference), so we
	// don't require that every character is the same style.
	const std::vector<StyledChar> styledLine = scintilla.getStyledLine(lineNumber);
	auto textBegin = skipWhitespace(styledLine.begin(), styledLine.end());
	auto textEnd = skipWhitespace(styledLine.rbegin(), std::reverse_iterator(textBegin)).base();
	if(textBegin == textEnd) {
		return false;
	}
	for(auto iter = textBegin; iter != textEnd; ++iter) {
		if(!commentTextStyles_.contains(static_cast<unsigned char>(iter->style))) {
			return false;
		}
	}
	return true;
}

const CommentStyle* LanguageCommentStyle::getCommentStyle(const Scintilla& scintilla, LineNumber lineNumber) const {
	if (!isComment(scintilla, lineNumber)) {
		return nullptr;
	}
	return getCommentStyleFromString(scintilla.getLine(lineNumber));
}

bool LanguageCommentStyle::shouldAutoComment(const Scintilla& scintilla, const LineNumber lineNumber) const {
	if(!isComment(scintilla, lineNumber)) {
		return false;
	}

	const CommentStyle* commentStyle = getCommentStyleFromString(scintilla.getLine(lineNumber));
	return commentStyle ? commentStyle->shouldAutoComment(*this, scintilla, lineNumber) : false;
}

const CommentStyle* LanguageCommentStyle::getCommentStyleFromString(const std::string_view line) const {
	for(const auto commentStyle : commentStyles_) {
		if(commentStyle->matchLine(line)) {
			return commentStyle;
		}
	}
	return &empty;
}
