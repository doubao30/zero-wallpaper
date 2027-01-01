#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace zw {

using ProgressFn = std::function<void(uint64_t received, uint64_t total)>;

bool httpGet(const std::wstring& url,
             std::vector<uint8_t>& out,
             std::wstring& error,
             const std::wstring& extraHeaders = L"",
             ProgressFn progress = nullptr,
             int timeoutMs = 30000,
             size_t maxBytes = 160u * 1024u * 1024u);

bool httpGetString(const std::wstring& url,
                   std::string& out,
                   std::wstring& error,
                   const std::wstring& extraHeaders = L"",
                   int timeoutMs = 30000,
                   size_t maxBytes = 16u * 1024u * 1024u);

} // namespace zw
