#pragma once

#include <string>

namespace zw {

struct Settings {
    int source = 0;                 // 0 Bing, 1 Windows Spotlight, 2 NASA APOD
    bool daily = true;              // 每天自动更换
    bool autostart = true;          // 开机自启（默认开启）
    bool showTray = true;           // 显示托盘图标（默认开启）
    int settingsVersion = 110;      // 设置结构版本，用于默认值迁移

    std::wstring lastChangeDay;     // YYYYMMDD
    std::wstring lastUpdateCheckDay; // YYYYMMDD
    std::wstring currentImage;
    std::wstring currentTitle;
    std::wstring currentSource;
    std::wstring currentResolution;
    std::wstring currentTime;
    std::wstring currentCredit;
};

void loadSettings(Settings& s);
void saveSettings(const Settings& s);
void syncAutostart(const Settings& s, bool forceRemove = false);
bool autostartRegistryPresent();

} // namespace zw
