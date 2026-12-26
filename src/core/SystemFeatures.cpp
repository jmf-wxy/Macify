#include "SystemFeatures.h"
#include <algorithm>
#include <cstdlib>

namespace Core {

SystemFeatures& SystemFeatures::Instance() {
    static SystemFeatures inst;
    return inst;
}

HWND SystemFeatures::FindDesktopListView() {
    // Progman -> SHELLDLL_DefView -> SysListView32
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;
    HWND defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!defView) {
        // WorkerW 层级
        HWND worker = nullptr;
        while ((worker = FindWindowExW(nullptr, worker, L"WorkerW", nullptr)) != nullptr) {
            defView = FindWindowExW(worker, nullptr, L"SHELLDLL_DefView", nullptr);
            if (defView) break;
        }
    }
    if (!defView) return nullptr;
    return FindWindowExW(defView, nullptr, L"SysListView32", L"FolderView");
}

void SystemFeatures::SetHideDesktopIcons(bool hide) {
    HWND listView = FindDesktopListView();
    if (listView) ShowWindow(listView, hide ? SW_HIDE : SW_SHOW);
}

bool SystemFeatures::QueryDesktopIconsVisible() {
    HWND listView = FindDesktopListView();
    return listView ? (IsWindowVisible(listView) != FALSE) : true;
}

void SystemFeatures::SetTaskbarTransparent(bool transparent, int alpha) {
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!taskbar) return;
    LONG_PTR ex = GetWindowLongPtrW(taskbar, GWL_EXSTYLE);
    if (transparent) {
        SetWindowLongPtrW(taskbar, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(taskbar, 0, static_cast<BYTE>(std::clamp(alpha, 30, 255)), LWA_ALPHA);
    } else {
        SetLayeredWindowAttributes(taskbar, 0, 255, LWA_ALPHA);
        SetWindowLongPtrW(taskbar, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
    }
    // 副屏任务栏
    HWND sec = nullptr;
    while ((sec = FindWindowExW(nullptr, sec, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        LONG_PTR ex2 = GetWindowLongPtrW(sec, GWL_EXSTYLE);
        if (transparent) {
            SetWindowLongPtrW(sec, GWL_EXSTYLE, ex2 | WS_EX_LAYERED);
            SetLayeredWindowAttributes(sec, 0, static_cast<BYTE>(std::clamp(alpha, 30, 255)), LWA_ALPHA);
        } else {
            SetLayeredWindowAttributes(sec, 0, 255, LWA_ALPHA);
            SetWindowLongPtrW(sec, GWL_EXSTYLE, ex2 & ~WS_EX_LAYERED);
        }
    }
}

void SystemFeatures::ConfigureWallpaper(const std::wstring& folder, float intervalMinutes, bool enabled) {
    m_wallpaperFolder = folder;
    m_intervalMinutes = intervalMinutes <= 0 ? 1.0f : intervalMinutes;
    m_wallpapers.clear();
    m_wallpaperIndex = 0;

    if (!enabled || folder.empty()) return;
    std::wstring pattern = folder;
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern += L'\\';
    pattern += L"*.*";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring lower = fd.cFileName;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
        // Match the real file extension, not a substring (photo.jpg.bak is not an image).
        size_t dot = lower.find_last_of(L'.');
        std::wstring ext = (dot != std::wstring::npos) ? lower.substr(dot) : L"";
        if (ext == L".jpg" || ext == L".jpeg" || ext == L".png" || ext == L".bmp" || ext == L".webp") {
            m_wallpapers.push_back(folder + L"\\" + fd.cFileName);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    std::sort(m_wallpapers.begin(), m_wallpapers.end());

    if (!m_wallpapers.empty()) ApplyNextWallpaper();
}

void SystemFeatures::ApplyNextWallpaper() {
    if (m_wallpapers.empty()) return;
    const std::wstring& path = m_wallpapers[m_wallpaperIndex % m_wallpapers.size()];
    // 刷新注册表 + SPI，确保壁纸立即生效
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (PVOID)path.c_str(),
                          SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    m_currentWallpaper = path;
    m_wallpaperIndex = (m_wallpaperIndex + 1) % m_wallpapers.size();
}

} // namespace Core
