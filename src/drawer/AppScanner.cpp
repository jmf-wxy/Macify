#include "AppScanner.h"
#include <initguid.h>
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <unordered_set>

namespace Drawer {

// Generic Windows host processes. A resolved shortcut pointing at one of these
// is not a reliable identity for an app (many tools share them), so dedup falls
// back to the shortcut name instead.
static bool IsGenericHost(const std::wstring& path) {
    std::wstring lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
    size_t slash = lower.find_last_of(L"\\/");
    std::wstring file = (slash == std::wstring::npos) ? lower : lower.substr(slash + 1);
    static const wchar_t* hosts[] = {
        L"explorer.exe", L"cmd.exe", L"rundll32.exe", L"powershell.exe",
        L"pwsh.exe", L"mmc.exe", L"control.exe", L"svchost.exe", L"msiexec.exe"
    };
    for (const auto* h : hosts) {
        if (file == h) return true;
    }
    return false;
}

std::wstring AppScanner::ToLower(const std::wstring& str) {
    std::wstring result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::towlower);
    return result;
}

bool AppScanner::IsSystemOrIgnore(const std::wstring& name) {
    std::wstring lower = ToLower(name);
    if (lower == L"desktop.ini") return true;
    if (lower == L"回收站" || lower == L"recycle bin") return true;
    if (lower == L"此电脑" || lower == L"my computer") return true;
    return false;
}

bool AppScanner::IsDocumentOrArchive(const std::wstring& path) {
    std::wstring lower = ToLower(path);
    const wchar_t* badExts[] = {
        L".xlsx", L".xls", L".docx", L".doc", L".pptx", L".ppt",
        L".pdf", L".txt", L".csv", L".zip", L".rar", L".7z",
        L".ini", L".log", L".md", L".json", L".xml",
        L".png", L".jpg", L".jpeg", L".gif", L".webp", L".bmp",
        L".mp4", L".mkv", L".avi", L".mp3", L".flac", L".wav",
        // .url is handled in ProcessUrlShortcut: web links are skipped, game protocol shortcuts are kept
        L".chm", L".html", L".htm"  // Help / manual documents, not apps
    };

    for (const auto* ext : badExts) {
        size_t extLen = wcslen(ext);
        if (lower.length() >= extLen && lower.rfind(ext) == lower.length() - extLen) {
            return true;
        }
    }
    return false;
}

bool AppScanner::IsSystemStartMenuFolder(const std::wstring& name) {
    std::wstring lower = ToLower(name);
    static const wchar_t* skipFolders[] = {
        L"accessibility", L"accessories", L"administrative tools",
        L"maintenance", L"startup", L"system tools", L"windows powershell",
        L"windows tools", L"windows 管理工具",
        L"辅助功能", L"附件", L"管理工具", L"启动", L"系统工具", L"维护"
    };
    for (const auto* folder : skipFolders) {
        if (lower == folder) return true;
    }
    return false;
}

bool AppScanner::IsNoiseShortcut(const std::wstring& name) {
    std::wstring lower = ToLower(name);
    // Words that mark an entry as a helper / doc / uninstaller rather than a real app.
    // Matched anywhere in the name (Start Menu groups use verbose names).
    static const wchar_t* noiseWords[] = {
        L"uninstall", L"卸载", L"remove", L"reset settings", L"关于 ",
        L"help", L"帮助", L"readme", L"manual", L"tutorial", L"documentation",
        L"release notes", L"language", L"语言首选项", L"report a problem",
        L"kernel module", L"unload", L"check for update", L"追踪新版",
        L"administrative tools", L"管理工具", L"语言首选项"
    };
    for (const auto* word : noiseWords) {
        if (lower.find(word) != std::wstring::npos) return true;
    }
    return false;
}

std::wstring AppScanner::ResolveShortcut(const std::wstring& lnkPath, std::wstring* iconLocationOut) {
    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl);
    if (FAILED(hr) || !psl) return L"";

    IPersistFile* ppf = nullptr;
    hr = psl->QueryInterface(IID_IPersistFile, (void**)&ppf);
    if (FAILED(hr) || !ppf) {
        psl->Release();
        return L"";
    }

    hr = ppf->Load(lnkPath.c_str(), STGM_READ);
    std::wstring target;
    if (SUCCEEDED(hr)) {
        wchar_t szPath[MAX_PATH] = {};
        WIN32_FIND_DATAW wfd = {};
        hr = psl->GetPath(szPath, MAX_PATH, &wfd, SLGP_UNCPRIORITY);
        if (SUCCEEDED(hr) && wcslen(szPath) > 0) {
            target = szPath;
        }

        // Some installers keep the artwork in a standalone .ico (e.g. Moss/Muse
        // launchers with only a 32px icon embedded in the exe). Follow the
        // shortcut's IconLocation so the drawer shows the intended crisp icon.
        if (iconLocationOut) {
            wchar_t iconBuf[MAX_PATH] = {};
            int iconIndex = 0;
            if (SUCCEEDED(psl->GetIconLocation(iconBuf, MAX_PATH, &iconIndex)) && iconBuf[0] != L'\0') {
                std::wstring raw = iconBuf;
                // Trim surrounding quotes and a trailing ",<index>" suffix.
                if (raw.size() >= 2 && raw.front() == L'"' && raw.back() == L'"') {
                    raw = raw.substr(1, raw.size() - 2);
                }
                size_t comma = raw.find_last_of(L',');
                if (comma != std::wstring::npos && comma + 1 < raw.size()) {
                    bool numeric = true;
                    for (size_t i = comma + 1; i < raw.size(); ++i) {
                        if (raw[i] < L'0' || raw[i] > L'9') { numeric = false; break; }
                    }
                    if (numeric) raw = raw.substr(0, comma);
                }
                if (!raw.empty()) {
                    wchar_t expanded[MAX_PATH] = {};
                    DWORD len = ExpandEnvironmentStringsW(raw.c_str(), expanded, MAX_PATH);
                    std::wstring iconFile = (len > 0 && len <= MAX_PATH) ? std::wstring(expanded) : raw;
                    // Relative icon paths are resolved against the shortcut's own folder.
                    if (iconFile.find(L":") == std::wstring::npos && iconFile.find(L"\\") != 0) {
                        size_t slash = lnkPath.find_last_of(L"\\/");
                        if (slash != std::wstring::npos) {
                            iconFile = lnkPath.substr(0, slash + 1) + iconFile;
                        }
                    }
                    std::wstring lowerIcon = ToLower(iconFile);
                    bool iconLike = (lowerIcon.size() > 4 && lowerIcon.substr(lowerIcon.size() - 4) == L".ico") ||
                                    (lowerIcon.size() > 4 && lowerIcon.substr(lowerIcon.size() - 4) == L".exe") ||
                                    (lowerIcon.size() > 4 && lowerIcon.substr(lowerIcon.size() - 4) == L".dll");
                    if (iconLike && GetFileAttributesW(iconFile.c_str()) != INVALID_FILE_ATTRIBUTES) {
                        *iconLocationOut = iconFile;
                    }
                }
            }
        }
    }

    ppf->Release();
    psl->Release();
    return target;
}

// Trim surrounding whitespace and quotes from an INI value.
static std::wstring TrimUrlValue(const std::wstring& s) {
    static const wchar_t* ws = L" \t\r\n\"";
    size_t b = s.find_first_not_of(ws);
    if (b == std::wstring::npos) return L"";
    size_t e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

// .url shortcuts come in two flavours:
//   * web / mail / doc links (URL=http://..., IconFile may be iexplore.exe or a .ico)
//     -> Start Menu support links, never shown as apps.
//   * game launcher protocol links (e.g. 棕色尘埃2: URL=browndust2:games/... with
//     IconFile=<game exe>) -> real apps that should appear in the Launchpad.
// Only the second kind is kept: a non-web scheme plus an existing icon file.
void AppScanner::ProcessUrlShortcut(const std::wstring& fullPath, const std::wstring& fileName, std::vector<std::unique_ptr<AppItem>>& outList) {
    std::wstring appName = fileName.substr(0, fileName.length() - 4);
    if (IsSystemOrIgnore(appName) || IsNoiseShortcut(appName)) return;

    wchar_t urlBuf[2048] = {};
    GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", urlBuf, 2048, fullPath.c_str());
    std::wstring url = TrimUrlValue(urlBuf);
    if (url.empty()) return;

    std::wstring lowerUrl = ToLower(url);
    static const wchar_t* webSchemes[] = {
        L"http://", L"https://", L"ftp://", L"ftps://", L"mailto:", L"news:",
        L"javascript:", L"about:", L"ms-", L"search-ms:"
    };
    for (const auto* scheme : webSchemes) {
        if (lowerUrl.rfind(scheme, 0) == 0) return;
    }

    wchar_t iconBuf[MAX_PATH * 2] = {};
    GetPrivateProfileStringW(L"InternetShortcut", L"IconFile", L"", iconBuf, MAX_PATH * 2, fullPath.c_str());
    std::wstring iconFile = TrimUrlValue(iconBuf);
    if (iconFile.empty()) return;

    // Some writers store the resource index inside IconFile as "<path>,<index>".
    size_t comma = iconFile.find_last_of(L',');
    if (comma != std::wstring::npos && comma + 1 < iconFile.size()) {
        bool numeric = true;
        for (size_t i = comma + 1; i < iconFile.size(); ++i) {
            if (iconFile[i] < L'0' || iconFile[i] > L'9') { numeric = false; break; }
        }
        if (numeric) iconFile = TrimUrlValue(iconFile.substr(0, comma));
    }

    // Expand %VAR% and resolve relative paths against the shortcut's own folder.
    wchar_t expanded[MAX_PATH * 2] = {};
    DWORD len = ExpandEnvironmentStringsW(iconFile.c_str(), expanded, MAX_PATH * 2);
    if (len > 0 && len <= MAX_PATH * 2) iconFile = expanded;
    if (iconFile.find(L':') == std::wstring::npos && iconFile.find(L"\\") != 0) {
        size_t slash = fullPath.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            iconFile = fullPath.substr(0, slash + 1) + iconFile;
        }
    }
    if (GetFileAttributesW(iconFile.c_str()) == INVALID_FILE_ATTRIBUTES) return;

    std::wstring lowerIcon = ToLower(iconFile);
    auto endsWith = [](const std::wstring& s, const wchar_t* suffix) {
        size_t n = wcslen(suffix);
        return s.size() > n && s.compare(s.size() - n, n, suffix) == 0;
    };
    if (!endsWith(lowerIcon, L".exe") && !endsWith(lowerIcon, L".ico") && !endsWith(lowerIcon, L".dll")) return;
    if (IsGenericHost(iconFile)) return;

    int iconIndex = static_cast<int>(GetPrivateProfileIntW(L"InternetShortcut", L"IconIndex", 0, fullPath.c_str()));
    if (iconIndex < 0 || iconIndex > 255) iconIndex = 0;

    auto item = std::make_unique<AppItem>();
    item->name = appName;
    item->targetPath = url;      // ShellExecuteW("open", url) goes through the registered protocol handler
    item->iconPath = iconFile;   // Clean icon from the game exe / launcher .ico
    item->iconIndex = iconIndex;
    item->dedupKey = L"url:" + lowerUrl;
    item->searchKey = ToLower(appName);
    outList.push_back(std::move(item));
}

void AppScanner::ProcessCandidate(const std::wstring& fullPath, const std::wstring& fileName, std::vector<std::unique_ptr<AppItem>>& outList) {
    if (IsSystemOrIgnore(fileName)) return;

    std::wstring lowerFileName = ToLower(fileName);

    // Internet shortcuts are classified on their own (see ProcessUrlShortcut),
    // before the document filter, so game protocol shortcuts are not dropped.
    if (lowerFileName.length() > 4 && lowerFileName.substr(lowerFileName.length() - 4) == L".url") {
        ProcessUrlShortcut(fullPath, fileName, outList);
        return;
    }

    if (IsDocumentOrArchive(fileName)) return;

    // .lnk shortcuts
    if (lowerFileName.length() > 4 && lowerFileName.substr(lowerFileName.length() - 4) == L".lnk") {
        std::wstring appName = fileName.substr(0, fileName.length() - 4);
        if (IsSystemOrIgnore(appName) || IsNoiseShortcut(appName)) return;

        // Strip redundant trailing .exe from shortcut name (e.g. Foo.exe.lnk -> Foo)
        std::wstring lowerAppName = ToLower(appName);
        if (lowerAppName.length() > 4 && lowerAppName.substr(lowerAppName.length() - 4) == L".exe") {
            appName = appName.substr(0, appName.length() - 4);
        }

        std::wstring shortcutIcon;
        std::wstring target = ResolveShortcut(fullPath, &shortcutIcon);
        if (!target.empty()) {
            // Skip shortcuts whose target is a folder
            DWORD attr = GetFileAttributesW(target.c_str());
            if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) return;
            // Skip documents / archives / internet shortcuts
            if (IsDocumentOrArchive(target)) return;
            // Skip uninstallers
            std::wstring lowerTarget = ToLower(target);
            if (lowerTarget.find(L"unins000.exe") != std::wstring::npos ||
                lowerTarget.find(L"uninstall.exe") != std::wstring::npos) {
                return;
            }
            // Skip icons that point at generic shell hosts (would all look the same)
            if (!shortcutIcon.empty() && IsGenericHost(shortcutIcon)) {
                shortcutIcon.clear();
            }
        }

        auto item = std::make_unique<AppItem>();
        item->name = appName;
        item->targetPath = fullPath; // Launching .lnk keeps full shell arguments & working dir
        // Prefer the shortcut's own icon artwork (often a hi-res .ico) over the
        // exe's embedded icon, which may only contain a low-res 32px variant.
        if (!shortcutIcon.empty()) {
            item->iconPath = shortcutIcon;
        } else {
            item->iconPath = !target.empty() ? target : fullPath; // Clean .exe icon without shortcut overlay
        }
        item->dedupKey = ToLower(!target.empty() ? target : fullPath);
        item->searchKey = ToLower(appName);
        outList.push_back(std::move(item));
    }
    // Direct executables / scripts
    else if (lowerFileName.length() > 4 &&
             (lowerFileName.substr(lowerFileName.length() - 4) == L".exe" ||
              lowerFileName.substr(lowerFileName.length() - 4) == L".bat" ||
              lowerFileName.substr(lowerFileName.length() - 4) == L".cmd")) {
        std::wstring appName = fileName.substr(0, fileName.length() - 4);
        if (IsSystemOrIgnore(appName) || IsNoiseShortcut(appName)) return;

        auto item = std::make_unique<AppItem>();
        item->name = appName;
        item->targetPath = fullPath;
        item->iconPath = fullPath;
        item->dedupKey = ToLower(fullPath);
        item->searchKey = ToLower(appName);
        outList.push_back(std::move(item));
    }
}

void AppScanner::ScanDesktopDirectory(const std::wstring& directory, std::vector<std::unique_ptr<AppItem>>& outList) {
    std::wstring searchPattern = directory + L"\\*";
    WIN32_FIND_DATAW ffd;
    HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &ffd);

    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
            continue;
        }
        // Desktop is flat: never recurse into folders.
        if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }
        ProcessCandidate(directory + L"\\" + ffd.cFileName, ffd.cFileName, outList);
    } while (FindNextFileW(hFind, &ffd) != 0);

    FindClose(hFind);
}

void AppScanner::ScanStartMenuDirectory(const std::wstring& directory, std::vector<std::unique_ptr<AppItem>>& outList, int depth) {
    // Guard against pathological nesting / symlink loops.
    if (depth > 4) return;

    std::wstring searchPattern = directory + L"\\*";
    WIN32_FIND_DATAW ffd;
    HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &ffd);

    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
            continue;
        }

        std::wstring fullPath = directory + L"\\" + ffd.cFileName;
        if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // Skip well-known system-only folders (they contain no user apps).
            if (!IsSystemStartMenuFolder(ffd.cFileName)) {
                ScanStartMenuDirectory(fullPath, outList, depth + 1);
            }
            continue;
        }

        ProcessCandidate(fullPath, ffd.cFileName, outList);
    } while (FindNextFileW(hFind, &ffd) != 0);

    FindClose(hFind);
}

void AppScanner::ScanAppsFolder(std::vector<std::unique_ptr<AppItem>>& outList) {
    // Resolve exe directory once; custom hi-res icons ship beside the executable.
    static std::wstring customIconDir;
    if (customIconDir.empty()) {
        wchar_t exeBuf[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
        std::wstring exePath = exeBuf;
        size_t slash = exePath.find_last_of(L"\\/");
        customIconDir = (slash != std::wstring::npos) ? exePath.substr(0, slash) : L".";
    }

    // Modern MSIX/UWP/PWA apps (e.g. ChatGPT, Typora, 汽水音乐) have no .lnk in the
    // filesystem Programs folder — they only exist in the virtual shell:AppsFolder.
    // Enumerate it and pick entries whose parse name is a pure AUMID (no path separators).
    IShellFolder* pDesktop = nullptr;
    if (FAILED(SHGetDesktopFolder(&pDesktop)) || !pDesktop) return;

    PIDLIST_ABSOLUTE pidlApps = nullptr;
    if (FAILED(SHParseDisplayName(L"shell:AppsFolder", nullptr, &pidlApps, 0, nullptr)) || !pidlApps) {
        pDesktop->Release();
        return;
    }

    IShellFolder* pApps = nullptr;
    HRESULT hr = pDesktop->BindToObject(pidlApps, nullptr, IID_IShellFolder, (void**)&pApps);
    CoTaskMemFree(pidlApps);
    pDesktop->Release();
    if (FAILED(hr) || !pApps) return;

    IEnumIDList* pEnum = nullptr;
    if (FAILED(pApps->EnumObjects(nullptr, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &pEnum)) || !pEnum) {
        pApps->Release();
        return;
    }

    LPITEMIDLIST pidlItem = nullptr;
    while (pEnum->Next(1, &pidlItem, nullptr) == S_OK) {
        STRRET srName = {}, srParse = {};
        pApps->GetDisplayNameOf(pidlItem, SHGDN_NORMAL, &srName);
        pApps->GetDisplayNameOf(pidlItem, SHGDN_FORPARSING, &srParse);

        wchar_t* nameRaw = nullptr;
        wchar_t* parseRaw = nullptr;
        StrRetToStrW(&srName, nullptr, &nameRaw);
        StrRetToStrW(&srParse, nullptr, &parseRaw);

        std::wstring name = nameRaw ? nameRaw : L"";
        std::wstring parse = parseRaw ? parseRaw : L"";
        if (nameRaw) CoTaskMemFree(nameRaw);
        if (parseRaw) CoTaskMemFree(parseRaw);
        CoTaskMemFree(pidlItem);
        pidlItem = nullptr;

        if (name.empty() || parse.empty()) continue;

        // A pure AUMID contains '!' and no path separators — this is a packaged app.
        // Filesystem-backed shortcuts (with '\' / ':') are already covered by the other scans.
        if (parse.find(L'\\') != std::wstring::npos || parse.find(L'!') == std::wstring::npos) continue;

        // Skip Microsoft/Windows system apps to avoid flooding the grid with noise.
        std::wstring lower = ToLower(parse);
        if (lower.rfind(L"microsoft.", 0) == 0 || lower.rfind(L"windows.", 0) == 0 ||
            lower.rfind(L"microsoftwindows", 0) == 0) continue;
        if (IsSystemOrIgnore(name) || IsNoiseShortcut(name)) continue;

        auto item = std::make_unique<AppItem>();
        item->name = name;
        item->targetPath = L"shell:AppsFolder\\" + parse; // LaunchSelected ShellExecute's this
        item->iconPath = item->targetPath;                 // EnsureIcon resolves via SHParseDisplayName
        item->dedupKey = L"aumid:" + lower;
        item->searchKey = ToLower(name);
        item->isShellApp = true;

        // ChatGPT (OpenAI.Codex MSIX) ships a blue square icon in the shell; use our
        // crisp transparent monochrome logo instead so it blends into the dark drawer.
        std::wstring lowerParse = ToLower(parse);
        std::wstring lowerName = ToLower(name);
        if (lowerParse.find(L"openai.codex") != std::wstring::npos ||
            lowerName == L"chatgpt") {
            std::wstring iconFile = customIconDir + L"\\assets\\openai_logo_white.png";
            if (GetFileAttributesW(iconFile.c_str()) != INVALID_FILE_ATTRIBUTES) {
                item->customIconFile = iconFile;
            }
        }
        outList.push_back(std::move(item));
    }

    pEnum->Release();
    pApps->Release();
}

std::vector<std::unique_ptr<AppItem>> AppScanner::ScanDesktopApps() {
    std::vector<std::unique_ptr<AppItem>> allApps;

    wchar_t path[MAX_PATH];

    // 1. Current user Desktop (highest priority — dedup keeps these)
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, path))) {
        ScanDesktopDirectory(path, allApps);
    }

    // 2. Common / Public Desktop
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_DESKTOPDIRECTORY, nullptr, 0, path))) {
        ScanDesktopDirectory(path, allApps);
    }

    // 3. Current user Start Menu -> Programs (recursive)
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, path))) {
        ScanStartMenuDirectory(path, allApps, 0);
    }

    // 4. Common Start Menu -> Programs (recursive)
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_PROGRAMS, nullptr, 0, path))) {
        ScanStartMenuDirectory(path, allApps, 0);
    }

    // 5. Modern MSIX/UWP apps that live only in shell:AppsFolder (e.g. ChatGPT).
    ScanAppsFolder(allApps);

    // 6. Deduplicate: same resolved exe OR same name collapses to a single entry.
    //    Scan order above guarantees desktop entries win over Start Menu ones.
    std::unordered_set<std::wstring> seenNames;
    std::unordered_set<std::wstring> seenTargets;
    std::vector<std::unique_ptr<AppItem>> uniqueApps;
    uniqueApps.reserve(allApps.size());

    for (auto& item : allApps) {
        std::wstring nameKey = ToLower(item->name);
        bool duplicate = seenNames.find(nameKey) != seenNames.end();

        if (!duplicate && !item->dedupKey.empty()) {
            if (seenTargets.find(item->dedupKey) != seenTargets.end()) {
                duplicate = true;
            }
        }

        if (duplicate) continue;

        seenNames.insert(nameKey);
        if (!item->dedupKey.empty()) {
            seenTargets.insert(item->dedupKey);
        }
        uniqueApps.push_back(std::move(item));
    }

    // 7. Sort alphabetically (case-insensitive) for a stable grid.
    std::sort(uniqueApps.begin(), uniqueApps.end(), [](const std::unique_ptr<AppItem>& a, const std::unique_ptr<AppItem>& b) {
        return a->searchKey < b->searchKey;
    });

    return uniqueApps;
}

} // namespace Drawer
