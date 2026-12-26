#include "DesktopDoubleClick.h"
#include "SystemFeatures.h"
#include <cstdlib>

namespace Core {

DesktopDoubleClick& DesktopDoubleClick::Instance() {
    static DesktopDoubleClick inst;
    return inst;
}

bool DesktopDoubleClick::IsDesktopWindow(HWND hwnd) {
    if (!hwnd) return false;
    wchar_t cls[128] = {};
    GetClassNameW(hwnd, cls, 128);
    // 桌面图标列表所在窗口
    if (wcscmp(cls, L"SysListView32") == 0) return true;
    if (wcscmp(cls, L"SHELLDLL_DefView") == 0) return true;
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0) return true;
    return false;
}

LRESULT CALLBACK DesktopDoubleClick::MouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
    auto& self = DesktopDoubleClick::Instance();
    if (nCode >= 0 && wParam == WM_LBUTTONUP) {
        MSLLHOOKSTRUCT* p = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        HWND hwnd = WindowFromPoint(p->pt);
        if (IsDesktopWindow(hwnd)) {
            DWORD now = GetTickCount();
            bool doubleClick = (now - self.m_lastClickTick <= 350) &&
                (std::abs(p->pt.x - self.m_lastClickPos.x) < 6) &&
                (std::abs(p->pt.y - self.m_lastClickPos.y) < 6);
            if (doubleClick) {
                // 切换桌面图标显隐
                bool visible = SystemFeatures::Instance().QueryDesktopIconsVisible();
                SystemFeatures::Instance().SetHideDesktopIcons(visible);
                self.m_lastClickTick = 0;
            } else {
                self.m_lastClickTick = now;
                self.m_lastClickPos = p->pt;
            }
        }
    }
    return CallNextHookEx(self.m_hook, nCode, wParam, lParam);
}

void DesktopDoubleClick::Enable(bool enable) {
    if (enable == m_enabled) return;
    if (enable) {
        HINSTANCE hInst = GetModuleHandle(nullptr);
        m_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, hInst, 0);
        m_enabled = (m_hook != nullptr);
    } else {
        if (m_hook) { UnhookWindowsHookEx(m_hook); m_hook = nullptr; }
        m_enabled = false;
    }
}

} // namespace Core
