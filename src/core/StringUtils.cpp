#include "StringUtils.h"

#include <cstddef>
#include <string>
#include <string_view>


bool startsWith(std::string_view text, const std::string_view prefix) {
	return text.starts_with(prefix);
}

// Returns an iterator to the first non-whitespace character in the given line.
static std::string_view::const_iterator findEndOfIndent(const std::string_view line) {
	return skipWhitespace(line.begin(), line.end());
}

// Returns an iterator to the last non-whitespace character in the given line.
static std::string_view::const_iterator findEndOfLine(const std::string_view line) {
	return skipWhitespace(line.rbegin(), line.rend()).base();
}

std::string_view stripLeadingWhitespace(const std::string_view line) {
	return subStr(findEndOfIndent(line), line.end());
}

std::string_view stripTrailingWhitespace(const std::string_view line) {
	return subStr(line.begin(), findEndOfLine(line));
}

std::string_view getLineIndent(const std::string_view line) {
	return subStr(line.begin(), findEndOfIndent(line));
}
