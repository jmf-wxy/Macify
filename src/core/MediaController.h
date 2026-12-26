#pragma once
#include <windows.h>
#include <string>

namespace Core {

// 系统媒体会话控制器：
// - 通过全局媒体虚拟键（VK_MEDIA_*）控制当前 Windows 媒体会话，兼容 Spotify / QQ音乐 / 网易云 / 浏览器 等
// - 通过前台窗口标题近似读取"正在播放"信息，避免引入 MinGW 下不可用的 C++/WinRT (GSMTC) 依赖
class MediaController {
public:
    static MediaController& Instance();

    void PlayPause();
    void Next();
    void Prev();

    // 返回当前前台窗口标题作为媒体信息源；若前台窗口不是常见播放器则回退为空
    std::wstring GetNowPlayingTitle();
    bool IsMediaAppForeground();

private:
    MediaController() = default;
    void SendMediaKey(WORD vk);
    bool IsMediaProcess(const std::wstring& exeName);
};

} // namespace Core
