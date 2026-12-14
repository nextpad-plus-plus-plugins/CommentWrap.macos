#ifndef SCINTILLA_TYPES_H
#define SCINTILLA_TYPES_H

#include <cstdint>

// Upstream wraps these in strong-alias types built on Boost.Preprocessor.
// The port uses the plain integer types Scintilla itself uses; the algorithm
// and its arithmetic are unchanged.
using Position = intptr_t;
using LineNumber = intptr_t;
using Column = intptr_t;
using Lexer = intptr_t;

// Values match SC_EOL_CRLF, SC_EOL_CR and SC_EOL_LF.
enum class EolMode {
	kCrlf = 0,
	kCr = 1,
	kLf = 2,
};

struct StyledChar {
	char c;
	char style;

	operator char() const {
		return c;
	}
};

#endif  // SCINTILLA_TYPES_H
