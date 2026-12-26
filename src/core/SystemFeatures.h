#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace Core {

// 系统级功能：桌面图标显隐、任务栏透明、静态壁纸轮播。均为进程内轻量实现。
class SystemFeatures {
public:
    static SystemFeatures& Instance();

    // 双击桌面隐藏/显示图标（切换 DefView 中 SysListView32 的可见性）
    void SetHideDesktopIcons(bool hide);
    bool QueryDesktopIconsVisible();

    // 任务栏透明：给任务栏加 layered 并设置一个较低 alpha
    void SetTaskbarTransparent(bool transparent, int alpha = 140);

    // 静态壁纸轮播：设置壁纸 + 定时切换（分钟）。传空文件夹停止。
    void ConfigureWallpaper(const std::wstring& folder, float intervalMinutes, bool enabled);
    void ApplyNextWallpaper(); // 供定时器调用
    std::wstring CurrentWallpaper() const { return m_currentWallpaper; }

private:
    SystemFeatures() = default;
    HWND FindDesktopListView();

private:
    std::wstring m_wallpaperFolder;
    std::wstring m_currentWallpaper;
    std::vector<std::wstring> m_wallpapers;
    size_t m_wallpaperIndex = 0;
    float m_intervalMinutes = 60.0f;
};

} // namespace Core
