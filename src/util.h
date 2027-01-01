#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zw {

std::wstring utf8ToWide(const std::string& s);
std::string wideToUtf8(const std::wstring& s);

std::wstring trim(const std::wstring& s);
std::wstring toLower(std::wstring s);
bool startsWith(const std::wstring& s, const std::wstring& prefix);
bool endsWithNoCase(const std::wstring& s, const std::wstring& suffix);

std::wstring joinPath(const std::wstring& a, const std::wstring& b);
std::wstring fileNameOf(const std::wstring& path);
std::wstring fileExtLower(const std::wstring& path);
std::wstring getExePath();
std::wstring getExeDir();
std::wstring getRoamingDir();
std::wstring getLocalDir();
std::wstring getCacheDir();
std::wstring getTempDir();

bool ensureDir(const std::wstring& path);
bool fileExists(const std::wstring& path);
bool readFileBytes(const std::wstring& path, std::vector<uint8_t>& out);
bool writeFileBytes(const std::wstring& path, const void* data, size_t size);
bool readFileUtf8(const std::wstring& path, std::string& out);
bool writeFileUtf8(const std::wstring& path, const std::string& data);

std::wstring format(const wchar_t* fmt, ...);
std::wstring nowDateKey();
std::wstring nowFileStamp();
std::wstring nowDisplayTime();
std::wstring prettyTimeForDisplay(const std::wstring& compact); // e.g. 20270101 183012 -> 2027-01-01 18:30

int compareVersion(const std::wstring& a, const std::wstring& b);
std::wstring stripHtml(const std::wstring& html);
std::wstring markdownToPlain(const std::wstring& md);
std::wstring ellipsizeMiddle(const std::wstring& text, size_t maxChars);
std::string urlEncode(const std::wstring& s);

} // namespace zw
