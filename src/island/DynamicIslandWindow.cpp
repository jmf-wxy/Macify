#include "DynamicIslandWindow.h"
#include "../core/MediaController.h"
#include "../core/Backdrop.h"
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace Island {

namespace {
static bool PtInRectF(int x, int y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}
static float Clamp(float v, float a, float b) { return (std::max)(a, (std::min)(v, b)); }
static float Lerp(float a, float b, float t) { return a + (b - a) * t; }
// easeOutCubic
static float Ease(float t) { t = Clamp(t, 0.0f, 1.0f); float u = 1.0f - t; return 1.0f - u * u * u; }
} // namespace

DynamicIslandWindow::DynamicIslandWindow()
    : m_hwnd(nullptr), m_enabled(true)
    , m_topOffset(6), m_collapsedW(190.0f), m_expandedW(460.0f)
    , m_collapsedH(42.0f), m_expandedH(128.0f)
    , m_winW(190.0f), m_winH(42.0f), m_screenW(1920)
    , m_lastWinW(0), m_lastWinH(0)
    , m_expandProgress(0.0f), m_targetExpand(0.0f)
    , m_animFrom(0.0f), m_animStart(0.0f), m_animDuration(220.0f)
    , m_hovered(false), m_hoverBtn(-1)
    , m_countdown(nullptr), m_weather(nullptr)
    , m_bgColor(D2D1::ColorF(0.02f, 0.02f, 0.03f, 0.92f))
    , m_cardColor(D2D1::ColorF(0.10f, 0.11f, 0.14f, 0.90f))
    , m_borderColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f))
    , m_accentColor(D2D1::ColorF(0.00f, 0.48f, 1.00f, 1.0f))
    , m_pBrushBg(nullptr), m_pBrushBorder(nullptr), m_pBrushAccent(nullptr)
    , m_pBrushText(nullptr), m_pBrushSubText(nullptr), m_pBrushWhite(nullptr)
    , m_pBrushBtnHover(nullptr), m_pBrushLive(nullptr)
    , m_pFormatTime(nullptr), m_pFormatDate(nullptr), m_pFormatTitle(nullptr), m_pFormatIcon(nullptr) {
}

DynamicIslandWindow::~DynamicIslandWindow() {
    if (m_pFormatIcon) m_pFormatIcon->Release();
    if (m_pFormatTitle) m_pFormatTitle->Release();
    if (m_pFormatDate) m_pFormatDate->Release();
    if (m_pFormatTime) m_pFormatTime->Release();
    if (m_pBrushLive) m_pBrushLive->Release();
    if (m_pBrushBtnHover) m_pBrushBtnHover->Release();
    if (m_pBrushWhite) m_pBrushWhite->Release();
    if (m_pBrushSubText) m_pBrushSubText->Release();
    if (m_pBrushText) m_pBrushText->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

bool DynamicIslandWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MacifyDynamicIsland";
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DynamicIslandWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    m_screenW = GetSystemMetrics(SM_CXSCREEN);
    if (m_screenW <= 0) m_screenW = 1920;
    int posX = (m_screenW - (int)m_collapsedW) / 2;

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE,
        CLASS_NAME,
        L"Macify Island",
        WS_POPUP,
        posX, m_topOffset,
        (int)m_collapsedW, (int)m_collapsedH,
        nullptr, nullptr, GetModuleHandle(nullptr), this
    );
    if (!m_hwnd) return false;

    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    Core::RemoveWindowBorder(m_hwnd);
    if (!m_d2d.Initialize(m_hwnd)) return false;
    // 毛玻璃区域按「展开态最大尺寸」固定设置一次，覆盖收起↔展开全过程。
    // 关键：DwmEnableBlurBehindWindow 会触发 DWM 合成树重建，非常重，绝不能放进每帧动画循环。
    Core::EnableRoundedBlurBehind(m_hwnd, 0, 0, (int)m_expandedW, (int)m_expandedH, 30);

    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        rt->CreateSolidColorBrush(m_bgColor, &m_pBrushBg);
        rt->CreateSolidColorBrush(m_borderColor, &m_pBrushBorder);
        rt->CreateSolidColorBrush(m_accentColor, &m_pBrushAccent);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 0.99f, 0.98f), &m_pBrushText);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.70f, 0.74f, 0.82f, 0.92f), &m_pBrushSubText);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_pBrushWhite);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f), &m_pBrushBtnHover);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.20f, 0.85f, 0.45f, 1.0f), &m_pBrushLive);
    }
    auto dw = m_d2d.GetDWriteFactory();
    if (dw) {
        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"zh-CN", &m_pFormatTime);
        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 10.5f, L"zh-CN", &m_pFormatDate);
        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"zh-CN", &m_pFormatTitle);
        if (m_pFormatTitle) {
            m_pFormatTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pFormatTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        dw->CreateTextFormat(L"Segoe UI Symbol", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"zh-CN", &m_pFormatIcon);
        if (m_pFormatIcon) {
            m_pFormatIcon->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pFormatIcon->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    SetTimer(m_hwnd, 1, 16, nullptr); // ~60fps 动画 & 0.9s 文本刷新
    UpdateLayout();
    return true;
}

void DynamicIslandWindow::SetPlacement(int topOffset, float collapsedW, float expandedW) {
    m_topOffset = topOffset;
    if (collapsedW > 0) m_collapsedW = collapsedW;
    if (expandedW > 0) m_expandedW = expandedW;
    if (m_hwnd) UpdateLayout();
}

void DynamicIslandWindow::SetEnabled(bool enable) {
    m_enabled = enable;
    if (!m_hwnd) return;
    if (!enable) {
        Show(false);
    } else {
        Show(true);
    }
}

void DynamicIslandWindow::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F cardBg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_bgColor = bg; m_cardColor = cardBg; m_borderColor = border; m_accentColor = accent;
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(accent);
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DynamicIslandWindow::Show(bool show) {
    if (!m_hwnd) return;
    if (show && m_enabled) ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    else ShowWindow(m_hwnd, SW_HIDE);
}

void DynamicIslandWindow::Close() {
    if (m_hwnd) KillTimer(m_hwnd, 1);
}

bool DynamicIslandWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void DynamicIslandWindow::UpdateLayout() {
    float e = Ease(m_expandProgress);
    m_winW = Lerp(m_collapsedW, m_expandedW, e);
    m_winH = Lerp(m_collapsedH, m_expandedH, e);

    int iw = std::max(1, (int)m_winW);
    int ih = std::max(1, (int)m_winH);
    // 仅在整数像素尺寸真正变化时才做 SetWindowPos / Resize / 圆角 region 重建。
    // 动画首尾很多帧尺寸取整后不变，跳过可显著减少 render target 重分配与窗口重排。
    if (iw != m_lastWinW || ih != m_lastWinH) {
        m_lastWinW = iw;
        m_lastWinH = ih;
        int posX = (m_screenW - iw) / 2;
        SetWindowPos(m_hwnd, HWND_TOPMOST, posX, m_topOffset,
            iw, ih, SWP_NOACTIVATE | SWP_NOZORDER | SWP_DEFERERASE);
        m_d2d.Resize((UINT)iw, (UINT)ih);
        UpdateWindowRegion();
    }
    InvalidateRect(m_hwnd, nullptr, FALSE); // 每帧都请求重绘（尺寸没变也要更新动画内容）
}

void DynamicIslandWindow::StartAnim(float target) {
    if (std::abs(target - m_targetExpand) < 0.001f)
        return; // 目标未变（含已到位），避免重启动画
    m_animFrom = m_expandProgress;      // 从当前进度起步，支持中途反向
    m_targetExpand = target;
    m_animStart = static_cast<float>(GetTickCount64());
    // 展开略慢更显从容，收起更快更跟手
    m_animDuration = (target > m_animFrom) ? 240.0f : 170.0f;
}

void DynamicIslandWindow::UpdateWindowRegion() {
    if (!m_hwnd) return;
    int radius = (int)Lerp(20.0f, 30.0f, Ease(m_expandProgress));
    HRGN rgn = CreateRoundRectRgn(0, 0, (int)m_winW + 1, (int)m_winH + 1, radius * 2, radius * 2);
    if (rgn) {
        SetWindowRgn(m_hwnd, rgn, TRUE); // 系统接管并在绘制后释放
    }
    // 注意：不要在这里调用 ApplyBlurRegion / DwmEnableBlurBehindWindow。
    // 它会重建 DWM 合成树，放进 60fps 循环会造成明显卡顿。毛玻璃已在 Create 时固定设置。
}

int DynamicIslandWindow::HitTestButton(int x, int y) const {
    float e = Ease(m_expandProgress);
    if (e < 0.5f) return -1;
    float cy = m_winH - 30.0f;
    if (y < cy - 18 || y > cy + 18) return -1;
    const float centers[3] = { m_winW * 0.5f - 46.0f, m_winW * 0.5f, m_winW * 0.5f + 46.0f };
    for (int i = 0; i < 3; ++i) {
        if (x >= centers[i] - 18 && x <= centers[i] + 18) return i;
    }
    return -1;
}

void DynamicIslandWindow::OnTimer() {
    // 主动轮询鼠标位置：动画缩放窗口时 WM_MOUSELEAVE 容易丢失，
    // 以 25fps 主动判断鼠标是否仍在胶囊内，确保离开后必定收起。
    POINT cursor;
    if (m_hwnd && GetCursorPos(&cursor)) {
        ScreenToClient(m_hwnd, &cursor);
        bool inside = (cursor.x >= 0 && cursor.x <= (int)m_winW &&
                       cursor.y >= 0 && cursor.y <= (int)m_winH);
        if (inside != m_hovered) {
            m_hovered = inside;
            StartAnim(inside ? 1.0f : 0.0f);
            if (!inside) m_hoverBtn = -1;
        }
        if (inside) m_hoverBtn = HitTestButton(cursor.x, cursor.y);
    }

    // 时间驱动动画：与帧率无关，固定时长内平滑到位，支持中途反向。
    if (std::abs(m_targetExpand - m_expandProgress) > 0.0005f) {
        float now = static_cast<float>(GetTickCount64());
        float t = (now - m_animStart) / m_animDuration;
        m_expandProgress = Lerp(m_animFrom, m_targetExpand, Ease(t));
        if (t >= 1.0f) m_expandProgress = m_targetExpand;
        UpdateLayout();
    }

    static ULONGLONG lastText = 0;
    ULONGLONG now = GetTickCount64();
    if (now - lastText >= 900) {
        lastText = now;
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t buf[16];
        swprintf_s(buf, L"%02d:%02d", st.wHour, st.wMinute);
        m_timeText = buf;
        const wchar_t* wd[] = { L"日", L"一", L"二", L"三", L"四", L"五", L"六" };
        swprintf_s(buf, L"%d月%d日 周%s", st.wMonth, st.wDay, wd[st.wDayOfWeek]);
        m_dateText = buf;

        m_mediaText = Core::MediaController::Instance().GetNowPlayingTitle();
        if (m_weather && m_weather->GetData().valid) {
            wchar_t wb[64];
            swprintf_s(wb, L"%.0f°C %s", m_weather->GetData().temperature,
                m_weather->GetData().city.c_str());
            m_weatherText = wb;
        } else {
            m_weatherText = L"";
        }
        // 倒数日：取最近的一个未来事件
        m_countdownText = L"";
        if (m_countdown) {
            auto events = m_countdown->GetItems();
            int best = INT_MAX; std::wstring bestTitle; int bestSign = 1;
            for (const auto& ev : events) {
                int sign = 0; int days = Widgets::CountdownWidget::DaysUntil(ev.date, sign);
                if (sign >= 0 && days < best) { best = days; bestTitle = ev.title; bestSign = sign; }
            }
            if (!bestTitle.empty()) {
                wchar_t cb[96];
                swprintf_s(cb, bestSign == 0 ? L"%s · 就是今天" : L"%s · 还有 %d 天", bestTitle.c_str(), best);
                m_countdownText = cb;
            }
        }
    }
}

void DynamicIslandWindow::OnMouseMove(int x, int y) {
    bool inside = (x >= 0 && x <= (int)m_winW && y >= 0 && y <= (int)m_winH);
    if (inside != m_hovered) {
        m_hovered = inside;
        StartAnim(inside ? 1.0f : 0.0f);
        if (!inside) m_hoverBtn = -1;
    }
    m_hoverBtn = inside ? HitTestButton(x, y) : -1;
}

void DynamicIslandWindow::OnLButtonDown(int x, int y) {
    int btn = HitTestButton(x, y);
    if (btn == 0) Core::MediaController::Instance().Prev();
    else if (btn == 1) Core::MediaController::Instance().PlayPause();
    else if (btn == 2) Core::MediaController::Instance().Next();
}

void DynamicIslandWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;
    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    float radius = Lerp(20.0f, 30.0f, Ease(m_expandProgress));
    D2D1_ROUNDED_RECT capsule = D2D1::RoundedRect(
        D2D1::RectF(0.5f, 0.5f, m_winW - 0.5f, m_winH - 0.5f), radius, radius);
    if (m_pBrushBg) rt->FillRoundedRectangle(capsule, m_pBrushBg);
    if (m_pBrushBorder) rt->DrawRoundedRectangle(capsule, m_pBrushBorder, 1.0f);

    float e = Ease(m_expandProgress);

    // 收起态：左侧绿点 + 时间 + 日期（整组在胶囊内水平居中、垂直居中）
    if (e < 0.85f) {
        // 播放指示点（有媒体在前台时亮）
        bool live = Core::MediaController::Instance().IsMediaAppForeground();
        if (live && m_pBrushLive) {
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(14.0f, m_winH / 2.0f), 3.2f, 3.2f), m_pBrushLive);
        }

        // 实测两段文字宽度，把「时间 + 间距 + 日期」作为一个整体在胶囊内居中。
        // 用 DWrite TextLayout 测量（MinGW 的 ID2D1HwndRenderTarget 未暴露 MeasureText）。
        // 文字内容 900ms 才更新一次，用缓存避免 60fps 每帧重复创建 TextLayout。
        static std::wstring s_cachedTime, s_cachedDate;
        static float s_wTime = 0.0f, s_wDate = 0.0f;
        if (s_cachedTime != m_timeText || s_cachedDate != m_dateText) {
            s_cachedTime = m_timeText;
            s_cachedDate = m_dateText;
            auto dw = m_d2d.GetDWriteFactory();
            if (dw) {
                IDWriteTextLayout* lay = nullptr;
                if (m_pFormatTime && SUCCEEDED(dw->CreateTextLayout(
                        m_timeText.c_str(), (UINT32)m_timeText.length(), m_pFormatTime, 2000.0f, 2000.0f, &lay))) {
                    DWRITE_TEXT_METRICS m = {};
                    lay->GetMetrics(&m);
                    s_wTime = m.width;
                    lay->Release();
                }
                lay = nullptr;
                if (m_pFormatDate && SUCCEEDED(dw->CreateTextLayout(
                        m_dateText.c_str(), (UINT32)m_dateText.length(), m_pFormatDate, 2000.0f, 2000.0f, &lay))) {
                    DWRITE_TEXT_METRICS m = {};
                    lay->GetMetrics(&m);
                    s_wDate = m.width;
                    lay->Release();
                }
            }
        }
        float wTime = s_wTime, wDate = s_wDate;
        float hTime = 19.0f, hDate = 13.0f;

        const float gap = 10.0f;
        float total = wTime + gap + wDate;
        float areaL = live ? 24.0f : 6.0f;   // 有绿点时为其留出左侧空间
        float areaR = 6.0f;
        float startX = areaL + (m_collapsedW - areaL - areaR - total) * 0.5f;
        if (startX < areaL) startX = areaL;

        float timeY = (m_collapsedH - hTime) * 0.5f;
        float dateY = (m_collapsedH - hDate) * 0.5f;

        if (m_pFormatTime && m_pBrushText) {
            D2D1_RECT_F tr = D2D1::RectF(startX, timeY, startX + wTime + 2.0f, timeY + hTime + 2.0f);
            rt->DrawTextW(m_timeText.c_str(), (UINT32)m_timeText.length(), m_pFormatTime, tr, m_pBrushText);
        }
        if (m_pFormatDate && m_pBrushSubText) {
            float dx = startX + wTime + gap;
            D2D1_RECT_F dr = D2D1::RectF(dx, dateY, dx + wDate + 2.0f, dateY + hDate + 2.0f);
            rt->DrawTextW(m_dateText.c_str(), (UINT32)m_dateText.length(), m_pFormatDate, dr, m_pBrushSubText);
        }
    }

    // 展开态：三行信息 + 媒体按钮
    if (e > 0.15f) {
        float y1 = 12.0f, y2 = 36.0f, y3 = 58.0f;
        if (m_pFormatTitle && m_pBrushText) {
            D2D1_RECT_F r1 = D2D1::RectF(20.0f, y1, m_winW - 20.0f, y1 + 22.0f);
            const wchar_t* mt = m_mediaText.empty() ? L"♪ 未在播放" : m_mediaText.c_str();
            rt->DrawTextW(mt, (UINT32)wcslen(mt), m_pFormatTitle, r1, m_pBrushText);
        }
        if (m_pFormatDate && m_pBrushSubText) {
            if (!m_weatherText.empty()) {
                D2D1_RECT_F r2 = D2D1::RectF(20.0f, y2, m_winW - 20.0f, y2 + 18.0f);
                rt->DrawTextW(m_weatherText.c_str(), (UINT32)m_weatherText.length(), m_pFormatDate, r2, m_pBrushAccent);
            }
            if (!m_countdownText.empty()) {
                D2D1_RECT_F r3 = D2D1::RectF(20.0f, y3, m_winW - 20.0f, y3 + 18.0f);
                rt->DrawTextW(m_countdownText.c_str(), (UINT32)m_countdownText.length(), m_pFormatDate, r3, m_pBrushSubText);
            }
        }
        // 媒体控制按钮
        const float centers[3] = { m_winW * 0.5f - 46.0f, m_winW * 0.5f, m_winW * 0.5f + 46.0f };
        const wchar_t* icons[3] = { L"⏮", L"⏯", L"⏭" };
        float cy = m_winH - 30.0f;
        for (int i = 0; i < 3; ++i) {
            D2D1_RECT_F r = D2D1::RectF(centers[i] - 18, cy - 18, centers[i] + 18, cy + 18);
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 18.0f, 18.0f);
            ID2D1SolidColorBrush* brush = (i == 1) ? m_pBrushAccent :
                ((m_hoverBtn == i) ? m_pBrushBtnHover : nullptr);
            if (brush) rt->FillRoundedRectangle(rr, brush);
            if (m_pFormatIcon) {
                rt->DrawTextW(icons[i], (UINT32)wcslen(icons[i]), m_pFormatIcon, r,
                    (i == 1) ? m_pBrushWhite : m_pBrushSubText);
            }
        }
    }

    m_d2d.EndDraw();
}

LRESULT CALLBACK DynamicIslandWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DynamicIslandWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<DynamicIslandWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<DynamicIslandWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }
    if (pThis) return pThis->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DynamicIslandWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TIMER:
        OnTimer();
        return 0;
    case WM_MOUSEMOVE:
        OnMouseMove(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_MOUSELEAVE:
        if (m_hovered) {
            m_hovered = false;
            StartAnim(0.0f);
            m_hoverBtn = -1;
        }
        return 0;
    case WM_LBUTTONDOWN:
        OnLButtonDown(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(m_hwnd, &ps);
        Render();
        EndPaint(m_hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        KillTimer(m_hwnd, 1);
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

} // namespace Island
