#include "MediaController.h"
#include <algorithm>

namespace Core {

MediaController& MediaController::Instance() {
    static MediaController inst;
    return inst;
}

void MediaController::SendMediaKey(WORD vk) {
    // keybd_event 会向系统广播媒体键，由当前活动的媒体会话接收
    keybd_event(static_cast<BYTE>(vk), 0, 0, 0);
    keybd_event(static_cast<BYTE>(vk), 0, KEYEVENTF_KEYUP, 0);
}

void MediaController::PlayPause() { SendMediaKey(VK_MEDIA_PLAY_PAUSE); }
void MediaController::Next() { SendMediaKey(VK_MEDIA_NEXT_TRACK); }
void MediaController::Prev() { SendMediaKey(VK_MEDIA_PREV_TRACK); }

bool MediaController::IsMediaProcess(const std::wstring& exeName) {
    std::wstring lower = exeName;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
    const wchar_t* keywords[] = {
        L"spotify", L"qqmusic", L"neteasecloudmusic", L"cloudmusic", L"kugou",
        L"kuwo", L"music", L"foobar", L"aimp", L"itunes", L"groove", L"wmplayer",
        L"chrome", L"msedge", L"firefox", L"opera", L"brave", L"potplayer", L"vlc"
    };
    for (const auto* k : keywords) {
        if (lower.find(k) != std::wstring::npos) return true;
    }
    return false;
}

std::wstring MediaController::GetNowPlayingTitle() {
    HWND fg = GetForegroundWindow();
    if (!fg) return L"";
    wchar_t title[512] = {};
    int len = GetWindowTextW(fg, title, 512);
    if (len <= 0) return L"";

    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    std::wstring exeName;
    if (hProc) {
        wchar_t path[MAX_PATH] = {};
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(hProc, 0, path, &size)) {
            std::wstring full = path;
            size_t slash = full.find_last_of(L"\\/");
            exeName = (slash != std::wstring::npos) ? full.substr(slash + 1) : full;
        }
        CloseHandle(hProc);
    }

    if (!IsMediaProcess(exeName)) return L"";
    std::wstring t(title);
    // 去掉浏览器常见的 " - Google Chrome" / " - 个人资料 1" 后缀
    size_t sep = t.find_last_of(L"-—–|");
    if (sep != std::wstring::npos && sep > 2) {
        std::wstring tail = t.substr(sep + 1);
        // 保留包含歌手信息的标题（一般为 "歌曲 - 歌手"），仅剔除明显的浏览器后缀
        if (tail.find(L"Chrome") != std::wstring::npos ||
            tail.find(L"Edge") != std::wstring::npos ||
            tail.find(L"Firefox") != std::wstring::npos ||
            tail.find(L"个人资料") != std::wstring::npos) {
            t = t.substr(0, sep);
        }
    }
    return t;
}

bool MediaController::IsMediaAppForeground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;
    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    bool result = false;
    if (QueryFullProcessImageNameW(hProc, 0, path, &size)) {
        std::wstring full = path;
        size_t slash = full.find_last_of(L"\\/");
        std::wstring exeName = (slash != std::wstring::npos) ? full.substr(slash + 1) : full;
        result = IsMediaProcess(exeName);
    }
    CloseHandle(hProc);
    return result;
}

} // namespace Core
