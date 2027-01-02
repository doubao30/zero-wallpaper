#pragma once

#include <cstdint>
#include <string>
#include "http.h"

namespace zw {

struct UpdateInfo {
    bool checkOk = false;
    bool available = false;
    std::wstring version;
    std::wstring tag;
    std::wstring notes;
    std::wstring assetName;
    std::wstring assetUrl;          // 首选下载地址（Gitee）
    std::wstring assetUrlFallback;  // 备用下载地址（GitHub）
    std::wstring assetSha256;       // 可选：安装包 SHA-256
    uint64_t assetSize = 0;
    std::wstring error;
};

UpdateInfo checkForUpdates();
bool downloadUpdate(const UpdateInfo& info,
                    const std::wstring& destPath,
                    ProgressFn progress,
                    std::wstring& error);

} // namespace zw
