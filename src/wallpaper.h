#pragma once

#include <string>
#include "http.h"

namespace zw {

struct ChangeResult {
    bool ok = false;
    std::wstring error;
    std::wstring localPath;
    std::wstring title;
    std::wstring sourceName;
    std::wstring resolution;
    std::wstring credit;
    std::wstring fileStamp;
};

bool getImageSize(const std::wstring& path, int& width, int& height);
bool applyWallpaper(const std::wstring& path, std::wstring& error);
ChangeResult performWallpaperChange(int source, ProgressFn progress);
std::wstring getCacheDirForWallpapers();
void pruneOldWallpapers(const std::wstring& keepPath);

} // namespace zw
