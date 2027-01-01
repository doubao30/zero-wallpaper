#include "http.h"
#include "util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <shlwapi.h>
#include <vector>

namespace zw {

static std::wstring lastErrorMessage(DWORD code) {
    wchar_t* buf = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring s = buf ? buf : format(L"错误 %lu", code);
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    return s;
}

bool httpGet(const std::wstring& urlIn,
             std::vector<uint8_t>& out,
             std::wstring& error,
             const std::wstring& extraHeaders,
             ProgressFn progress,
             int timeoutMs,
             size_t maxBytes) {
    out.clear();
    error.clear();

    HINTERNET hSession = WinHttpOpen(L"zero-wallpaper/1.0 (Windows)",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS,
                                     0);
    if (!hSession) {
        error = L"无法初始化网络： " + lastErrorMessage(GetLastError());
        return false;
    }
    WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    std::wstring url = urlIn;
    HINTERNET hConnect = nullptr;
    HINTERNET hRequest = nullptr;
    bool ok = false;

    for (int redirect = 0; redirect < 6 && !ok; ++redirect) {
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[512]{}, path[4096]{}, extra[2048]{};
        uc.lpszHostName = host;
        uc.dwHostNameLength = 511;
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = 4095;
        uc.lpszExtraInfo = extra;
        uc.dwExtraInfoLength = 2047;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
            error = L"网址无效： " + lastErrorMessage(GetLastError());
            break;
        }
        std::wstring fullPath = path;
        if (extra[0]) fullPath += extra;

        hConnect = WinHttpConnect(hSession, uc.lpszHostName, uc.nPort, 0);
        if (!hConnect) {
            error = L"连接失败： " + lastErrorMessage(GetLastError());
            break;
        }
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        hRequest = WinHttpOpenRequest(hConnect, L"GET", fullPath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!hRequest) {
            error = L"创建请求失败： " + lastErrorMessage(GetLastError());
            WinHttpCloseHandle(hConnect);
            hConnect = nullptr;
            break;
        }
        DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

        std::wstring headers = L"Accept: */*\r\nAccept-Language: zh-CN,zh;q=0.9\r\n";
        headers += extraHeaders;
        BOOL sent = WinHttpSendRequest(hRequest, headers.c_str(), static_cast<DWORD>(headers.size()),
                                       WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
        if (!sent) {
            error = L"发送请求失败： " + lastErrorMessage(GetLastError());
            WinHttpCloseHandle(hRequest); hRequest = nullptr;
            WinHttpCloseHandle(hConnect); hConnect = nullptr;
            break;
        }
        if (!WinHttpReceiveResponse(hRequest, nullptr)) {
            error = L"接收响应失败： " + lastErrorMessage(GetLastError());
            WinHttpCloseHandle(hRequest); hRequest = nullptr;
            WinHttpCloseHandle(hConnect); hConnect = nullptr;
            break;
        }

        DWORD status = 0, statusSize = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            wchar_t loc[2048]{};
            DWORD locLen = sizeof(loc);
            if (!WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                     loc, &locLen, WINHTTP_NO_HEADER_INDEX)) {
                error = L"重定向地址读取失败";
                WinHttpCloseHandle(hRequest); hRequest = nullptr;
                WinHttpCloseHandle(hConnect); hConnect = nullptr;
                break;
            }
            wchar_t combined[8192]{};
            DWORD combinedLen = 8191;
            if (FAILED(UrlCombineW(url.c_str(), loc, combined, &combinedLen, 0))) {
                error = L"重定向地址无效";
                WinHttpCloseHandle(hRequest); hRequest = nullptr;
                WinHttpCloseHandle(hConnect); hConnect = nullptr;
                break;
            }
            url = combined;
            WinHttpCloseHandle(hRequest); hRequest = nullptr;
            WinHttpCloseHandle(hConnect); hConnect = nullptr;
            continue;
        }

        if (status != 200) {
            if (status == 404) error = L"HTTP 404";
            else if (status == 403) error = L"HTTP 403";
            else error = format(L"HTTP %lu", status);
            WinHttpCloseHandle(hRequest); hRequest = nullptr;
            WinHttpCloseHandle(hConnect); hConnect = nullptr;
            break;
        }

        uint64_t total = 0;
        wchar_t clen[64]{};
        DWORD clenLen = sizeof(clen);
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                                clen, &clenLen, WINHTTP_NO_HEADER_INDEX)) {
            total = _wtoi64(clen);
        }
        if (progress) progress(0, total);

        bool readOk = true;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
                error = L"读取数据失败： " + lastErrorMessage(GetLastError());
                readOk = false;
                break;
            }
            if (avail == 0) break;
            if (out.size() + avail > maxBytes) {
                error = L"下载文件过大";
                readOk = false;
                break;
            }
            size_t old = out.size();
            out.resize(old + avail);
            DWORD got = 0;
            if (!WinHttpReadData(hRequest, out.data() + old, avail, &got)) {
                error = L"下载失败： " + lastErrorMessage(GetLastError());
                readOk = false;
                break;
            }
            out.resize(old + got);
            if (got == 0) break;
            if (progress) progress(out.size(), total);
        }
        WinHttpCloseHandle(hRequest); hRequest = nullptr;
        WinHttpCloseHandle(hConnect); hConnect = nullptr;
        if (readOk) {
            ok = true;
        }
        break;
    }

    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

bool httpGetString(const std::wstring& url,
                   std::string& out,
                   std::wstring& error,
                   const std::wstring& extraHeaders,
                   int timeoutMs,
                   size_t maxBytes) {
    std::vector<uint8_t> bytes;
    if (!httpGet(url, bytes, error, extraHeaders, nullptr, timeoutMs, maxBytes)) return false;
    out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

} // namespace zw
