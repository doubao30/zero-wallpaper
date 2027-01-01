#include "sources.h"
#include "http.h"
#include "json.h"
#include "util.h"
#include "wallpaper.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <ctime>

namespace zw {

const std::vector<SourceInfo>& sourceList() {
    static const std::vector<SourceInfo> list = {
        {0, L"必应每日壁纸", L"微软必应每日一图 · 4K 原图", L"bing"},
        {1, L"Windows 聚焦", L"微软系统聚焦壁纸 · 本地 4K 原图", L"spotlight"},
        {2, L"NASA 每日天文图", L"NASA 每日原图 · 不压缩（分辨率随原图）", L"nasa"},
    };
    return list;
}

const SourceInfo* sourceById(int id) {
    for (const auto& s : sourceList()) if (s.id == id) return &s;
    return nullptr;
}

static bool fetchBing(std::vector<WallpaperCandidate>& out, std::wstring& error) {
    std::string text;
    if (!httpGetString(L"https://cn.bing.com/HPImageArchive.aspx?format=js&idx=0&n=8&mkt=zh-CN", text, error))
        return false;
    Json root;
    if (!parseJson(text, root)) { error = L"解析必应数据失败"; return false; }
    const Json* arr = root.get("images");
    if (!arr || arr->type != Json::Array || arr->arr.empty()) { error = L"必应没有返回壁纸"; return false; }
    const Json& row = arr->arr.front();
    std::wstring urlbase = utf8ToWide(row.getString("urlbase"));
    if (urlbase.empty()) { error = L"必应壁纸地址为空"; return false; }
    WallpaperCandidate c;
    c.sourceName = L"必应每日壁纸";
    c.title = utf8ToWide(row.getString("title", "Bing Daily"));
    if (c.title.empty()) c.title = L"必应每日壁纸";
    c.credit = utf8ToWide(row.getString("copyright"));
    c.imageUrl = L"https://cn.bing.com" + urlbase + L"_UHD.jpg";
    c.fileKey = L"bing";
    out.push_back(std::move(c));
    return true;
}

struct LocalFile {
    std::wstring path;
    ULONGLONG writeTime = 0;
};

static std::vector<LocalFile> scanSpotlightDir(const std::wstring& dir, const std::wstring& pattern, bool check4k, bool byTime) {
    std::vector<LocalFile> files;
    WIN32_FIND_DATAW fd{};
    std::wstring wildcard = joinPath(dir, pattern);
    HANDLE h = FindFirstFileW(wildcard.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return files;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (fd.nFileSizeLow < 500u * 1024u && fd.nFileSizeHigh == 0) continue;
        std::wstring path = joinPath(dir, fd.cFileName);
        if (check4k) {
            int w = 0, hgt = 0;
            if (!getImageSize(path, w, hgt) || w < 3840 || hgt < 2160 || w <= hgt) continue;
        }
        ULONGLONG t = (static_cast<ULONGLONG>(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime;
        files.push_back({path, t});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (byTime) {
        std::sort(files.begin(), files.end(), [](const LocalFile& a, const LocalFile& b) { return a.writeTime > b.writeTime; });
    } else {
        std::sort(files.begin(), files.end(), [](const LocalFile& a, const LocalFile& b) { return a.path < b.path; });
    }
    return files;
}

static bool fetchSpotlight(std::vector<WallpaperCandidate>& out, std::wstring& error) {
    // Windows 聚焦：直接读取系统自带的 4K 聚焦图库，以及 Windows 的聚焦缓存。
    // 这样不依赖 res.public.onecdn.static.microsoft（部分网络下 IPv6 不可达时 WinHTTP 会超时）。
    wchar_t windir[MAX_PATH]{};
    GetWindowsDirectoryW(windir, MAX_PATH);
    std::wstring sysDir = joinPath(std::wstring(windir),
        L"SystemApps\\MicrosoftWindows.Client.CBS_cw5n1h2txyewy\\DesktopSpotlight\\Assets\\Images");
    wchar_t localBuf[MAX_PATH]{};
    DWORD ln = GetEnvironmentVariableW(L"LOCALAPPDATA", localBuf, MAX_PATH);
    std::wstring localApp = (ln > 0 && ln < MAX_PATH) ? std::wstring(localBuf, ln) : L"";

    std::vector<LocalFile> all;
    auto add = [&](const std::wstring& dir, const std::wstring& pattern, bool check4k, bool byTime, size_t limit) {
        auto v = scanSpotlightDir(dir, pattern, check4k, byTime);
        if (v.size() > limit) v.resize(limit);
        all.insert(all.end(), v.begin(), v.end());
    };
    add(sysDir, L"image_*.jpg", true, false, 8);
    if (!localApp.empty()) {
        add(joinPath(localApp, L"Packages\\MicrosoftWindows.Client.CBS_cw5n1h2txyewy\\LocalState\\Assets"), L"*", true, true, 6);
        add(joinPath(localApp, L"Packages\\Microsoft.Windows.ContentDeliveryManager_cw5n1h2txyewy\\LocalState\\Assets"), L"*", true, true, 6);
    }
    if (all.empty()) {
        error = L"系统里没有可用的 Windows 聚焦 4K 图片";
        return false;
    }
    std::time_t now = std::time(nullptr);
    std::tm tmv{};
    if (const std::tm* t = std::localtime(&now)) tmv = *t;
    size_t start = static_cast<size_t>(tmv.tm_yday) % all.size();
    for (size_t k = 0; k < all.size(); ++k) {
        const std::wstring& path = all[(start + k) % all.size()].path;
        WallpaperCandidate c;
        c.sourceName = L"Windows 聚焦";
        c.title = L"Windows 聚焦";
        c.credit = L"Microsoft Windows Spotlight";
        c.fileKey = L"spotlight";
        c.localPath = path;
        c.localFile = true;
        out.push_back(std::move(c));
    }
    return true;
}

static bool fetchNasa(std::vector<WallpaperCandidate>& out, std::wstring& error) {
    std::string text;
    if (!httpGetString(L"https://science.nasa.gov/wp-json/wp/v2/apod-basic", text, error, L"Accept: application/json\r\n", 40000))
        return false;
    Json root;
    if (!parseJson(text, root)) { error = L"解析 NASA 数据失败"; return false; }
    if (root.type != Json::Array || root.arr.empty()) { error = L"NASA 没有返回数据"; return false; }
    for (const auto& row : root.arr) {
        if (row.getString("media_type") != "image") continue;
        std::wstring hd = utf8ToWide(row.getString("hdurl"));
        if (hd.empty()) continue;
        WallpaperCandidate c;
        c.sourceName = L"NASA 每日天文图";
        c.title = utf8ToWide(row.getString("title", "NASA APOD"));
        if (c.title.empty()) c.title = L"NASA 每日天文图";
        c.credit = stripHtml(utf8ToWide(row.getString("credit")));
        c.imageUrl = hd;
        c.fileKey = L"nasa";
        c.minWidth = 2560;
        c.minHeight = 1440;
        out.push_back(std::move(c));
        if (out.size() >= 3) break; // 当前图片下载失败或分辨率不足时最多再尝试下两张备选
    }
    if (out.empty()) { error = L"NASA 今天没有可用的图片"; return false; }
    return true;
}

bool fetchCandidates(int source, std::vector<WallpaperCandidate>& out, std::wstring& error) {
    out.clear();
    error.clear();
    switch (source) {
        case 0: return fetchBing(out, error);
        case 1: return fetchSpotlight(out, error);
        case 2: return fetchNasa(out, error);
        default: error = L"未知壁纸来源"; return false;
    }
}

} // namespace zw
