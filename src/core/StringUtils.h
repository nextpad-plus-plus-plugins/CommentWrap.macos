#ifndef STRING_UTIL_H
#define STRING_UTIL_H

#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>

// The subset of upstream Utils/StringUtils.h that Comment Wrap uses.

inline bool isWhitespace(const char c) {
	return c == ' ' || c == '\t';
}

inline bool isNewline(const char c) {
	return c == '\r' || c == '\n';
}

inline bool isNullChar(const char c) {
	return c == '\0';
}

// Returns a new sub-string_view from the given iterators.
template<typename Iter>
std::basic_string_view<typename std::iterator_traits<Iter>::value_type>
subStr(Iter first, Iter last) {
	using View = std::basic_string_view<typename std::iterator_traits<Iter>::value_type>;
	if(first == last) {
		return View();
	}
	return View(&*first, std::distance(first, last));
}

template <typename Iter>
Iter skipWord(Iter iter, Iter end) {
	for(; iter < end && !isWhitespace(*iter); ++iter);
	return iter;
}

template <typename Iter>
Iter skipWhitespace(Iter iter, Iter end) {
	for(; iter < end && isWhitespace(*iter); ++iter);
	return iter;
}

bool startsWith(std::string_view text, std::string_view prefix);

// Returns a view of the given line without any leading whitespace.
std::string_view stripLeadingWhitespace(std::string_view line);

// Returns a view of the given line without any trailing whitespace.
std::string_view stripTrailingWhitespace(std::string_view line);

// Returns a view of the leading white space in the given line.
std::string_view getLineIndent(std::string_view line);

#endif  // STRING_UTIL_H
