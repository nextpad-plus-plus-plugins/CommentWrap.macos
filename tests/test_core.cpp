// Core tests (no host, no Cocoa): ctest --test-dir build
//
// The first three groups are upstream's CommentWrapTest suite
// (LanguageCommentStyleTest.cpp, WrapperTest.cpp) with the same inputs and
// expectations, run against FakeScintilla instead of a Win32 Scintilla
// window. The rest cover what the macOS port adds or changes.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "FakeScintilla.h"
#include "../src/core/CommentWrapCore.h"
#include "../src/core/IniSettings.h"
#include "../src/core/LanguageCommentStyle.h"
#include "../src/core/Wrapper.h"
#include "SciLexer.h"

// ------------------------------------------------------------------ harness
static int g_fails = 0;
static int g_checks = 0;
static const char* g_test = "";
static std::vector<std::pair<const char*, std::function<void()>>>& tests() {
	static std::vector<std::pair<const char*, std::function<void()>>> t;
	return t;
}
struct Register {
	Register(const char* name, std::function<void()> f) { tests().emplace_back(name, std::move(f)); }
};
#define TEST(name) static void name(); static Register reg_##name(#name, name); static void name()

static std::string show(const std::string& s) {
	std::string out;
	for(char c : s) {
		if(c == '\r') out += "\\r";
		else if(c == '\n') out += "\\n";
		else if(c == '\t') out += "\\t";
		else out += c;
	}
	return "\"" + out + "\"";
}
static std::string show(bool v) { return v ? "true" : "false"; }
template <typename T, typename = std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>>>
static std::string show(T v) { return std::to_string(v); }

template <typename A, typename B>
static void checkEq(const A& got, const B& want, const char* expr, int line) {
	++g_checks;
	if(!(got == want)) {
		++g_fails;
		std::printf("FAIL %s (line %d): %s\n   got:  %s\n   want: %s\n", g_test, line, expr,
		            show(got).c_str(), show(want).c_str());
	}
}
static void checkEq(const std::string& got, const char* want, const char* expr, int line) {
	checkEq(got, std::string(want), expr, line);
}
static void checkEq(Position got, int want, const char* expr, int line) { checkEq((long long)got, (long long)want, expr, line); }
#define EXPECT_EQ(a, b) checkEq((a), (b), #a " == " #b, __LINE__)
#define EXPECT_TRUE(a) checkEq((bool)(a), true, #a, __LINE__)
#define EXPECT_FALSE(a) checkEq((bool)(a), false, "!" #a, __LINE__)

static const char kComment = 1;

// ============================== upstream: LanguageCommentStyleTest.cpp

TEST(CommentStyleTest_TestGetNewlinePrefix) {
	SingleLine doubleSlash_{"//"};
	MultiLine cMultiLine_{"/*", " *", "*/"};
	EXPECT_EQ(doubleSlash_.getNewlinePrefixWithPadding("//Some Text"), "//");
	EXPECT_EQ(doubleSlash_.getNewlinePrefixWithPadding("// Some Text"), "// ");
	EXPECT_EQ(doubleSlash_.getNewlinePrefixWithPadding("\t    // Some Text"), "// ");
	EXPECT_EQ(cMultiLine_.getNewlinePrefixWithPadding("/* Some Text"), " * ");
	EXPECT_EQ(cMultiLine_.getNewlinePrefixWithPadding(" * Some Text"), "* ");
	EXPECT_EQ(cMultiLine_.getNewlinePrefixWithPadding("* Some Text"), "* ");
}

TEST(CommentStyleTest_TestIsCloser) {
	SingleLine doubleSlash_{"//"};
	MultiLine cMultiLine_{"/*", " *", "*/"};
	EXPECT_FALSE(doubleSlash_.isCloser("// Some Text"));
	EXPECT_FALSE(cMultiLine_.isCloser(" * Some Text"));
	EXPECT_FALSE(cMultiLine_.isCloser("/* Some Text"));
	EXPECT_TRUE(cMultiLine_.isCloser("*/ Some Text"));
	EXPECT_TRUE(cMultiLine_.isCloser("**/ Some Text"));
}

struct LanguageFixture {
	SingleLine doubleSlash{"//"};
	SingleLine tripleSlash{"///"};
	MultiLine cMultiLine{"/*", " *", "*/"};
	LanguageCommentStyle commentStyle_{{kComment}, {&tripleSlash, &doubleSlash, &cMultiLine}};
};

TEST(LanguageCommentStyleTest_TestMatchLine_SingleLine) {
	LanguageFixture f;
	EXPECT_FALSE(f.doubleSlash.matchLine("Some text"));
	EXPECT_TRUE(f.doubleSlash.matchLine("// Some text"));
}

TEST(LanguageCommentStyleTest_TestShouldAutoComment_SingleLine) {
	LanguageFixture f;
	FakeScintilla scintilla("\t// Comment line.\n\t\n\t// Comment line.");
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);

	EXPECT_TRUE(f.doubleSlash.shouldAutoComment(f.commentStyle_, scintilla, 0));
	EXPECT_FALSE(f.doubleSlash.shouldAutoComment(f.commentStyle_, scintilla, 1));
	EXPECT_FALSE(f.doubleSlash.shouldAutoComment(f.commentStyle_, scintilla, 2));
}

TEST(LanguageCommentStyleTest_TestGetNewlinePrefixWithPadding_SingleLine) {
	LanguageFixture f;
	EXPECT_EQ(f.doubleSlash.getNewlinePrefixWithPadding("\t// Comment line."), "// ");
}

TEST(LanguageCommentStyleTest_TestMatchLine_MultiLine) {
	LanguageFixture f;
	EXPECT_TRUE(f.cMultiLine.matchLine("/* Some text"));
	EXPECT_TRUE(f.cMultiLine.matchLine(" * Some text"));
}

TEST(LanguageCommentStyleTest_TestShouldAutoComment_MultiLine_True) {
	LanguageFixture f;
	FakeScintilla scintilla("\t/* Comment line.\n\t\n\t * Comment line.");
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);

	EXPECT_TRUE(f.cMultiLine.shouldAutoComment(f.commentStyle_, scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestShouldAutoComment_MultiLine_False) {
	LanguageFixture f;
	FakeScintilla scintilla("\t/* Comment line.*/\n\t\n\tNot a comment line.");
	scintilla.setStyling(0, 19, kComment);

	EXPECT_FALSE(f.cMultiLine.shouldAutoComment(f.commentStyle_, scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestGetNewlinePrefixWithPadding_MultiLine) {
	LanguageFixture f;
	EXPECT_EQ(f.cMultiLine.getNewlinePrefixWithPadding("\t/* Comment line."), " * ");
	EXPECT_EQ(f.cMultiLine.getNewlinePrefixWithPadding("\t * Comment line."), "* ");
}

TEST(LanguageCommentStyleTest_TestIsComment_NotComment) {
	LanguageFixture f;
	FakeScintilla scintilla("Some Text");
	EXPECT_FALSE(f.commentStyle_.isComment(scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestIsComment_IsComment) {
	LanguageFixture f;
	FakeScintilla scintilla("Some Text");
	scintilla.setStyling(0, 9, kComment);
	EXPECT_TRUE(f.commentStyle_.isComment(scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestIsComment_PartialComment) {
	LanguageFixture f;
	FakeScintilla scintilla("Some Text");
	scintilla.setStyling(5, 4, kComment);
	EXPECT_FALSE(f.commentStyle_.isComment(scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestIsComment_PartialComment2) {
	LanguageFixture f;
	FakeScintilla scintilla("Some Text");
	scintilla.setStyling(0, 4, kComment);
	EXPECT_FALSE(f.commentStyle_.isComment(scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestIsComment_IndentBeforeComment) {
	LanguageFixture f;
	FakeScintilla scintilla("    Some Text");
	scintilla.setStyling(4, 9, kComment);
	EXPECT_TRUE(f.commentStyle_.isComment(scintilla, 0));
}

TEST(LanguageCommentStyleTest_TestIsComment_WhitespaceAfterComment) {
	LanguageFixture f;
	FakeScintilla scintilla("Some Text   ");
	scintilla.setStyling(0, 9, kComment);
	EXPECT_TRUE(f.commentStyle_.isComment(scintilla, 0));
}

// ============================== upstream: WrapperTest.cpp

static const Column kWrapColumn = 16;

struct WrapperFixture {
	SingleLine doubleSlash{"//"};
	MultiLine cMultiLine{"/*", " *", "*/"};
	MultiLine pythonMultiLine{"\"\"\"", "", "\"\"\""};
	LanguageCommentStyle commentStyle_{{kComment}, {&doubleSlash, &cMultiLine, &pythonMultiLine}};
};

// Wraps the whole-document comment text with the given caret, as most
// upstream cases do.
static std::string wrapAll(const std::string& text, Position caret = 0, Column column = kWrapColumn) {
	WrapperFixture f;
	FakeScintilla scintilla(text);
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);
	scintilla.gotoPos(caret);
	Wrapper wrapper(scintilla, &f.commentStyle_, column);
	wrapper.wrapSelection();
	return scintilla.getText();
}

TEST(WrapperTest_TestNotComment) {
	WrapperFixture f;
	FakeScintilla scintilla("This is not a comment.");
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "This is not a comment.");
}

TEST(WrapperTest_TestNoWrap) {
	EXPECT_EQ(wrapAll("Comment"), "Comment");
}

TEST(WrapperTest_TestWrapNoFollowingLine) {
	WrapperFixture f;
	FakeScintilla scintilla("// A long comment.\r\nNot a comment.");
	scintilla.setStyling(0, 18, kComment);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "// A long\r\n// comment.\r\nNot a comment.");
}

TEST(WrapperTest_TestWrapFollowedByEmptyLine) {
	EXPECT_EQ(wrapAll("// A long comment.\r\n\r\n"), "// A long\r\n// comment.\r\n\r\n");
}

TEST(WrapperTest_TestWrapEndOfDocument) {
	EXPECT_EQ(wrapAll("// A long comment."), "// A long\r\n// comment.");
}

TEST(WrapperTest_TestWrapNoPrefix) {
	EXPECT_EQ(wrapAll("This has no prefix."), "This has no\r\nprefix.");
}

TEST(WrapperTest_TestWrapIntoNextLine) {
	EXPECT_EQ(wrapAll("// A comment with\r\n// lines."), "// A comment\r\n// with lines.");
}

TEST(WrapperTest_TestWrapMultipleLines) {
	EXPECT_EQ(wrapAll("// A comment with\r\n// two lines."), "// A comment\r\n// with two\r\n// lines.");
}

TEST(WrapperTest_TestWrapLongWord) {
	EXPECT_EQ(wrapAll("// A wordtoolongtofitononeline."), "// A\r\n// wordtoolongtofitononeline.");
}

TEST(WrapperTest_TestWrapOneLineSelection) {
	WrapperFixture f;
	FakeScintilla scintilla("// A long comment.\r\nNot a comment.");
	scintilla.setStyling(0, 18, kComment);
	scintilla.setAnchor(3);
	scintilla.gotoPos(9);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "// A long\r\n// comment.\r\nNot a comment.");
}

TEST(WrapperTest_TestWrapMultiLineSelection) {
	// First line wraps into second line, but second line does not wrap. Third
	// line needs to be wrapped.
	WrapperFixture f;
	FakeScintilla scintilla("// A long comment\r\n// line.\r\n// Another long line.");
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);
	scintilla.setAnchor(0);
	scintilla.setCurrentPos(50);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "// A long\r\n// comment line.\r\n// Another long\r\n// line.");
}

TEST(WrapperTest_TestWrapSelectionEndsOnStartOfLine) {
	// Third line is not wrapped.
	WrapperFixture f;
	FakeScintilla scintilla("// A long comment\r\n// line.\r\n// Another long line.");
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);
	scintilla.setAnchor(0);
	scintilla.setCurrentPos(29);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "// A long\r\n// comment line.\r\n// Another long line.");
}

TEST(WrapperTest_TestWrapMultipleCommentsSelection) {
	// Two comments separated by code, everything is selected.
	WrapperFixture f;
	FakeScintilla scintilla("// A long comment.\r\nNot a comment line.\r\n// Another long line.");
	scintilla.setStyling(0, 18, kComment);
	scintilla.setStyling(41, 21, kComment);
	scintilla.setAnchor(0);
	scintilla.setCurrentPos(62);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	EXPECT_EQ(scintilla.getText(), "// A long\r\n// comment.\r\nNot a comment line.\r\n// Another long\r\n// line.");
}

TEST(WrapperTest_TestWrapNextLineWithoutWhitespace) {
	EXPECT_EQ(wrapAll("// A long comment.\r\n//", 18), "// A long\r\n// comment.\r\n//");
}

static Position caretAfterWrap(const std::string& text, Position caret, bool useSetCurrentPos = false) {
	WrapperFixture f;
	FakeScintilla scintilla(text);
	scintilla.setStyling(0, scintilla.getTextLength(), kComment);
	if(useSetCurrentPos) scintilla.setCurrentPos(caret); else scintilla.gotoPos(caret);
	Wrapper wrapper(scintilla, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	return scintilla.getCurrentPos();
}

TEST(WrapperTest_TestUpdatePosition_BeforeWrap) {
	EXPECT_EQ(caretAfterWrap("// A long comment.", 9), 9);
}

TEST(WrapperTest_TestUpdatePosition_WhitespaceBeforeWrap) {
	EXPECT_EQ(caretAfterWrap("// A long  comment.", 10), 14);
}

TEST(WrapperTest_TestUpdatePosition_InWrappedText) {
	EXPECT_EQ(caretAfterWrap("// A long comment.", 13), 17);
}

TEST(WrapperTest_TestUpdatePosition_EndOfText) {
	EXPECT_EQ(caretAfterWrap("// A long comment.", 18), 22);
}

TEST(WrapperTest_TestUpdatePosition_InTrailingWhitespace) {
	EXPECT_EQ(caretAfterWrap("// A long comment. ", 19), 22);
}

TEST(WrapperTest_TestUpdatePosition_AfterWrappedTextInComment) {
	EXPECT_EQ(caretAfterWrap("// A long comment.\r\n// More.", 20, true), 27);
}

TEST(WrapperTest_TestUpdatePosition_AfterWrappedTextNoComment) {
	EXPECT_EQ(caretAfterWrap("// A long comment.\r\n\tNot a comment.", 20, true), 24);
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapFirstLine_Style1) {
	EXPECT_EQ(wrapAll("/* A long comment.\r\n*/", 0), "/* A long\r\n * comment.\r\n*/");
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapFirstLine_Style2) {
	EXPECT_EQ(wrapAll("/* A long comment.\r\n */", 0), "/* A long\r\n * comment.\r\n */");
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapFirstLine_Style3) {
	EXPECT_EQ(wrapAll("/* A long comment.\r\n**/", 0), "/* A long\r\n * comment.\r\n**/");
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapMiddleLine_Style1) {
	EXPECT_EQ(wrapAll("/*\r\n * A long comment.\r\n*/", 10), "/*\r\n * A long\r\n * comment.\r\n*/");
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapMiddleLine_Style2) {
	EXPECT_EQ(wrapAll("/*\r\n * A long comment.\r\n */", 10), "/*\r\n * A long\r\n * comment.\r\n */");
}

TEST(WrapperTest_TestWrapMultiLineComment_WrapMiddleLine_Style3) {
	EXPECT_EQ(wrapAll("/*\r\n * A long comment.\r\n**/", 10), "/*\r\n * A long\r\n * comment.\r\n**/");
}

TEST(WrapperTest_TestWrapMultiLineComment_IntoClosingLine) {
	EXPECT_EQ(wrapAll("/*\r\n * A long com ment\r\n * end */", 10), "/*\r\n * A long com\r\n * ment end */");
}

TEST(WrapperTest_TestMultiLineComment_DoubleStarContinue) {
	EXPECT_EQ(wrapAll("/*\r\n** A long comment.\r\n**/", 10), "/*\r\n** A long\r\n** comment.\r\n**/");
}

TEST(WrapperTest_TestMultiLineComment_PythonDocString) {
	EXPECT_EQ(wrapAll("\"\"\"A long comment.\r\n\"\"\"", 10), "\"\"\"A long\r\ncomment.\r\n\"\"\"");
}

TEST(WrapperTest_TestSingleLineComment_Indented) {
	EXPECT_EQ(wrapAll("    // A comment with\r\n    // two lines.", 0, kWrapColumn + 4),
	          "    // A comment\r\n    // with two\r\n    // lines.");
}

TEST(WrapperTest_TestMultiLineComment_Indented) {
	EXPECT_EQ(wrapAll("    /*\r\n     * A long comment.\r\n     */", 12, kWrapColumn + 4),
	          "    /*\r\n     * A long\r\n     * comment.\r\n     */");
}

TEST(WrapperTest_TestMultiLineComment_PythonDocString_Indented) {
	EXPECT_EQ(wrapAll("    \"\"\"A long comment.\r\n    \"\"\"", 10, kWrapColumn + 4),
	          "    \"\"\"A long\r\n    comment.\r\n    \"\"\"");
}

// ============================== macOS port

TEST(Port_LexerMapping) {
	// Objective-C has its own lexer; it uses the C comment styles.
	EXPECT_TRUE(LanguageCommentStyle::getLanguageCommentStyle(SCLEX_OBJC) != nullptr);
	EXPECT_TRUE(LanguageCommentStyle::getLanguageCommentStyle(SCLEX_OBJC) ==
	            LanguageCommentStyle::getLanguageCommentStyle(SCLEX_CPP));
	for(int lexer : {SCLEX_CPP, SCLEX_RUST, SCLEX_D, SCLEX_PYTHON, SCLEX_RUBY, SCLEX_LUA, SCLEX_PERL, SCLEX_HTML, SCLEX_XML, SCLEX_CSS}) {
		EXPECT_TRUE(LanguageCommentStyle::getLanguageCommentStyle(lexer) != nullptr);
	}
	for(int lexer : {SCLEX_NULL, SCLEX_BASH, SCLEX_SQL, SCLEX_JSON, SCLEX_PHPSCRIPT, SCLEX_YAML}) {
		EXPECT_TRUE(LanguageCommentStyle::getLanguageCommentStyle(lexer) == nullptr);
	}
}

TEST(Port_ObjCDocumentWraps) {
	FakeScintilla s("// A long comment.");
	s.lexer = SCLEX_OBJC;
	s.setStyling(0, s.getTextLength(), SCE_C_COMMENTLINE);
	EXPECT_TRUE(wrapSelection(s, kWrapColumn));
	EXPECT_EQ(s.getText(), "// A long\r\n// comment.");
	EXPECT_EQ(s.undoGroups, 1);
	EXPECT_EQ(s.undoDepth, 0);
}

TEST(Port_UnsupportedLanguageIsLeftAlone) {
	FakeScintilla s("# A long comment in a shell script.");
	s.lexer = SCLEX_BASH;
	s.setStyling(0, s.getTextLength(), 2);
	EXPECT_FALSE(wrapSelection(s, kWrapColumn));
	EXPECT_EQ(s.getText(), "# A long comment in a shell script.");
}

TEST(Port_ResolveWrapColumn) {
	EXPECT_EQ(resolveWrapColumn(0, 0), 80);      // no setting, no edge
	EXPECT_EQ(resolveWrapColumn(0, 72), 72);     // the vertical edge
	EXPECT_EQ(resolveWrapColumn(100, 72), 100);  // WrapAtColumn wins
	EXPECT_EQ(resolveWrapColumn(-5, 0), 80);
}

TEST(Port_BareContinuationLinePrefix) {
	// " *" is shorter than the continuation " *"+text; upstream read past the
	// end of the line here.
	MultiLine cMultiLine{"/*", " *", "*/"};
	EXPECT_EQ(cMultiLine.getNewlinePrefixWithPadding(" *"), "*");
	EXPECT_EQ(cMultiLine.getNewlinePrefixWithPadding("\t*"), "*");
	EXPECT_EQ(cMultiLine.getNewlinePrefixWithPadding("    **"), "**");
}

TEST(Port_LfDocument) {
	WrapperFixture f;
	FakeScintilla s("// A long comment.\n// More.");
	s.eolMode = EolMode::kLf;
	s.setStyling(0, s.getTextLength(), kComment);
	Wrapper wrapper(s, &f.commentStyle_, kWrapColumn);
	wrapper.wrapSelection();
	// "comment." joins the next line, which is then too long and wraps on.
	EXPECT_EQ(s.getText(), "// A long\n// comment.\n// More.");
}

TEST(Port_Utf8ColumnsAreCharacters) {
	// Each é is two bytes but one column; the third word starts at
	// column 15 and runs past 16.
	const std::string e5 = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
	EXPECT_EQ(wrapAll("// " + e5 + " " + e5 + " " + e5), "// " + e5 + " " + e5 + "\r\n// " + e5);
}

TEST(Port_TabIndentedComment) {
	// The tab counts as 8 columns: "\t// one two" is 8+3+3+1+3 = 18 > 16.
	EXPECT_EQ(wrapAll("\t// one two", 0), "\t// one\r\n\t// two");
}

TEST(Port_NoMergeIntoADifferentCommentStyle) {
	// A # comment followed by a """ docstring: the overflow gets its own
	// line instead of being inserted inside the docstring's quotes.
	FakeScintilla py("# A long comment.\r\n\"\"\"Doc.");
	py.lexer = SCLEX_PYTHON;
	py.setStyling(0, 17, SCE_P_COMMENTLINE);
	py.setStyling(19, 7, SCE_P_TRIPLEDOUBLE);
	EXPECT_TRUE(wrapSelection(py, kWrapColumn));
	EXPECT_EQ(py.getText(), "# A long\r\n# comment.\r\n\"\"\"Doc.");

	// A // comment followed by a /* block line.
	FakeScintilla c("// A long comment.\r\n/* block */");
	c.lexer = SCLEX_CPP;
	c.setStyling(0, c.getTextLength(), SCE_C_COMMENT);
	EXPECT_TRUE(wrapSelection(c, kWrapColumn));
	EXPECT_EQ(c.getText(), "// A long\r\n// comment.\r\n/* block */");

	// A " * " line followed by a block line without a star.
	FakeScintilla b("/*\r\n * A long comment.\r\n   more text\r\n */");
	b.lexer = SCLEX_CPP;
	b.setStyling(0, b.getTextLength(), SCE_C_COMMENT);
	b.gotoPos(6);
	EXPECT_TRUE(wrapSelection(b, kWrapColumn));
	EXPECT_EQ(b.getText(), "/*\r\n * A long\r\n * comment.\r\n   more text\r\n */");
}

TEST(Port_StillMergesIntoTheSameStyle) {
	FakeScintilla py("# A long comment.\r\n# More.");
	py.lexer = SCLEX_PYTHON;
	py.setStyling(0, py.getTextLength(), SCE_P_COMMENTLINE);
	EXPECT_TRUE(wrapSelection(py, kWrapColumn));
	EXPECT_EQ(py.getText(), "# A long\r\n# comment. More.");
}

// ---- commands (upstream CommentWrap.cpp)

static FakeScintilla cppDoc(const std::string& text) {
	FakeScintilla s(text);
	s.lexer = SCLEX_CPP;
	return s;
}

TEST(Port_AutoComment_ContinuesInsideABlock) {
	// Enter was pressed at the end of line 0; line 2 is still comment, so the
	// new line 1 is continued.
	FakeScintilla s = cppDoc("\t// first\r\n\r\n\t// third");
	s.setStyling(0, 9, SCE_C_COMMENTLINE);
	s.setStyling(13, 9, SCE_C_COMMENTLINE);
	s.gotoPos(11);
	EXPECT_TRUE(autoComment(s));
	EXPECT_EQ(s.getText(), "\t// first\r\n\t// \r\n\t// third");
	EXPECT_EQ(s.getCurrentPos(), 15);
	EXPECT_EQ(s.undoDepth, 0);
}

TEST(Port_AutoComment_SingleLineAtEndOfBlockStops) {
	// Upstream rule: a // block is only continued when more comment follows.
	FakeScintilla s = cppDoc("// last\r\n");
	s.setStyling(0, 7, SCE_C_COMMENTLINE);
	s.gotoPos(9);
	EXPECT_FALSE(autoComment(s));
	EXPECT_EQ(s.getText(), "// last\r\n");
}

TEST(Port_AutoComment_BlockCommentAtEndOfDocument) {
	// An unclosed /* at the end of the document is continued.
	FakeScintilla s = cppDoc("/* start\r\n");
	s.setStyling(0, s.getTextLength(), SCE_C_COMMENT);
	s.gotoPos(10);
	EXPECT_TRUE(autoComment(s));
	EXPECT_EQ(s.getText(), "/* start\r\n * ");
}

TEST(Port_AutoComment_AfterBareStarLine) {
	FakeScintilla s = cppDoc("/*\r\n *\r\n\r\n */");
	s.setStyling(0, s.getTextLength(), SCE_C_COMMENT);
	s.gotoPos(8);   // the new, empty line
	EXPECT_TRUE(autoComment(s));
	EXPECT_EQ(s.getText(), "/*\r\n *\r\n *\r\n */");
}

TEST(Port_AutoComment_NotAComment) {
	FakeScintilla s = cppDoc("int x;\r\n\r\n// c");
	s.setStyling(10, 4, SCE_C_COMMENTLINE);
	s.gotoPos(8);
	EXPECT_FALSE(autoComment(s));
	EXPECT_EQ(s.getText(), "int x;\r\n\r\n// c");
}

TEST(Port_InsertCommentLine_SplitsAComment) {
	FakeScintilla s = cppDoc("    // hello world");
	s.setStyling(4, 14, SCE_C_COMMENTLINE);
	s.gotoPos(12);   // after "hello"
	insertCommentLine(s);
	EXPECT_EQ(s.getText(), "    // hello\r\n    // world");
	EXPECT_EQ(s.getCurrentPos(), 21);
	EXPECT_EQ(s.newLineCalls, 0);
}

TEST(Port_InsertCommentLine_PlainNewlineOutsideComments) {
	FakeScintilla s = cppDoc("int x;");
	s.gotoPos(6);
	insertCommentLine(s);
	EXPECT_EQ(s.newLineCalls, 1);
	EXPECT_EQ(s.getText(), "int x;\r\n");
}

TEST(Port_WrapSelection_IsOneUndoStep) {
	FakeScintilla s = cppDoc("// A comment with\r\n// two lines.");
	s.setStyling(0, s.getTextLength(), SCE_C_COMMENTLINE);
	EXPECT_TRUE(wrapSelection(s, kWrapColumn));
	EXPECT_EQ(s.getText(), "// A comment\r\n// with two\r\n// lines.");
	EXPECT_EQ(s.undoGroups, 1);
	EXPECT_EQ(s.undoDepth, 0);
}

TEST(Port_WrapAtColumnZeroWouldSplitEveryWord) {
	// Why resolveWrapColumn never returns 0: this is what column 0 does.
	EXPECT_EQ(wrapAll("// one two three", 0, 0), "// one\r\n// two\r\n// three");
}

// ---- notification state machine (upstream beNotified)

static const int kInsertUser = 0x1 | 0x10;    // SC_MOD_INSERTTEXT | SC_PERFORMED_USER
static const int kStyleUser = 0x4 | 0x10;     // SC_MOD_CHANGESTYLE | SC_PERFORMED_USER
static const int kInsertUndo = 0x1 | 0x20;    // SC_MOD_INSERTTEXT | SC_PERFORMED_UNDO
static const int kDeleteUser = 0x2 | 0x10;

TEST(Trigger_StyleEvents_WrapWaitsForRestyle) {
	AutoTrigger t;
	t.setStyleEventsDelivered(true);
	t.onModified(kInsertUser);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);   // typed, not restyled yet
	t.onModified(kStyleUser);
	EXPECT_TRUE(t.onUpdateUI().autoWrap);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);   // once per insertion
}

TEST(Trigger_StyleEvents_UndoCancels) {
	AutoTrigger t;
	t.setStyleEventsDelivered(true);
	t.onModified(kInsertUser);
	t.onModified(kInsertUndo);
	t.onModified(kStyleUser);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);
}

TEST(Trigger_StyleEvents_RestyleWithoutInsert) {
	AutoTrigger t;
	t.setStyleEventsDelivered(true);
	t.onModified(kStyleUser);
	t.onModified(kDeleteUser);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);
}

TEST(Trigger_NoStyleEvents_WrapsOnNextUpdate) {
	AutoTrigger t;   // host did not accept NPPM_ADDSCNMODIFIEDFLAGS
	t.onModified(kInsertUser);
	EXPECT_TRUE(t.onUpdateUI().autoWrap);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);
	t.onModified(kInsertUndo);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);
	t.onModified(kDeleteUser);
	EXPECT_FALSE(t.onUpdateUI().autoWrap);
}

TEST(Trigger_Newline) {
	AutoTrigger t;
	t.onCharAdded('a');
	EXPECT_FALSE(t.onUpdateUI().autoComment);
	t.onCharAdded('\r');
	EXPECT_FALSE(t.onUpdateUI().autoComment);   // CR alone, like upstream
	t.onCharAdded('\n');
	EXPECT_TRUE(t.onUpdateUI().autoComment);
	EXPECT_FALSE(t.onUpdateUI().autoComment);
}

// ---- settings file

static std::string tempPath(const char* name) {
	char dir[] = "/tmp/cwtestXXXXXX";
	const char* d = mkdtemp(dir);
	return std::string(d ? d : "/tmp") + "/" + name;
}
static std::string readFile(const std::string& p) {
	std::ifstream in(p, std::ios::binary);
	std::ostringstream ss;
	ss << in.rdbuf();
	return ss.str();
}
static void writeFile(const std::string& p, const std::string& s) {
	std::ofstream(p, std::ios::binary) << s;
}

TEST(Ini_MissingFileGivesDefaults) {
	const std::string p = tempPath("Comment Wrap.ini");
	EXPECT_EQ(ini::readInt(p, "Settings", "WrapAtColumn", 0), 0);
	EXPECT_EQ(ini::readInt(p, "Settings", "EnableAutoWrap", 7), 7);
	EXPECT_FALSE(ini::hasKey(p, "Settings", "WrapAtColumn"));
}

TEST(Ini_CreatesFile) {
	const std::string p = tempPath("Comment Wrap.ini");
	EXPECT_TRUE(ini::writeInt(p, "Settings", "ContinueComments", 1));
	EXPECT_TRUE(ini::writeInt(p, "Settings", "EnableAutoWrap", 0));
	EXPECT_EQ(readFile(p), "[Settings]\nContinueComments=1\nEnableAutoWrap=0\n");
	EXPECT_EQ(ini::readInt(p, "Settings", "ContinueComments", 0), 1);
}

TEST(Ini_WindowsFileIsPreserved) {
	// A file written on Windows: BOM, CRLF, other sections, odd spacing.
	const std::string p = tempPath("Comment Wrap.ini");
	writeFile(p, "\xEF\xBB\xBF[Other]\r\nWrapAtColumn=5\r\n[settings]\r\n; note\r\nwrapatcolumn = 72 \r\nEnableAutoWrap=1\r\n");
	EXPECT_EQ(ini::readInt(p, "Settings", "WrapAtColumn", 0), 72);
	EXPECT_EQ(ini::readInt(p, "Settings", "EnableAutoWrap", 0), 1);
	EXPECT_TRUE(ini::writeInt(p, "Settings", "EnableAutoWrap", 0));
	EXPECT_TRUE(ini::writeInt(p, "Settings", "ContinueComments", 1));
	EXPECT_EQ(readFile(p), "[Other]\r\nWrapAtColumn=5\r\n[settings]\r\n; note\r\nwrapatcolumn = 72 \r\nEnableAutoWrap=0\r\nContinueComments=1\r\n");
	EXPECT_EQ(ini::readInt(p, "Other", "WrapAtColumn", 0), 5);
}

TEST(Ini_ValuesLikeGetPrivateProfileInt) {
	const std::string p = tempPath("Comment Wrap.ini");
	writeFile(p, "[Settings]\nA=-3\nB=abc\nC=88 columns\nD=");
	EXPECT_EQ(ini::readInt(p, "Settings", "A", 9), 0);
	EXPECT_EQ(ini::readInt(p, "Settings", "B", 9), 9);
	EXPECT_EQ(ini::readInt(p, "Settings", "C", 9), 88);
	EXPECT_EQ(ini::readInt(p, "Settings", "D", 9), 9);
	EXPECT_TRUE(ini::writeInt(p, "Settings", "E", 1));   // last line had no newline
	EXPECT_EQ(readFile(p), "[Settings]\nA=-3\nB=abc\nC=88 columns\nD=\nE=1\n");
}

TEST(Ini_AddsSectionToOtherContent) {
	const std::string p = tempPath("Comment Wrap.ini");
	writeFile(p, "[Other]\nX=1");
	EXPECT_TRUE(ini::writeInt(p, "Settings", "WrapAtColumn", 0));
	EXPECT_EQ(readFile(p), "[Other]\nX=1\n[Settings]\nWrapAtColumn=0\n");
}

// ------------------------------------------------------------------ main
int main() {
	for(auto& [name, fn] : tests()) {
		g_test = name;
		const int before = g_fails;
		fn();
		std::printf("%s %s\n", g_fails == before ? "PASS" : "FAIL", name);
	}
	std::printf("\n%zu tests, %d checks, %d failures\n", tests().size(), g_checks, g_fails);
	return g_fails == 0 ? 0 : 1;
}
