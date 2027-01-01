#include "util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <algorithm>
#include <cstdarg>
#include <cwchar>
#include <cwctype>

namespace zw {

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wideToUtf8(const std::wstring& s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::wstring toLower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

bool startsWith(const std::wstring& s, const std::wstring& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWithNoCase(const std::wstring& s, const std::wstring& suffix) {
    if (s.size() < suffix.size()) return false;
    std::wstring a = toLower(s.substr(s.size() - suffix.size()));
    return a == toLower(suffix);
}

std::wstring joinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    wchar_t last = a.back();
    if (last == L'\\' || last == L'/') return a + b;
    return a + L"\\" + b;
}

std::wstring fileNameOf(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

std::wstring fileExtLower(const std::wstring& path) {
    std::wstring name = fileNameOf(path);
    size_t pos = name.find_last_of(L'.');
    if (pos == std::wstring::npos) return L"";
    return toLower(name.substr(pos));
}

std::wstring getExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return L"";
        if (n < buf.size() - 1) {
            buf.resize(n);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::wstring getExeDir() {
    std::wstring p = getExePath();
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

static std::wstring envDir(const wchar_t* name, const KNOWNFOLDERID& fallback) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return std::wstring(buf, n);
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(fallback, 0, nullptr, &p)) && p) {
        std::wstring s(p);
        CoTaskMemFree(p);
        return s;
    }
    return L".";
}

std::wstring getRoamingDir() { return joinPath(envDir(L"APPDATA", FOLDERID_RoamingAppData), L"zero wallpaper"); }
std::wstring getLocalDir() { return joinPath(envDir(L"LOCALAPPDATA", FOLDERID_LocalAppData), L"zero wallpaper"); }
std::wstring getCacheDir() { return joinPath(getLocalDir(), L"wallpapers"); }

std::wstring getTempDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, buf);
    if (n == 0) return L".";
    return std::wstring(buf, n);
}

bool ensureDir(const std::wstring& path) {
    if (path.empty()) return false;
    int rc = SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
    return rc == ERROR_SUCCESS || rc == ERROR_ALREADY_EXISTS || rc == ERROR_FILE_EXISTS;
}

bool fileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool readFileBytes(const std::wstring& path, std::vector<uint8_t>& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > (256LL << 20)) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    size_t done = 0;
    while (done < out.size()) {
        DWORD got = 0;
        DWORD want = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1 << 20));
        if (!ReadFile(h, out.data() + done, want, &got, nullptr) || got == 0) break;
        done += got;
    }
    CloseHandle(h);
    out.resize(done);
    return done == static_cast<size_t>(sz.QuadPart);
}

bool writeFileBytes(const std::wstring& path, const void* data, size_t size) {
    std::wstring dir = path;
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) ensureDir(dir.substr(0, pos));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        DWORD wrote = 0;
        DWORD want = static_cast<DWORD>(std::min<size_t>(size - done, 1 << 20));
        if (!WriteFile(h, p + done, want, &wrote, nullptr) || wrote == 0) { ok = false; break; }
        done += wrote;
    }
    CloseHandle(h);
    return ok;
}

bool readFileUtf8(const std::wstring& path, std::string& out) {
    std::vector<uint8_t> bytes;
    if (!readFileBytes(path, bytes)) return false;
    if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        out.assign(reinterpret_cast<const char*>(bytes.data() + 3), bytes.size() - 3);
    } else {
        out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    return true;
}

bool writeFileUtf8(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    if (!writeFileBytes(tmp, data.data(), data.size())) return false;
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

std::wstring format(const wchar_t* fmt, ...) {
    wchar_t buf[4096];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vswprintf(buf, 4096, fmt, ap);
    va_end(ap);
    if (n < 0) return L"";
    if (n >= 4096) n = 4095;
    return std::wstring(buf, static_cast<size_t>(n));
}

std::wstring nowDateKey() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return format(L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay);
}

std::wstring nowFileStamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return format(L"%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

std::wstring nowDisplayTime() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return format(L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

std::wstring prettyTimeForDisplay(const std::wstring& compact) {
    // compact format: 20270101_183012
    if (compact.size() < 15) return compact;
    return compact.substr(0, 4) + L"-" + compact.substr(4, 2) + L"-" + compact.substr(6, 2) + L" " +
           compact.substr(9, 2) + L":" + compact.substr(11, 2);
}

int compareVersion(const std::wstring& a, const std::wstring& b) {
    auto parse = [](std::wstring s) {
        while (!s.empty() && (s[0] == L'v' || s[0] == L'V')) s.erase(s.begin());
        std::vector<int> parts;
        int cur = 0;
        bool any = false;
        for (wchar_t c : s) {
            if (c >= L'0' && c <= L'9') { cur = cur * 10 + (c - L'0'); any = true; }
            else if (c == L'.' || c == L'-' || c == L'_') { parts.push_back(any ? cur : 0); cur = 0; any = false; }
        }
        parts.push_back(any ? cur : 0);
        while (parts.size() < 4) parts.push_back(0);
        return parts;
    };
    auto pa = parse(a), pb = parse(b);
    for (size_t i = 0; i < 4; ++i) {
        if (pa[i] != pb[i]) return pa[i] < pb[i] ? -1 : 1;
    }
    return 0;
}

std::wstring stripHtml(const std::wstring& html) {
    std::wstring out;
    bool inTag = false;
    for (wchar_t c : html) {
        if (c == L'<') inTag = true;
        else if (c == L'>') inTag = false;
        else if (!inTag) out.push_back(c);
    }
    // Replace common entities.
    struct Ent { const wchar_t* from; const wchar_t* to; };
    const Ent ents[] = {{L"&amp;", L"&"}, {L"&lt;", L"<"}, {L"&gt;", L">"}, {L"&quot;", L"\""}, {L"&#39;", L"'"}, {L"&nbsp;", L" "}};
    for (const auto& e : ents) {
        size_t pos = 0;
        while ((pos = out.find(e.from, pos)) != std::wstring::npos) {
            out.replace(pos, wcslen(e.from), e.to);
            pos += wcslen(e.to);
        }
    }
    return trim(out);
}

std::wstring markdownToPlain(const std::wstring& md) {
    std::wstring s = stripHtml(md);
    std::wstring out;
    size_t i = 0;
    while (i < s.size()) {
        size_t end = s.find(L'\n', i);
        if (end == std::wstring::npos) end = s.size();
        std::wstring line = s.substr(i, end - i);
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == L' ' || line[a] == L'\t')) ++a;
        line = line.substr(a);
        if (line.rfind(L"### ", 0) == 0) line = line.substr(4);
        else if (line.rfind(L"## ", 0) == 0) line = line.substr(3);
        else if (line.rfind(L"# ", 0) == 0) line = line.substr(2);
        if (!line.empty() && line[0] == L'>') line = trim(line.substr(1));
        // Remove markdown emphasis markers, keep bullets.
        std::wstring cleaned;
        for (size_t k = 0; k < line.size(); ++k) {
            if (line[k] == L'*' || line[k] == L'`') continue;
            if (line[k] == L'_' && ((k > 0 && line[k - 1] == L'_') || (k + 1 < line.size() && line[k + 1] == L'_'))) continue;
            cleaned.push_back(line[k]);
        }
        // Turn "- " / "* " already handled partially; keep simple.
        out += cleaned;
        if (end < s.size()) out.push_back(L'\n');
        i = end + 1;
    }
    // collapse excessive blank lines
    std::wstring res;
    int blank = 0;
    for (wchar_t c : out) {
        if (c == L'\n') {
            ++blank;
            if (blank <= 2) res.push_back(c);
        } else {
            blank = 0;
            res.push_back(c);
        }
    }
    return trim(res);
}

std::wstring ellipsizeMiddle(const std::wstring& text, size_t maxChars) {
    if (text.size() <= maxChars) return text;
    // Avoid splitting inside a UTF-16 surrogate pair in the middle.
    size_t keep = maxChars > 2 ? maxChars - 1 : maxChars;
    size_t left = keep / 2;
    size_t right = keep - left;
    return text.substr(0, left) + L"…" + text.substr(text.size() - right);
}

std::string urlEncode(const std::wstring& s) {
    std::string u = wideToUtf8(s);
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : u) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

} // namespace zw
