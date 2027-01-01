#include "updater.h"
#include "json.h"
#include "util.h"
#include "version.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <vector>

namespace zw {

namespace {

std::wstring envValue(const wchar_t* name) {
    wchar_t buf[2048]{};
    DWORD n = GetEnvironmentVariableW(name, buf, 2048);
    if (n == 0 || n >= 2048) return L"";
    return std::wstring(buf, n);
}

void applyCommon(UpdateInfo& info) {
    while (!info.version.empty() && (info.version[0] == L'v' || info.version[0] == L'V'))
        info.version.erase(info.version.begin());
    info.tag = L"v" + info.version;
    info.available = compareVersion(info.version, ZW_VERSION) > 0;
}

bool parseGiteeRelease(const Json& root, UpdateInfo& info) {
    if (root.type != Json::Object) return false;
    info.version = utf8ToWide(root.getString("tag_name"));
    info.notes = markdownToPlain(utf8ToWide(root.getString("body")));
    applyCommon(info);
    if (info.version.empty()) return false;
    info.checkOk = true;
    if (info.available) {
        const Json* assets = root.get("assets");
        if (assets && assets->type == Json::Array) {
            for (const auto& a : assets->arr) {
                std::wstring name = utf8ToWide(a.getString("name"));
                if (name.find(L"Setup") == std::wstring::npos || !endsWithNoCase(name, L".exe")) continue;
                std::wstring url = utf8ToWide(a.getString("browser_download_url"));
                if (url.empty()) continue;
                info.assetName = name;
                info.assetUrl = url;
                info.assetSize = static_cast<uint64_t>(a.getNumber("size", 0));
                break;
            }
        }
        if (info.assetUrl.empty()) {
            info.available = false;
            info.error = L"新版本没有找到安装包";
        }
    }
    return true;
}

bool parseManifest(const Json& root, UpdateInfo& info) {
    if (root.type != Json::Object) return false;
    info.version = utf8ToWide(root.getString("version", root.getString("tag_name")));
    info.notes = markdownToPlain(utf8ToWide(root.getString("notes", root.getString("body"))));
    info.assetName = utf8ToWide(root.getString("asset_name"));
    info.assetUrl = utf8ToWide(root.getString("asset_url"));
    info.assetSize = static_cast<uint64_t>(root.getNumber("asset_size", 0));
    applyCommon(info);
    if (info.version.empty()) return false;
    info.checkOk = true;
    if (info.available && info.assetUrl.empty()) {
        info.available = false;
        info.error = L"新版本没有找到安装包";
    }
    return true;
}

} // namespace

UpdateInfo checkForUpdates() {
    UpdateInfo info;

    // 隐藏测试入口：设置 ZW_UPDATE_FEED_URL 时从指定 JSON 读取更新信息。
    std::wstring overrideUrl = envValue(L"ZW_UPDATE_FEED_URL");
    if (!overrideUrl.empty()) {
        std::string text;
        std::wstring error;
        if (!httpGetString(overrideUrl, text, error, L"Accept: application/json\r\nUser-Agent: zero-wallpaper/1.0\r\n", 25000)) {
            info.error = error.empty() ? L"无法连接更新地址" : error;
            return info;
        }
        Json root;
        if (!parseJson(text, root) || !parseManifest(root, info)) {
            info.checkOk = false;
            info.error = L"更新信息解析失败";
        }
        return info;
    }

    std::string text;
    std::wstring apiError;
    bool apiOk = httpGetString(ZW_GITEE_RELEASES_API, text, apiError,
                               L"Accept: application/json\r\nUser-Agent: zero-wallpaper/1.0\r\n", 25000);
    if (apiOk) {
        Json root;
        if (parseJson(text, root) && parseGiteeRelease(root, info)) return info;
    }

    // API 被限流或尚未发布 Release 时，退回仓库内 latest.json（原始文件，不走 API 限流）。
    std::string manifestText;
    std::wstring manifestError;
    if (httpGetString(ZW_GITEE_LATEST_JSON_URL, manifestText, manifestError,
                      L"Accept: application/json\r\nUser-Agent: zero-wallpaper/1.0\r\n", 25000)) {
        Json manifest;
        if (parseJson(manifestText, manifest) && parseManifest(manifest, info)) return info;
    }

    if (apiError == L"HTTP 404") {
        info = UpdateInfo{};
        info.checkOk = true;
        info.version = ZW_VERSION;
        return info;
    }
    info = UpdateInfo{};
    info.error = apiError.empty() ? (manifestError.empty() ? L"无法连接 Gitee" : manifestError) : apiError;
    return info;
}

bool downloadUpdate(const UpdateInfo& info,
                    const std::wstring& destPath,
                    ProgressFn progress,
                    std::wstring& error) {
    if (info.assetUrl.empty()) {
        error = L"没有可下载的安装包";
        return false;
    }
    std::vector<uint8_t> bytes;
    if (!httpGet(info.assetUrl, bytes, error, L"", progress, 180000, 320u * 1024u * 1024u)) {
        error = L"下载更新失败：" + error;
        return false;
    }
    if (bytes.size() < 1024 || bytes[0] != 'M' || bytes[1] != 'Z') {
        error = L"下载到的文件不是有效的安装程序";
        return false;
    }
    if (info.assetSize > 0 && bytes.size() != info.assetSize) {
        error = format(L"安装包大小不匹配（%llu / %llu 字节）",
                       static_cast<unsigned long long>(bytes.size()),
                       static_cast<unsigned long long>(info.assetSize));
        return false;
    }
    if (!writeFileBytes(destPath, bytes.data(), bytes.size())) {
        error = L"无法保存更新安装包";
        return false;
    }
    return true;
}

} // namespace zw
