#ifndef INI_SETTINGS_H
#define INI_SETTINGS_H

#include <string>

// Minimal stand-in for the Win32 GetPrivateProfileInt /
// WritePrivateProfileString calls upstream uses, so "Comment Wrap.ini" keeps
// the Windows format:
//
//     [Settings]
//     ContinueComments=1
//     EnableAutoWrap=0
//     WrapAtColumn=0
//
// Section and key names match case-insensitively. Writing rewrites only the
// one key and leaves every other line (comments, other keys, line endings)
// as it was.
namespace ini {

// The leading integer of the value; def if the key is missing or not a
// number. Negative values read as 0, as with GetPrivateProfileInt.
int readInt(const std::string& path, const std::string& section, const std::string& key, int def);

bool hasKey(const std::string& path, const std::string& section, const std::string& key);

// Creates the file and the section if needed. Returns false if the file
// could not be written.
bool writeInt(const std::string& path, const std::string& section, const std::string& key, int value);

}  // namespace ini

#endif  // INI_SETTINGS_H
