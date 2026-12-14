#include "IniSettings.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string_view>
#include <vector>

namespace ini {
namespace {

std::string_view trim(std::string_view s) {
	while(!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
	while(!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
	return s;
}

bool equalsNoCase(std::string_view a, std::string_view b) {
	if(a.size() != b.size()) return false;
	for(size_t i = 0; i < a.size(); ++i) {
		if(std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
	}
	return true;
}

// Each line keeps its own terminator ("\n", "\r\n" or none at end of file).
std::vector<std::string> readLines(const std::string& path) {
	std::vector<std::string> lines;
	std::ifstream in(path, std::ios::binary);
	if(!in) return lines;
	std::ostringstream ss;
	ss << in.rdbuf();
	const std::string text = ss.str();
	size_t start = 0;
	while(start < text.size()) {
		size_t nl = text.find('\n', start);
		size_t end = nl == std::string::npos ? text.size() : nl + 1;
		lines.push_back(text.substr(start, end - start));
		start = end;
	}
	// A UTF-8 BOM would hide the first section header.
	if(!lines.empty() && lines[0].starts_with("\xEF\xBB\xBF")) lines[0].erase(0, 3);
	return lines;
}

std::string_view body(const std::string& line) {
	std::string_view v(line);
	while(!v.empty() && (v.back() == '\n' || v.back() == '\r')) v.remove_suffix(1);
	return v;
}

std::optional<std::string_view> sectionName(std::string_view line) {
	line = trim(line);
	if(line.size() >= 2 && line.front() == '[' && line.back() == ']') {
		return trim(line.substr(1, line.size() - 2));
	}
	return std::nullopt;
}

// If line is "key = value", returns the trimmed key and value.
bool splitKeyValue(std::string_view line, std::string_view& key, std::string_view& value) {
	const std::string_view t = trim(line);
	if(t.empty() || t.front() == ';' || t.front() == '#') return false;
	const size_t eq = line.find('=');
	if(eq == std::string_view::npos) return false;
	key = trim(line.substr(0, eq));
	value = trim(line.substr(eq + 1));
	return true;
}

// Index of the key's line within the section, or -1. sectionEnd receives the
// index just past the section's last key line (or -1 if the section is
// missing).
long findKey(const std::vector<std::string>& lines, const std::string& section, const std::string& key, long& sectionEnd) {
	bool inSection = false;
	sectionEnd = -1;
	for(size_t i = 0; i < lines.size(); ++i) {
		const std::string_view line = body(lines[i]);
		if(const auto name = sectionName(line)) {
			inSection = equalsNoCase(*name, section);
			if(inSection) sectionEnd = static_cast<long>(i) + 1;
			continue;
		}
		if(!inSection) continue;
		std::string_view k, v;
		if(splitKeyValue(line, k, v)) {
			sectionEnd = static_cast<long>(i) + 1;
			if(equalsNoCase(k, key)) return static_cast<long>(i);
		}
	}
	return -1;
}

std::string eolOf(const std::vector<std::string>& lines) {
	for(const auto& l : lines) {
		if(l.size() >= 2 && l[l.size() - 2] == '\r' && l.back() == '\n') return "\r\n";
		if(!l.empty() && l.back() == '\n') return "\n";
	}
	return "\n";
}

}  // namespace


int readInt(const std::string& path, const std::string& section, const std::string& key, int def) {
	const std::vector<std::string> lines = readLines(path);
	long sectionEnd;
	const long i = findKey(lines, section, key, sectionEnd);
	if(i < 0) return def;
	std::string_view k, v;
	splitKeyValue(body(lines[static_cast<size_t>(i)]), k, v);
	const std::string value(v);
	char* end = nullptr;
	const long n = std::strtol(value.c_str(), &end, 10);
	if(end == value.c_str()) return def;
	if(n < 0) return 0;
	return n > 0x7fffffff ? 0x7fffffff : static_cast<int>(n);
}

bool hasKey(const std::string& path, const std::string& section, const std::string& key) {
	long sectionEnd;
	return findKey(readLines(path), section, key, sectionEnd) >= 0;
}

bool writeInt(const std::string& path, const std::string& section, const std::string& key, int value) {
	std::vector<std::string> lines = readLines(path);
	const std::string eol = eolOf(lines);
	const std::string entry = key + "=" + std::to_string(value);

	long sectionEnd;
	const long i = findKey(lines, section, key, sectionEnd);
	if(i >= 0) {
		std::string& line = lines[static_cast<size_t>(i)];
		const std::string_view b = body(line);
		const std::string terminator = line.substr(b.size());
		line = entry + terminator;
	} else {
		if(!lines.empty() && body(lines.back()).size() == lines.back().size()) {
			lines.back() += eol;  // the last line had no terminator
		}
		if(sectionEnd < 0) {
			lines.push_back("[" + section + "]" + eol);
			sectionEnd = static_cast<long>(lines.size());
		}
		lines.insert(lines.begin() + sectionEnd, entry + eol);
	}

	// Write a sibling file and rename it over the original, so a failed write
	// never leaves a truncated settings file behind.
	const std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if(!out) return false;
		for(const auto& l : lines) out << l;
		if(!out.good()) return false;
	}
	return std::rename(tmp.c_str(), path.c_str()) == 0;
}

}  // namespace ini
