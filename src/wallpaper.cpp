#include "wallpaper.h"
#include "sources.h"
#include "util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wtypes.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdio>

namespace zw {

std::wstring getCacheDirForWallpapers() {
    std::wstring dir = getCacheDir();
    ensureDir(dir);
    return dir;
}

bool getImageSize(const std::wstring& path, int& width, int& height) {
    width = height = 0;
    Gdiplus::Image img(path.c_str());
    if (img.GetLastStatus() != Gdiplus::Ok) return false;
    width = static_cast<int>(img.GetWidth());
    height = static_cast<int>(img.GetHeight());
    return width > 0 && height > 0;
}

bool applyWallpaper(const std::wstring& path, std::wstring& error) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD quality = 100;
        RegSetValueExW(hKey, L"JPEGImportQuality", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&quality), sizeof(quality));
        const wchar_t* style = L"10";
        RegSetValueExW(hKey, L"WallpaperStyle", 0, REG_SZ, reinterpret_cast<const BYTE*>(style),
                       static_cast<DWORD>((wcslen(style) + 1) * sizeof(wchar_t)));
        const wchar_t* tile = L"0";
        RegSetValueExW(hKey, L"TileWallpaper", 0, REG_SZ, reinterpret_cast<const BYTE*>(tile),
                       static_cast<DWORD>((wcslen(tile) + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }

    std::wstring mutablePath = path;
    if (!SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, mutablePath.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
        error = format(L"设置壁纸失败（错误 %lu）", GetLastError());
        return false;
    }
    return true;
}

static void pruneOldWallpapers(const std::wstring& dir, const std::wstring& keepPath) {
    struct Item { std::wstring path; FILETIME ft; };
    std::vector<Item> items;
    WIN32_FIND_DATAW fd{};
    std::wstring pattern = joinPath(dir, L"*");
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring path = joinPath(dir, fd.cFileName);
        if (_wcsicmp(path.c_str(), keepPath.c_str()) == 0) continue;
        items.push_back({path, fd.ftLastWriteTime});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return CompareFileTime(&a.ft, &b.ft) < 0;
    });
    const size_t keep = 60;
    while (items.size() > keep) {
        DeleteFileW(items.front().path.c_str());
        items.erase(items.begin());
    }
}

ChangeResult performWallpaperChange(int source, ProgressFn progress) {
    ChangeResult res;
    std::vector<WallpaperCandidate> candidates;
    std::wstring error;
    if (!fetchCandidates(source, candidates, error) || candidates.empty()) {
        res.error = error.empty() ? L"无法获取壁纸信息" : error;
        return res;
    }

    std::wstring lastError= L"下载壁纸失败";
    int timeoutMs = (source == 1) ? 15000 : 60000;
    for (const auto& cand : candidates) {
        if (progress) progress(0, 0);
        std::vector<uint8_t> bytes;
        if (cand.localFile) {
            std::vector<uint8_t> localBytes;
            if (!readFileBytes(cand.localPath, localBytes) || localBytes.size() < 150u * 1024u) {
                lastError = L"读取 Windows 聚焦本地图片失败";
                continue;
            }
            bytes.swap(localBytes);
            if (progress) progress(bytes.size(), bytes.size());
        } else {
            std::wstring downloadError;
            if (!httpGet(cand.imageUrl, bytes, downloadError, L"", progress, timeoutMs, 180u * 1024u * 1024u)) {
                lastError = L"下载壁纸失败：" + downloadError;
                continue;
            }
            if (bytes.size() < 150u * 1024u) {
                lastError = L"下载到的图片过小，可能不是原图";
                continue;
            }
        }

        std::wstring ext = cand.localFile ? L".jpg" : fileExtLower(cand.imageUrl);
        if (ext != L".png") ext = L".jpg";
        if (ext == L".jpg" || ext == L".jpeg") ext = L".jpg";
        std::wstring dir = getCacheDirForWallpapers();
        std::wstring stamp = nowFileStamp();
        std::wstring dest = joinPath(dir, cand.fileKey + L"_" + stamp + ext);
        if (!writeFileBytes(dest, bytes.data(), bytes.size())) {
            res.error = L"无法保存壁纸原图";
            return res;
        }

        int w = 0, h = 0;
        if (!getImageSize(dest, w, h)) {
            DeleteFileW(dest.c_str());
            lastError = L"下载的文件不是有效图片";
            continue;
        }
        if (w < cand.minWidth || h < cand.minHeight || w <= h) {
            DeleteFileW(dest.c_str());
            lastError = (cand.minWidth >= 3840)
                ? format(L"图片分辨率不足 4K（实际 %d×%d）", w, h)
                : format(L"原图分辨率过低（实际 %d×%d，至少需 %d×%d）", w, h, cand.minWidth, cand.minHeight);
            continue;
        }

        if (!applyWallpaper(dest, error)) {
            res.error = error;
            return res;
        }

        pruneOldWallpapers(dir, dest);
        res.ok = true;
        res.localPath = dest;
        res.title = cand.title;
        res.sourceName = cand.sourceName;
        res.resolution = format(L"%d×%d", w, h);
        res.credit = cand.credit;
        res.fileStamp = stamp;
        return res;
    }
    res.error = lastError;
    return res;
}

void pruneOldWallpapers(const std::wstring& keepPath) {
    size_t pos = keepPath.find_last_of(L"\\/");
    if (pos != std::wstring::npos) pruneOldWallpapers(keepPath.substr(0, pos), keepPath);
}

} // namespace zw
