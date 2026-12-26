#pragma once
#include <windows.h>

namespace Core {

// 监听桌面空白处双击，用于切换桌面图标显隐。仅在启用时挂载低级鼠标钩子。
class DesktopDoubleClick {
public:
    static DesktopDoubleClick& Instance();
    void Enable(bool enable);
    bool IsEnabled() const { return m_enabled; }

private:
    DesktopDoubleClick() = default;
    static LRESULT CALLBACK MouseProc(int nCode, WPARAM wParam, LPARAM lParam);
    static bool IsDesktopWindow(HWND hwnd);

private:
    bool m_enabled = false;
    HHOOK m_hook = nullptr;
    DWORD m_lastClickTick = 0;
    POINT m_lastClickPos = {};
};

} // namespace Core
