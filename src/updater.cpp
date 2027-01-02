#include "updater.h"
#include "json.h"
#include "util.h"
#include "version.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winver.h>
#include <bcrypt.h>
#include <algorithm>
#include <cwctype>
#include <string>
#include <thread>
#include <vector>

namespace zw {

namespace {

std::wstring envValue(const wchar_t* name) {
    wchar_t buf[2048]{};
    DWORD n = GetEnvironmentVariableW(name, buf, 2048);
    if (n == 0 || n >= 2048) return L"";
    return std::wstring(buf, n);
}

std::wstring bareVersion(std::wstring v) {
    while (!v.empty() && (v[0] == L'v' || v[0] == L'V')) v.erase(v.begin());
    return v;
}

bool endsWithNoCase(const std::wstring& s, const std::wstring& suffix) {
    if (s.size() < suffix.size()) return false;
    size_t off = s.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::towlower(s[off + i]) != std::towlower(suffix[i])) return false;
    }
    return true;
}

std::wstring userAgent() {
    return std::wstring(L"zero-wallpaper/") + ZW_VERSION;
}

std::wstring giteeAssetUrl(const std::wstring& tag, const std::wstring& name) {
    if (tag.empty() || name.empty()) return L"";
    return L"https://gitee.com/zeroapp/zero-wallpaper/releases/download/" + tag + L"/" + name;
}

std::wstring githubAssetUrl(const std::wstring& tag, const std::wstring& name) {
    if (tag.empty() || name.empty()) return L"";
    return L"https://github.com/doubao30/zero-wallpaper/releases/download/" + tag + L"/" + name;
}

struct ReleaseEntry {
    bool ok = false;
    std::wstring version;
    std::wstring tag;
    std::wstring notes;
    std::wstring assetName;
    std::wstring assetUrl;          // 当前来源自己的下载地址
    std::wstring assetUrlFallback;  // 另一个来源的备用地址
    std::wstring assetSha256;
    uint64_t assetSize = 0;
    std::wstring error;
};

void finalizeEntry(ReleaseEntry& e) {
    e.version = bareVersion(e.version);
    if (!e.version.empty()) e.tag = L"v" + e.version;
    if (e.assetUrl.empty() && !e.tag.empty() && !e.assetName.empty()) e.assetUrl = giteeAssetUrl(e.tag, e.assetName);
    if (e.assetUrlFallback.empty() && !e.tag.empty() && !e.assetName.empty())
        e.assetUrlFallback = githubAssetUrl(e.tag, e.assetName);
    e.ok = !e.version.empty();
}

bool parseReleaseJson(const std::string& text, bool fromGithub, ReleaseEntry& out) {
    out = ReleaseEntry{};
    Json root;
    if (!parseJson(text, root) || root.type != Json::Object) {
        out.error = L"解析版本信息失败";
        return false;
    }
    out.version = utf8ToWide(root.getString("tag_name"));
    if (out.version.empty()) out.version = utf8ToWide(root.getString("name"));
    out.notes = markdownToPlain(utf8ToWide(root.getString("body")));
    if (out.notes.empty()) out.notes = markdownToPlain(utf8ToWide(root.getString("name")));
    const Json* assets = root.get("assets");
    if (assets && assets->type == Json::Array) {
        for (const auto& a : assets->arr) {
            std::wstring name = utf8ToWide(a.getString("name"));
            if (name.find(L"Setup") == std::wstring::npos || !endsWithNoCase(name, L".exe")) continue;
            out.assetName = name;
            out.assetUrl = utf8ToWide(a.getString("browser_download_url"));
            out.assetSize = static_cast<uint64_t>(a.getNumber("size", 0));
            std::string sha = a.getString("sha256");
            if (sha.empty()) {
                std::string digest = a.getString("digest");
                if (digest.rfind("sha256:", 0) == 0) sha = digest.substr(7);
            }
            if (!sha.empty()) out.assetSha256 = utf8ToWide(sha);
            break;
        }
    }
    finalizeEntry(out);
    if (fromGithub) {
        // GitHub 条目的首选地址保持为 GitHub，Gitee 地址在合并时生成
        out.assetUrlFallback.clear();
    }
    if (!out.ok) {
        out.error = L"没有可用的版本号";
        return false;
    }
    return true;
}

bool parseManifestJson(const std::string& text, bool fromGithub, ReleaseEntry& out) {
    out = ReleaseEntry{};
    Json root;
    if (!parseJson(text, root) || root.type != Json::Object) {
        out.error = L"解析更新清单失败";
        return false;
    }
    out.version = utf8ToWide(root.getString("version", root.getString("tag_name")));
    out.notes = markdownToPlain(utf8ToWide(root.getString("notes", root.getString("body"))));
    out.assetName = utf8ToWide(root.getString("asset_name"));
    std::wstring giteeUrl = utf8ToWide(root.getString("asset_url"));
    std::wstring githubUrl = utf8ToWide(root.getString("asset_url_github"));
    if (fromGithub) {
        out.assetUrl = githubUrl.empty() ? githubAssetUrl(L"v" + bareVersion(out.version), out.assetName) : githubUrl;
        out.assetUrlFallback = giteeUrl;
    } else {
        out.assetUrl = giteeUrl;
        out.assetUrlFallback = githubUrl;
    }
    out.assetSize = static_cast<uint64_t>(root.getNumber("asset_size", 0));
    out.assetSha256 = utf8ToWide(root.getString("asset_sha256"));
    finalizeEntry(out);
    if (fromGithub) {
        if (out.assetUrl.find(L"gitee.com") != std::wstring::npos) out.assetUrl = githubAssetUrl(out.tag, out.assetName);
    } else {
        if (out.assetUrl.empty()) out.assetUrl = giteeAssetUrl(out.tag, out.assetName);
    }
    if (!out.ok) {
        out.error = L"更新清单没有版本号";
        return false;
    }
    return true;
}

bool fetchReleaseApi(const std::wstring& url, bool fromGithub, ReleaseEntry& out) {
    std::string text;
    std::wstring err;
    std::wstring headers = fromGithub
        ? L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\nUser-Agent: "
        : L"Accept: application/json\r\nUser-Agent: ";
    headers += userAgent();
    headers += L"\r\n";
    if (!httpGetString(url, text, err, headers, 25000)) {
        out = ReleaseEntry{};
        out.error = err.empty() ? L"网络错误" : err;
        return false;
    }
    return parseReleaseJson(text, fromGithub, out);
}

bool fetchManifestUrl(const std::wstring& url, bool fromGithub, ReleaseEntry& out) {
    std::string text;
    std::wstring err;
    std::wstring headers = L"Accept: application/json\r\nUser-Agent: ";
    headers += userAgent();
    headers += L"\r\n";
    if (!httpGetString(url, text, err, headers, 25000)) {
        out = ReleaseEntry{};
        out.error = err.empty() ? L"网络错误" : err;
        return false;
    }
    return parseManifestJson(text, fromGithub, out);
}

UpdateInfo infoFromEntry(const ReleaseEntry& best, const ReleaseEntry& g, const ReleaseEntry& h, bool enforcePlatformUrls = true) {
    UpdateInfo info;
    info.version = best.version;
    info.tag = best.tag.empty() ? L"v" + best.version : best.tag;
    info.notes = best.notes;
    info.assetName = best.assetName;
    info.assetSize = best.assetSize;
    info.assetSha256 = best.assetSha256;

    bool gSame = g.ok && compareVersion(g.version, best.version) == 0;
    bool hSame = h.ok && compareVersion(h.version, best.version) == 0;

    if (gSame && !g.assetUrl.empty()) info.assetUrl = g.assetUrl;
    else if (best.assetUrl.find(L"gitee.com") != std::wstring::npos) info.assetUrl = best.assetUrl;
    else info.assetUrl = giteeAssetUrl(info.tag, best.assetName);

    if (hSame && !h.assetUrl.empty()) info.assetUrlFallback = h.assetUrl;
    else if (gSame && !g.assetUrlFallback.empty()) info.assetUrlFallback = g.assetUrlFallback;
    else if (hSame && !h.assetUrlFallback.empty()) info.assetUrlFallback = h.assetUrlFallback;
    else info.assetUrlFallback = githubAssetUrl(info.tag, best.assetName);

    if (info.assetName.empty()) {
        if (gSame && !g.assetName.empty()) info.assetName = g.assetName;
        else if (hSame && !h.assetName.empty()) info.assetName = h.assetName;
    }
    if (info.notes.empty()) {
        if (hSame && !h.notes.empty()) info.notes = h.notes;
        else if (gSame && !g.notes.empty()) info.notes = g.notes;
    }
    if (info.assetSize == 0) {
        if (gSame && g.assetSize) info.assetSize = g.assetSize;
        else if (hSame && h.assetSize) info.assetSize = h.assetSize;
    }
    if (info.assetSha256.empty()) {
        if (gSame && !g.assetSha256.empty()) info.assetSha256 = g.assetSha256;
        else if (hSame && !h.assetSha256.empty()) info.assetSha256 = h.assetSha256;
    }

    // 正常更新时 Gitee 始终是首选下载地址，GitHub 始终是备用地址。
    if (enforcePlatformUrls) {
        if (info.assetUrl.empty() || info.assetUrl.find(L"gitee.com") == std::wstring::npos)
            info.assetUrl = giteeAssetUrl(info.tag, info.assetName);
        if (info.assetUrlFallback.empty() || info.assetUrlFallback.find(L"github.com") == std::wstring::npos)
            info.assetUrlFallback = githubAssetUrl(info.tag, info.assetName);
    }

    info.checkOk = true;
    info.available = compareVersion(info.version, ZW_VERSION) > 0;
    if (info.available && info.assetUrl.empty() && info.assetUrlFallback.empty()) {
        info.available = false;
        info.error = L"新版本没有找到安装包";
    }
    return info;
}

bool pickBest(const ReleaseEntry& g, const ReleaseEntry& h, UpdateInfo& info) {
    const ReleaseEntry* best = nullptr;
    if (g.ok && h.ok) best = compareVersion(g.version, h.version) >= 0 ? &g : &h;
    else if (g.ok) best = &g;
    else if (h.ok) best = &h;
    if (!best) return false;
    info = infoFromEntry(*best, g, h);
    return true;
}

std::wstring sha256Hex(const std::vector<uint8_t>& data) {
    std::wstring result;
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return result;
    DWORD objLen = 0, hashLen = 0, cb = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &cb, 0);
    BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cb, 0);
    std::vector<UCHAR> obj(objLen ? objLen : 1);
    std::vector<UCHAR> digest(hashLen ? hashLen : 32);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(alg, &hash, obj.data(), objLen, nullptr, 0, 0) == 0) {
        if (BCryptHashData(hash, const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), 0) == 0 &&
            BCryptFinishHash(hash, digest.data(), hashLen, 0) == 0) {
            static const wchar_t* hex = L"0123456789abcdef";
            result.reserve(hashLen * 2);
            for (DWORD i = 0; i < hashLen; ++i) {
                result.push_back(hex[(digest[i] >> 4) & 0x0F]);
                result.push_back(hex[digest[i] & 0x0F]);
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return result;
}

bool equalsNoCase(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    }
    return true;
}

std::wstring readPeProductVersion(const std::wstring& path) {
    DWORD dummy = 0;
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &dummy);
    if (!size) return L"";
    std::vector<BYTE> buf(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, buf.data())) return L"";
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&fi), &len) || !fi) return L"";
    if (fi->dwSignature != 0xFEEF04BD) return L"";
    DWORD ms = fi->dwProductVersionMS;
    DWORD ls = fi->dwProductVersionLS;
    return format(L"%u.%u.%u.%u", HIWORD(ms), LOWORD(ms), HIWORD(ls), LOWORD(ls));
}

} // namespace

UpdateInfo checkForUpdates() {
    UpdateInfo info;

    // 隐藏测试入口：设置 ZW_UPDATE_FEED_URL 时从指定 JSON 读取更新信息。
    std::wstring overrideUrl = envValue(L"ZW_UPDATE_FEED_URL");
    if (!overrideUrl.empty()) {
        ReleaseEntry e;
        if (!fetchManifestUrl(overrideUrl, false, e)) {
            info.error = e.error.empty() ? L"无法连接更新地址" : e.error;
            return info;
        }
        ReleaseEntry none;
        return infoFromEntry(e, e, none, false);
    }

    // 同时检查 Gitee 与 GitHub 的最新 Release，取版本号更高的一个。
    ReleaseEntry g, h;
    std::thread tg([&]() { fetchReleaseApi(ZW_GITEE_RELEASES_API, false, g); });
    std::thread th([&]() { fetchReleaseApi(ZW_GITHUB_RELEASES_API, true, h); });
    tg.join();
    th.join();
    if (pickBest(g, h, info)) return info;

    std::wstring giteeApiError = g.error;
    std::wstring githubApiError = h.error;

    // API 被限流或不可用时，同时读取两个仓库根目录的 latest.json 兜底。
    ReleaseEntry mg, mh;
    std::thread tmg([&]() { fetchManifestUrl(ZW_GITEE_LATEST_JSON_URL, false, mg); });
    std::thread tmh([&]() { fetchManifestUrl(ZW_GITHUB_LATEST_JSON_URL, true, mh); });
    tmg.join();
    tmh.join();
    if (pickBest(mg, mh, info)) return info;

    info = UpdateInfo{};
    if (!giteeApiError.empty() && !githubApiError.empty())
        info.error = L"Gitee：" + giteeApiError + L"；GitHub：" + githubApiError;
    else if (!giteeApiError.empty()) info.error = giteeApiError;
    else if (!githubApiError.empty()) info.error = githubApiError;
    else info.error = L"无法连接 Gitee 或 GitHub";
    return info;
}

bool downloadUpdate(const UpdateInfo& info,
                    const std::wstring& destPath,
                    ProgressFn progress,
                    std::wstring& error) {
    if (info.assetUrl.empty() && info.assetUrlFallback.empty()) {
        error = L"没有可下载的安装包";
        return false;
    }

    auto validateBytes = [&](std::vector<uint8_t>& bytes, std::wstring& err) -> bool {
        if (bytes.size() < 1024 || bytes[0] != 'M' || bytes[1] != 'Z') {
            err = L"不是有效的安装程序";
            return false;
        }
        if (info.assetSize > 0 && bytes.size() != info.assetSize) {
            err = format(L"安装包大小不匹配（%llu / %llu 字节）",
                         static_cast<unsigned long long>(bytes.size()),
                         static_cast<unsigned long long>(info.assetSize));
            return false;
        }
        if (!info.assetSha256.empty()) {
            std::wstring actual = sha256Hex(bytes);
            if (actual.empty() || !equalsNoCase(actual, info.assetSha256)) {
                err = L"安装包 SHA-256 校验失败";
                return false;
            }
        }
        if (!writeFileBytes(destPath, bytes.data(), bytes.size())) {
            err = L"无法保存更新安装包";
            return false;
        }
        std::wstring embedded = readPeProductVersion(destPath);
        if (embedded.empty()) {
            DeleteFileW(destPath.c_str());
            err = L"无法读取安装包版本信息";
            return false;
        }
        if (compareVersion(embedded, info.version) != 0) {
            DeleteFileW(destPath.c_str());
            err = L"安装包版本不匹配（安装包为 v" + embedded + L"，期望 v" + info.version + L"）";
            return false;
        }
        return true;
    };

    std::vector<uint8_t> bytes;
    std::wstring primaryError;
    bool havePrimary = false;
    if (!info.assetUrl.empty()) {
        if (progress) progress(0, 0);
        havePrimary = httpGet(info.assetUrl, bytes, primaryError, L"", progress, 180000, 320u * 1024u * 1024u);
        if (havePrimary) {
            std::wstring validationError;
            if (validateBytes(bytes, validationError)) return true;
            primaryError = validationError;
        }
    }

    // 优先从 Gitee 下载；Gitee 无法下载或安装包校验失败时，回退到 GitHub 同名 Release。
    if (!info.assetUrlFallback.empty()) {
        std::wstring fallbackError;
        bytes.clear();
        if (progress) progress(0, 0);
        bool haveFallback = httpGet(info.assetUrlFallback, bytes, fallbackError, L"", progress, 180000, 320u * 1024u * 1024u);
        if (haveFallback) {
            std::wstring validationError;
            if (validateBytes(bytes, validationError)) return true;
            fallbackError = validationError;
        }
        if (fallbackError.empty()) fallbackError = L"网络错误";
        if (info.assetUrl.empty() || primaryError.empty()) error = L"下载更新失败：" + fallbackError;
        else error = L"下载更新失败：Gitee 通道（" + primaryError + L"），GitHub 通道（" + fallbackError + L"）";
        return false;
    }

    error = L"下载更新失败：" + (primaryError.empty() ? L"网络错误" : primaryError);
    return false;
}
} // namespace zw
