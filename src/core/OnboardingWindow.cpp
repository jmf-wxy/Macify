#include "OnboardingWindow.h"
#include "Backdrop.h"
#include "Version.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace Core {

struct StepInfo {
    const wchar_t* badge;
    const wchar_t* title;
    const wchar_t* subtitle;
    const wchar_t* tips[3];
};

static const StepInfo kSteps[5] = {
    {
        L"第 1 / 5 步 · 欢迎",
        L"欢迎使用 Macify 桌面美化套件",
        L"专为 Windows 10 / 11 打造的纯原生 C++20 + Direct2D 轻量级 Mac 风格桌面增强工具。",
        {
            L"• 极致轻量：静止待机 CPU 占用 0.00%，常驻内存仅约 9~15 MB",
            L"• 游戏智能休眠：检测到全屏游戏或全屏应用时自动暂停渲染并释放内存",
            L"• 绿色持久化：所有个性化设置保存在 config.json，升级不覆盖"
        }
    },
    {
        L"第 2 / 5 步 · 底部 Dock",
        L"丝滑放大的底部程序坞",
        L"默认集成启动台、资源管理器、回收站、设置与电源控制，常用软件一触即达。",
        {
            L"• 拖拽排序与移除：按住图标左右拖动调整顺序；向上拖出 Dock 松手即可伴随烟雾消除",
            L"• 智能窗口唤醒：图标下方圆点标示运行中应用，点击直接唤起已有窗口（Shift+点击新开）",
            L"• 智能自动隐藏：窗口遮挡 Dock 时自动收起，鼠标移至屏幕底部边缘即可唤出"
        }
    },
    {
        L"第 3 / 5 步 · 启动台 Launchpad",
        L"全局应用抽屉与秒级拼音搜索",
        L"自动索引桌面与开始菜单应用，支持文件拖入添加、右键永久屏蔽与防误删恢复。",
        {
            L"• 全局快捷键：随时随地按下 Alt + Space 即可一键呼出或收起启动台",
            L"• 拼音首字母秒搜：打开即自动聚焦搜索框，支持中文名与拼音首字母（如输入 wx 搜微信）",
            L"• 拖拽固定到 Dock：长按任意应用图标并拖到底部 Dock 栏即可吸附固定"
        }
    },
    {
        L"第 4 / 5 步 · 桌面小组件",
        L"高颜值毛玻璃桌面小组件",
        L"内置数字时钟、多磁盘容量仪表盘、CPU/内存实时监控、日历与桌面备忘录。",
        {
            L"• 自由拖拽摆放：按住键盘 Alt 键 + 鼠标左键即可拖动任意小组件，支持 10px 磁吸对齐",
            L"• 等比缩放调节：拖动小组件右下角圆点即可自由缩放大小，或可在设置中一键锁定防误触",
            L"• 备忘录交互：开启备忘录组件后，支持点击勾选完成、右上角 + 号新增以及双击编辑"
        }
    },
    {
        L"第 5 / 5 步 · 个性化与系统",
        L"主题外观与贴心系统集成",
        L"通过 Dock 上的“系统偏好设置”或右下角系统托盘图标，打造专属你的桌面美学。",
        {
            L"• 视觉主题预设：深邃黑、太空灰、冰晶玻璃、极光紫、液态玻璃（零底色）5 种主题与 4 种强调色实时切换",
            L"• 系统级沉浸体验：支持一键隐藏 Windows 原生任务栏、设置开机自启动",
            L"• 随时查看引导：后续可随时右键右下角系统托盘图标，重新打开本新手引导教程"
        }
    }
};

OnboardingWindow::OnboardingWindow()
    : m_hwnd(nullptr)
    , m_winWidth(760.0f)
    , m_winHeight(500.0f)
    , m_currentStep(0)
    , m_btnCloseRect{}
    , m_btnSkipRect{}
    , m_btnPrevRect{}
    , m_btnNextRect{}
    , m_hoveredBtn(-1)
    , m_hoveredDot(-1)
    , m_isDragging(false)
    , m_dragStartScreen{ 0, 0 }
    , m_winStartPos{ 0, 0 }
    , m_bgColor(D2D1::ColorF(0.09f, 0.10f, 0.13f, 0.97f))
    , m_cardColor(D2D1::ColorF(0.14f, 0.16f, 0.20f, 0.92f))
    , m_borderColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f))
    , m_accentColor(D2D1::ColorF(0.00f, 0.48f, 1.00f, 1.0f))
    , m_pBrushBg(nullptr)
    , m_pBrushCard(nullptr)
    , m_pBrushBorder(nullptr)
    , m_pBrushAccent(nullptr)
    , m_pBrushTextPrimary(nullptr)
    , m_pBrushTextSecondary(nullptr)
    , m_pBrushBtnSecondary(nullptr)
    , m_pBrushBtnHover(nullptr)
    , m_pBrushWhite(nullptr)
    , m_pFormatBadge(nullptr)
    , m_pFormatTitle(nullptr)
    , m_pFormatDesc(nullptr)
    , m_pFormatTip(nullptr)
    , m_pFormatButton(nullptr) {
}

OnboardingWindow::~OnboardingWindow() {
    if (m_pFormatButton) m_pFormatButton->Release();
    if (m_pFormatTip) m_pFormatTip->Release();
    if (m_pFormatDesc) m_pFormatDesc->Release();
    if (m_pFormatTitle) m_pFormatTitle->Release();
    if (m_pFormatBadge) m_pFormatBadge->Release();

    if (m_pBrushWhite) m_pBrushWhite->Release();
    if (m_pBrushBtnHover) m_pBrushBtnHover->Release();
    if (m_pBrushBtnSecondary) m_pBrushBtnSecondary->Release();
    if (m_pBrushTextSecondary) m_pBrushTextSecondary->Release();
    if (m_pBrushTextPrimary) m_pBrushTextPrimary->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushCard) m_pBrushCard->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

bool OnboardingWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MacifyOnboardingWindow";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OnboardingWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int availW = workArea.right - workArea.left;
    int availH = workArea.bottom - workArea.top;
    if (availW > 100) m_winWidth = (std::min)(760.0f, static_cast<float>(availW - 40));
    if (availH > 100) m_winHeight = (std::min)(500.0f, static_cast<float>(availH - 40));

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int posX = (screenW - static_cast<int>(m_winWidth)) / 2;
    int posY = (screenH - static_cast<int>(m_winHeight)) / 2;

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        CLASS_NAME,
        L"Macify 新手引导",
        WS_POPUP,
        posX,
        posY,
        static_cast<int>(m_winWidth),
        static_cast<int>(m_winHeight),
        nullptr,
        nullptr,
        GetModuleHandle(nullptr),
        this
    );

    if (!m_hwnd) return false;

    Core::RemoveWindowBorder(m_hwnd);
    if (!m_d2d.Initialize(m_hwnd)) return false;

    // 圆角裁剪的 DWM 毛玻璃，必须放在 Direct2D 渲染目标创建之后
    Core::EnableRoundedBlurBehind(m_hwnd, 0, 0,
        static_cast<int>(m_winWidth), static_cast<int>(m_winHeight), 20);

    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        rt->CreateSolidColorBrush(m_bgColor, &m_pBrushBg);
        rt->CreateSolidColorBrush(m_cardColor, &m_pBrushCard);
        rt->CreateSolidColorBrush(m_borderColor, &m_pBrushBorder);
        rt->CreateSolidColorBrush(m_accentColor, &m_pBrushAccent);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 0.99f, 0.98f), &m_pBrushTextPrimary);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.68f, 0.72f, 0.80f, 0.92f), &m_pBrushTextSecondary);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f), &m_pBrushBtnSecondary);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &m_pBrushBtnHover);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_pBrushWhite);
    }

    auto dw = m_d2d.GetDWriteFactory();
    if (dw) {
        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-CN", &m_pFormatBadge);
        if (m_pFormatBadge) {
            m_pFormatBadge->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pFormatBadge->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 22.0f, L"zh-CN", &m_pFormatTitle);

        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"zh-CN", &m_pFormatDesc);

        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-CN", &m_pFormatTip);

        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-CN", &m_pFormatButton);
        if (m_pFormatButton) {
            m_pFormatButton->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pFormatButton->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    return true;
}

void OnboardingWindow::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F cardBg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_bgColor = bg;
    m_cardColor = cardBg;
    m_borderColor = border;
    m_accentColor = accent;
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushCard) m_pBrushCard->SetColor(cardBg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(accent);
    if (m_hwnd && IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void OnboardingWindow::Show(bool resetToFirstStep) {
    if (!m_hwnd) return;
    if (resetToFirstStep) {
        m_currentStep = 0;
    }
    m_hoveredBtn = -1;
    m_hoveredDot = -1;

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int posX = (screenW - static_cast<int>(m_winWidth)) / 2;
    int posY = (screenH - static_cast<int>(m_winHeight)) / 2;
    SetWindowPos(m_hwnd, HWND_TOPMOST, posX, posY, static_cast<int>(m_winWidth), static_cast<int>(m_winHeight), SWP_SHOWWINDOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void OnboardingWindow::Close() {
    if (m_hwnd) {
        ShowWindow(m_hwnd, SW_HIDE);
    }
}

bool OnboardingWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void OnboardingWindow::FinishOnboarding() {
    Close();
    if (m_onFinish) {
        m_onFinish();
    }
}

void OnboardingWindow::DrawIllustration(ID2D1RenderTarget* rt, const D2D1_RECT_F& area, int step) {
    // Card container
    D2D1_ROUNDED_RECT cardRect = D2D1::RoundedRect(area, 16.0f, 16.0f);
    rt->FillRoundedRectangle(cardRect, m_pBrushCard);
    rt->DrawRoundedRectangle(cardRect, m_pBrushBorder, 1.0f);

    float cx = (area.left + area.right) * 0.5f;
    float cy = (area.top + area.bottom) * 0.5f;

    ID2D1SolidColorBrush* pAux = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.25f), &pAux);
    if (!pAux) return;

    if (step == 0) {
        // Welcome: Stylized Macify emblem
        D2D1_ROUNDED_RECT outer = D2D1::RoundedRect(D2D1::RectF(cx - 44.0f, cy - 44.0f, cx + 44.0f, cy + 44.0f), 22.0f, 22.0f);
        pAux->SetColor(D2D1::ColorF(m_accentColor.r, m_accentColor.g, m_accentColor.b, 0.22f));
        rt->FillRoundedRectangle(outer, pAux);
        rt->DrawRoundedRectangle(outer, m_pBrushAccent, 2.0f);

        // Mini dock inside emblem
        D2D1_ROUNDED_RECT miniDock = D2D1::RoundedRect(D2D1::RectF(cx - 28.0f, cy + 16.0f, cx + 28.0f, cy + 30.0f), 6.0f, 6.0f);
        pAux->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.25f));
        rt->FillRoundedRectangle(miniDock, pAux);

        // Mini widgets inside emblem
        D2D1_ROUNDED_RECT w1 = D2D1::RoundedRect(D2D1::RectF(cx - 26.0f, cy - 26.0f, cx - 2.0f, cy + 6.0f), 6.0f, 6.0f);
        D2D1_ROUNDED_RECT w2 = D2D1::RoundedRect(D2D1::RectF(cx + 4.0f, cy - 26.0f, cx + 26.0f, cy - 12.0f), 5.0f, 5.0f);
        D2D1_ROUNDED_RECT w3 = D2D1::RoundedRect(D2D1::RectF(cx + 4.0f, cy - 6.0f, cx + 26.0f, cy + 6.0f), 5.0f, 5.0f);
        rt->FillRoundedRectangle(w1, m_pBrushAccent);
        pAux->SetColor(D2D1::ColorF(0.25f, 0.82f, 0.55f, 0.85f));
        rt->FillRoundedRectangle(w2, pAux);
        pAux->SetColor(D2D1::ColorF(0.70f, 0.45f, 0.98f, 0.85f));
        rt->FillRoundedRectangle(w3, pAux);
    } else if (step == 1) {
        // Dock: Pill bar with magnified center icon & running dots
        float barW = 196.0f;
        float barH = 44.0f;
        D2D1_ROUNDED_RECT dockBar = D2D1::RoundedRect(D2D1::RectF(cx - barW / 2, cy - 6.0f, cx + barW / 2, cy - 6.0f + barH), 14.0f, 14.0f);
        pAux->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.10f));
        rt->FillRoundedRectangle(dockBar, pAux);
        rt->DrawRoundedRectangle(dockBar, m_pBrushBorder, 1.2f);

        const float sizes[5] = { 24.0f, 30.0f, 40.0f, 30.0f, 24.0f };
        const float xs[5] = { cx - 70.0f, cx - 38.0f, cx, cx + 38.0f, cx + 70.0f };
        const D2D1_COLOR_F cols[5] = {
            D2D1::ColorF(0.25f, 0.60f, 0.98f, 0.95f),
            D2D1::ColorF(0.95f, 0.42f, 0.35f, 0.95f),
            m_accentColor,
            D2D1::ColorF(0.22f, 0.80f, 0.48f, 0.95f),
            D2D1::ColorF(0.68f, 0.42f, 0.96f, 0.95f)
        };
        float baseline = cy + 28.0f;
        for (int i = 0; i < 5; ++i) {
            float sz = sizes[i];
            D2D1_ROUNDED_RECT ic = D2D1::RoundedRect(
                D2D1::RectF(xs[i] - sz / 2, baseline - sz, xs[i] + sz / 2, baseline),
                sz * 0.25f, sz * 0.25f
            );
            pAux->SetColor(cols[i]);
            rt->FillRoundedRectangle(ic, pAux);
            if (i == 1 || i == 2) {
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(xs[i], baseline + 5.5f), 2.2f, 2.2f), m_pBrushWhite);
            }
        }
    } else if (step == 2) {
        // Launchpad: Search bar + 4x2 app grid
        D2D1_ROUNDED_RECT searchBox = D2D1::RoundedRect(D2D1::RectF(cx - 72.0f, cy - 48.0f, cx + 72.0f, cy - 26.0f), 10.0f, 10.0f);
        pAux->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f));
        rt->FillRoundedRectangle(searchBox, pAux);
        rt->DrawRoundedRectangle(searchBox, m_pBrushAccent, 1.2f);

        const D2D1_COLOR_F gridCols[8] = {
            D2D1::ColorF(0.20f, 0.56f, 0.98f, 0.95f), D2D1::ColorF(0.96f, 0.35f, 0.38f, 0.95f),
            D2D1::ColorF(0.20f, 0.82f, 0.46f, 0.95f), D2D1::ColorF(0.98f, 0.65f, 0.16f, 0.95f),
            D2D1::ColorF(0.66f, 0.36f, 0.98f, 0.95f), D2D1::ColorF(0.18f, 0.78f, 0.90f, 0.95f),
            D2D1::ColorF(0.95f, 0.34f, 0.66f, 0.95f), m_accentColor
        };
        for (int r = 0; r < 2; ++r) {
            for (int c = 0; c < 4; ++c) {
                float ix = cx - 64.0f + c * 36.0f;
                float iy = cy - 10.0f + r * 34.0f;
                D2D1_ROUNDED_RECT tile = D2D1::RoundedRect(D2D1::RectF(ix, iy, ix + 24.0f, iy + 24.0f), 6.0f, 6.0f);
                pAux->SetColor(gridCols[r * 4 + c]);
                rt->FillRoundedRectangle(tile, pAux);
            }
        }
    } else if (step == 3) {
        // Widgets: Clock + SysMonitor + Calendar preview cards
        D2D1_ROUNDED_RECT clockCard = D2D1::RoundedRect(D2D1::RectF(cx - 76.0f, cy - 42.0f, cx + 76.0f, cy - 4.0f), 10.0f, 10.0f);
        pAux->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f));
        rt->FillRoundedRectangle(clockCard, pAux);
        rt->DrawRoundedRectangle(clockCard, m_pBrushBorder, 1.0f);
        if (m_pFormatButton) {
            rt->DrawTextW(L"20:58", 5, m_pFormatButton, clockCard.rect, m_pBrushTextPrimary);
        }

        D2D1_ROUNDED_RECT monCard = D2D1::RoundedRect(D2D1::RectF(cx - 76.0f, cy + 6.0f, cx + 76.0f, cy + 44.0f), 10.0f, 10.0f);
        rt->FillRoundedRectangle(monCard, pAux);
        rt->DrawRoundedRectangle(monCard, m_pBrushBorder, 1.0f);

        // Progress bars inside SysMonitor preview
        D2D1_ROUNDED_RECT track1 = D2D1::RoundedRect(D2D1::RectF(cx - 60.0f, cy + 18.0f, cx + 60.0f, cy + 24.0f), 3.0f, 3.0f);
        D2D1_ROUNDED_RECT fill1 = D2D1::RoundedRect(D2D1::RectF(cx - 60.0f, cy + 18.0f, cx + 12.0f, cy + 24.0f), 3.0f, 3.0f);
        pAux->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f));
        rt->FillRoundedRectangle(track1, pAux);
        rt->FillRoundedRectangle(fill1, m_pBrushAccent);

        D2D1_ROUNDED_RECT track2 = D2D1::RoundedRect(D2D1::RectF(cx - 60.0f, cy + 30.0f, cx + 60.0f, cy + 36.0f), 3.0f, 3.0f);
        D2D1_ROUNDED_RECT fill2 = D2D1::RoundedRect(D2D1::RectF(cx - 60.0f, cy + 30.0f, cx + 30.0f, cy + 36.0f), 3.0f, 3.0f);
        rt->FillRoundedRectangle(track2, pAux);
        pAux->SetColor(D2D1::ColorF(0.65f, 0.35f, 0.95f, 0.90f));
        rt->FillRoundedRectangle(fill2, pAux);
    } else {
        // Themes & System: 4 theme swatches + accent rings
        const D2D1_COLOR_F themes[4] = {
            D2D1::ColorF(0.09f, 0.10f, 0.12f, 1.0f),
            D2D1::ColorF(0.18f, 0.19f, 0.22f, 1.0f),
            D2D1::ColorF(0.18f, 0.26f, 0.36f, 1.0f),
            D2D1::ColorF(0.15f, 0.10f, 0.24f, 1.0f)
        };
        const D2D1_COLOR_F accents[4] = {
            D2D1::ColorF(0.00f, 0.48f, 1.00f, 1.0f),
            D2D1::ColorF(0.19f, 0.82f, 0.35f, 1.0f),
            D2D1::ColorF(0.69f, 0.32f, 0.87f, 1.0f),
            D2D1::ColorF(1.00f, 0.23f, 0.19f, 1.0f)
        };
        for (int i = 0; i < 4; ++i) {
            float sx = cx - 64.0f + i * 38.0f;
            D2D1_ROUNDED_RECT sw = D2D1::RoundedRect(D2D1::RectF(sx, cy - 30.0f, sx + 28.0f, cy + 2.0f), 8.0f, 8.0f);
            pAux->SetColor(themes[i]);
            rt->FillRoundedRectangle(sw, pAux);
            rt->DrawRoundedRectangle(sw, m_pBrushBorder, 1.2f);

            pAux->SetColor(accents[i]);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx + 14.0f, cy + 24.0f), 9.0f, 9.0f), pAux);
        }
    }

    pAux->Release();
}

void OnboardingWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;

    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    // Outer window background
    D2D1_ROUNDED_RECT winRect = D2D1::RoundedRect(
        D2D1::RectF(1.0f, 1.0f, m_winWidth - 1.0f, m_winHeight - 1.0f),
        20.0f, 20.0f
    );
    rt->FillRoundedRectangle(winRect, m_pBrushBg);
    rt->DrawRoundedRectangle(winRect, m_pBrushBorder, 1.2f);

    const StepInfo& info = kSteps[m_currentStep];

    // Top bar: Step badge + Close button
    D2D1_ROUNDED_RECT badgeRect = D2D1::RoundedRect(D2D1::RectF(32.0f, 24.0f, 178.0f, 50.0f), 13.0f, 13.0f);
    ID2D1SolidColorBrush* pBadgeBg = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(m_accentColor.r, m_accentColor.g, m_accentColor.b, 0.18f), &pBadgeBg);
    if (pBadgeBg) {
        rt->FillRoundedRectangle(badgeRect, pBadgeBg);
        pBadgeBg->Release();
    }
    rt->DrawRoundedRectangle(badgeRect, m_pBrushAccent, 1.0f);
    if (m_pFormatBadge) {
        rt->DrawTextW(info.badge, static_cast<UINT32>(wcslen(info.badge)), m_pFormatBadge, badgeRect.rect, m_pBrushTextPrimary);
    }

    m_btnCloseRect = D2D1::RectF(m_winWidth - 52.0f, 22.0f, m_winWidth - 24.0f, 50.0f);
    if (m_hoveredBtn == 0) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(m_btnCloseRect, 8.0f, 8.0f), m_pBrushBtnHover);
    }
    if (m_pFormatButton) {
        rt->DrawTextW(L"✕", 1, m_pFormatButton, m_btnCloseRect, m_pBrushTextSecondary);
    }

    // Center content: Illustration card on left, text & tips on right
    D2D1_RECT_F illuArea = D2D1::RectF(32.0f, 74.0f, 268.0f, m_winHeight - 92.0f);
    DrawIllustration(rt, illuArea, m_currentStep);

    float textLeft = 296.0f;
    float textRight = m_winWidth - 36.0f;
    if (m_pFormatTitle) {
        D2D1_RECT_F titleRect = D2D1::RectF(textLeft, 76.0f, textRight, 118.0f);
        rt->DrawTextW(info.title, static_cast<UINT32>(wcslen(info.title)), m_pFormatTitle, titleRect, m_pBrushTextPrimary);
    }
    if (m_pFormatDesc) {
        D2D1_RECT_F descRect = D2D1::RectF(textLeft, 122.0f, textRight, 178.0f);
        rt->DrawTextW(info.subtitle, static_cast<UINT32>(wcslen(info.subtitle)), m_pFormatDesc, descRect, m_pBrushTextSecondary);
    }

    float tipY = 192.0f;
    for (int i = 0; i < 3; ++i) {
        D2D1_ROUNDED_RECT tipBox = D2D1::RoundedRect(D2D1::RectF(textLeft, tipY, textRight, tipY + 62.0f), 10.0f, 10.0f);
        rt->FillRoundedRectangle(tipBox, m_pBrushBtnSecondary);
        if (m_pFormatTip) {
            D2D1_RECT_F tipTextRect = D2D1::RectF(textLeft + 14.0f, tipY + 10.0f, textRight - 14.0f, tipY + 54.0f);
            rt->DrawTextW(info.tips[i], static_cast<UINT32>(wcslen(info.tips[i])), m_pFormatTip, tipTextRect, m_pBrushTextPrimary);
        }
        tipY += 72.0f;
    }

    // Bottom bar: Skip (left), Step Dots (center), Prev + Next/Finish (right)
    float botTop = m_winHeight - 64.0f;
    float botBottom = m_winHeight - 26.0f;

    m_btnSkipRect = D2D1::RectF(32.0f, botTop, 116.0f, botBottom);
    if (m_hoveredBtn == 1) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(m_btnSkipRect, 9.0f, 9.0f), m_pBrushBtnSecondary);
    }
    if (m_pFormatButton) {
        rt->DrawTextW(L"跳过引导", 4, m_pFormatButton, m_btnSkipRect, m_pBrushTextSecondary);
    }

    // Step dots
    float dotCenterY = (botTop + botBottom) * 0.5f;
    float totalDotsW = 0.0f;
    for (int i = 0; i < TOTAL_STEPS; ++i) {
        totalDotsW += (i == m_currentStep) ? 24.0f : 8.0f;
        if (i + 1 < TOTAL_STEPS) totalDotsW += 8.0f;
    }
    float dotX = (m_winWidth - totalDotsW) * 0.5f;
    for (int i = 0; i < TOTAL_STEPS; ++i) {
        float w = (i == m_currentStep) ? 24.0f : 8.0f;
        D2D1_ROUNDED_RECT dotRect = D2D1::RoundedRect(
            D2D1::RectF(dotX, dotCenterY - 4.0f, dotX + w, dotCenterY + 4.0f),
            4.0f, 4.0f
        );
        if (i == m_currentStep) {
            rt->FillRoundedRectangle(dotRect, m_pBrushAccent);
        } else {
            rt->FillRoundedRectangle(dotRect, (m_hoveredDot == i) ? m_pBrushTextSecondary : m_pBrushBtnHover);
        }
        dotX += w + 8.0f;
    }

    // Next / Finish button
    m_btnNextRect = D2D1::RectF(m_winWidth - 146.0f, botTop, m_winWidth - 32.0f, botBottom);
    rt->FillRoundedRectangle(D2D1::RoundedRect(m_btnNextRect, 10.0f, 10.0f), m_pBrushAccent);
    if (m_hoveredBtn == 3) {
        rt->DrawRoundedRectangle(D2D1::RoundedRect(m_btnNextRect, 10.0f, 10.0f), m_pBrushWhite, 1.2f);
    }
    const wchar_t* nextText = (m_currentStep == TOTAL_STEPS - 1) ? L"开始体验" : L"下一步 →";
    if (m_pFormatButton) {
        rt->DrawTextW(nextText, static_cast<UINT32>(wcslen(nextText)), m_pFormatButton, m_btnNextRect, m_pBrushWhite);
    }

    // Prev button (only when step > 0)
    if (m_currentStep > 0) {
        m_btnPrevRect = D2D1::RectF(m_winWidth - 252.0f, botTop, m_winWidth - 158.0f, botBottom);
        rt->FillRoundedRectangle(D2D1::RoundedRect(m_btnPrevRect, 10.0f, 10.0f), (m_hoveredBtn == 2) ? m_pBrushBtnHover : m_pBrushBtnSecondary);
        if (m_pFormatButton) {
            rt->DrawTextW(L"← 上一步", 5, m_pFormatButton, m_btnPrevRect, m_pBrushTextPrimary);
        }
    } else {
        m_btnPrevRect = D2D1::RectF(0, 0, 0, 0);
    }

    m_d2d.EndDraw();
}

static bool PtInD2DRect(int x, int y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

void OnboardingWindow::OnMouseMove(int x, int y) {
    if (m_isDragging) {
        POINT cur;
        GetCursorPos(&cur);
        int nx = m_winStartPos.x + (cur.x - m_dragStartScreen.x);
        int ny = m_winStartPos.y + (cur.y - m_dragStartScreen.y);
        SetWindowPos(m_hwnd, nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }

    int newHoveredBtn = -1;
    if (PtInD2DRect(x, y, m_btnCloseRect)) newHoveredBtn = 0;
    else if (PtInD2DRect(x, y, m_btnSkipRect)) newHoveredBtn = 1;
    else if (m_currentStep > 0 && PtInD2DRect(x, y, m_btnPrevRect)) newHoveredBtn = 2;
    else if (PtInD2DRect(x, y, m_btnNextRect)) newHoveredBtn = 3;

    int newHoveredDot = -1;
    float botTop = m_winHeight - 64.0f;
    float botBottom = m_winHeight - 26.0f;
    float dotCenterY = (botTop + botBottom) * 0.5f;
    if (y >= dotCenterY - 10.0f && y <= dotCenterY + 10.0f) {
        float totalDotsW = 0.0f;
        for (int i = 0; i < TOTAL_STEPS; ++i) {
            totalDotsW += (i == m_currentStep) ? 24.0f : 8.0f;
            if (i + 1 < TOTAL_STEPS) totalDotsW += 8.0f;
        }
        float dotX = (m_winWidth - totalDotsW) * 0.5f;
        for (int i = 0; i < TOTAL_STEPS; ++i) {
            float w = (i == m_currentStep) ? 24.0f : 8.0f;
            if (x >= dotX - 3.0f && x <= dotX + w + 3.0f) {
                newHoveredDot = i;
                break;
            }
            dotX += w + 8.0f;
        }
    }

    if (newHoveredBtn != m_hoveredBtn || newHoveredDot != m_hoveredDot) {
        m_hoveredBtn = newHoveredBtn;
        m_hoveredDot = newHoveredDot;
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void OnboardingWindow::OnLButtonDown(int x, int y) {
    if (PtInD2DRect(x, y, m_btnCloseRect) ||
        PtInD2DRect(x, y, m_btnSkipRect) ||
        (m_currentStep > 0 && PtInD2DRect(x, y, m_btnPrevRect)) ||
        PtInD2DRect(x, y, m_btnNextRect) ||
        m_hoveredDot != -1) {
        return;
    }

    if (y <= 64) {
        m_isDragging = true;
        GetCursorPos(&m_dragStartScreen);
        RECT rc;
        GetWindowRect(m_hwnd, &rc);
        m_winStartPos = { rc.left, rc.top };
        SetCapture(m_hwnd);
    }
}

void OnboardingWindow::OnLButtonUp(int x, int y) {
    if (m_isDragging) {
        m_isDragging = false;
        if (GetCapture() == m_hwnd) ReleaseCapture();
        return;
    }

    if (PtInD2DRect(x, y, m_btnCloseRect) || PtInD2DRect(x, y, m_btnSkipRect)) {
        FinishOnboarding();
        return;
    }

    if (m_currentStep > 0 && PtInD2DRect(x, y, m_btnPrevRect)) {
        m_currentStep--;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }

    if (PtInD2DRect(x, y, m_btnNextRect)) {
        if (m_currentStep < TOTAL_STEPS - 1) {
            m_currentStep++;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else {
            FinishOnboarding();
        }
        return;
    }

    if (m_hoveredDot >= 0 && m_hoveredDot < TOTAL_STEPS) {
        m_currentStep = m_hoveredDot;
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void OnboardingWindow::OnKeyDown(WPARAM vk) {
    if (vk == VK_ESCAPE) {
        FinishOnboarding();
    } else if (vk == VK_RIGHT || vk == VK_RETURN || vk == VK_SPACE) {
        if (m_currentStep < TOTAL_STEPS - 1) {
            m_currentStep++;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else {
            FinishOnboarding();
        }
    } else if (vk == VK_LEFT) {
        if (m_currentStep > 0) {
            m_currentStep--;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }
}

LRESULT CALLBACK OnboardingWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OnboardingWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<OnboardingWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<OnboardingWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OnboardingWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_MOUSEMOVE:
        OnMouseMove(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_LBUTTONDOWN:
        OnLButtonDown(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_LBUTTONUP:
        OnLButtonUp(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_KEYDOWN:
        OnKeyDown(wParam);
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
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

} // namespace Core
