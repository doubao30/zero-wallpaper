#include "settings.h"
#include "util.h"
#include "version.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <map>
#include <string>

namespace zw {

static std::wstring settingsPath() {
    return joinPath(getRoamingDir(), L"settings.ini");
}

static std::wstring escapeValue(const std::wstring& v) {
    std::wstring out;
    for (wchar_t c : v) {
        if (c == L'\n') out += L"\\n";
        else if (c == L'\r') continue;
        else if (c == L'\\') out += L"\\\\";
        else out.push_back(c);
    }
    return out;
}

static std::wstring unescapeValue(const std::wstring& v) {
    std::wstring out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == L'\\' && i + 1 < v.size()) {
            wchar_t n = v[++i];
            if (n == L'n') out.push_back(L'\n');
            else if (n == L'\\') out.push_back(L'\\');
            else out.push_back(n);
        } else {
            out.push_back(v[i]);
        }
    }
    return out;
}

void loadSettings(Settings& s) {
    s = Settings{};
    std::string text;
    if (!readFileUtf8(settingsPath(), text)) return;
    std::wstring content = utf8ToWide(text);
    int loadedVersion = 0;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find(L'\n', pos);
        if (end == std::wstring::npos) end = content.size();
        std::wstring line = content.substr(pos, end - pos);
        while (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t eq = line.find(L'=');
        if (eq != std::wstring::npos) {
            std::wstring key = trim(line.substr(0, eq));
            std::wstring val = unescapeValue(line.substr(eq + 1));
            if (key == L"source") {
                try { s.source = std::stoi(val); } catch (...) {}
            } else if (key == L"daily") s.daily = val == L"1" || val == L"true";
            else if (key == L"autostart") s.autostart = val == L"1" || val == L"true";
            else if (key == L"show_tray") s.showTray = val == L"1" || val == L"true";
            else if (key == L"settings_version") {
                try { s.settingsVersion = std::stoi(val); loadedVersion = s.settingsVersion; } catch (...) {}
            }
            else if (key == L"last_change_day") s.lastChangeDay = val;
            else if (key == L"last_update_check_day") s.lastUpdateCheckDay = val;
            else if (key == L"current_image") s.currentImage = val;
            else if (key == L"current_title") s.currentTitle = val;
            else if (key == L"current_source") s.currentSource = val;
            else if (key == L"current_resolution") s.currentResolution = val;
            else if (key == L"current_time") s.currentTime = val;
            else if (key == L"current_credit") s.currentCredit = val;
        }
        pos = end + 1;
    }
    if (s.source < 0 || s.source > 2) s.source = 0;
    if (loadedVersion < 110) {
        // v1.1.0 首次启动：按新的默认设置打开“自动化”三项；之后用户关闭仍会被记住。
        s.daily = true;
        s.autostart = true;
        s.showTray = true;
        s.settingsVersion = 110;
        saveSettings(s);
        syncAutostart(s);
    }
}

void saveSettings(const Settings& s) {
    std::wstring text;
    auto add = [&](const wchar_t* k, const std::wstring& v) {
        text += k;
        text += L"=";
        text += escapeValue(v);
        text += L"\r\n";
    };
    add(L"source", std::to_wstring(s.source));
    add(L"daily", s.daily ? L"1" : L"0");
    add(L"autostart", s.autostart ? L"1" : L"0");
    add(L"show_tray", s.showTray ? L"1" : L"0");
    add(L"settings_version", std::to_wstring(s.settingsVersion));
    add(L"last_change_day", s.lastChangeDay);
    add(L"last_update_check_day", s.lastUpdateCheckDay);
    add(L"current_image", s.currentImage);
    add(L"current_title", s.currentTitle);
    add(L"current_source", s.currentSource);
    add(L"current_resolution", s.currentResolution);
    add(L"current_time", s.currentTime);
    add(L"current_credit", s.currentCredit);
    writeFileUtf8(settingsPath(), wideToUtf8(text));
}

static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunValue = L"zero wallpaper";

static std::wstring autostartCommand() {
    return L"\"" + getExePath() + L"\" --autostart";
}

void syncAutostart(const Settings& s, bool forceRemove) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        if (forceRemove || !s.autostart) return;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
            return;
    }
    if (forceRemove || !s.autostart) {
        RegDeleteValueW(hKey, kRunValue);
    } else {
        std::wstring cmd = autostartCommand();
        RegSetValueExW(hKey, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                       static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(hKey);
}

bool autostartRegistryPresent() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) return false;
    wchar_t buf[2048]{};
    DWORD len = sizeof(buf);
    DWORD type = 0;
    bool present = RegQueryValueExW(hKey, kRunValue, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &len) == ERROR_SUCCESS;
    RegCloseKey(hKey);
    return present;
}

} // namespace zw
