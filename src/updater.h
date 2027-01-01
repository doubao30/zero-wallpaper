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
    std::wstring assetUrl;
    uint64_t assetSize = 0;
    std::wstring error;
};

UpdateInfo checkForUpdates();
bool downloadUpdate(const UpdateInfo& info,
                    const std::wstring& destPath,
                    ProgressFn progress,
                    std::wstring& error);

} // namespace zw
