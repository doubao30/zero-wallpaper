#pragma once

#include <string>
#include <vector>

namespace zw {

struct SourceInfo {
    int id = 0;
    const wchar_t* name = L"";
    const wchar_t* desc = L"";
    const wchar_t* key = L"";
};

struct WallpaperCandidate {
    std::wstring sourceName;
    std::wstring title;
    std::wstring imageUrl;
    std::wstring credit;
    std::wstring fileKey;
    std::wstring localPath;
    bool localFile = false;
    int minWidth = 3840;
    int minHeight = 2160;
};

const std::vector<SourceInfo>& sourceList();
const SourceInfo* sourceById(int id);
bool fetchCandidates(int source, std::vector<WallpaperCandidate>& out, std::wstring& error);

} // namespace zw
