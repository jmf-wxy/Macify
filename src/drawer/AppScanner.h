#pragma once
#include <vector>
#include <memory>
#include <string>
#include "AppItem.h"

namespace Drawer {

class AppScanner {
public:
    static std::vector<std::unique_ptr<AppItem>> ScanDesktopApps();

private:
    static void ScanDesktopDirectory(const std::wstring& directory, std::vector<std::unique_ptr<AppItem>>& outList);
    static void ScanStartMenuDirectory(const std::wstring& directory, std::vector<std::unique_ptr<AppItem>>& outList, int depth);
    static void ScanAppsFolder(std::vector<std::unique_ptr<AppItem>>& outList);
    static void ProcessCandidate(const std::wstring& fullPath, const std::wstring& fileName, std::vector<std::unique_ptr<AppItem>>& outList);
    static void ProcessUrlShortcut(const std::wstring& fullPath, const std::wstring& fileName, std::vector<std::unique_ptr<AppItem>>& outList);
    static std::wstring ResolveShortcut(const std::wstring& lnkPath, std::wstring* iconLocationOut = nullptr);
    static bool IsDocumentOrArchive(const std::wstring& path);
    static bool IsSystemOrIgnore(const std::wstring& name);
    static bool IsSystemStartMenuFolder(const std::wstring& name);
    static bool IsNoiseShortcut(const std::wstring& name);
    static std::wstring ToLower(const std::wstring& str);
};

} // namespace Drawer
