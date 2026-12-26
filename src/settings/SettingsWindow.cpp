#include "SettingsWindow.h"
#include "../core/Backdrop.h"
#include "../core/Version.h"
#include "../core/InputBox.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <shlobj.h>
#include <commdlg.h>

// 弹出文件夹选择对话框，返回所选路径（取消返回 false）
static bool PickFolder(HWND hwnd, const wchar_t* title, std::wstring& out) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = hwnd;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t path[MAX_PATH] = {};
    if (SHGetPathFromIDListW(pidl, path)) {
        out = path;
        CoTaskMemFree(pidl);
        return true;
    }
    CoTaskMemFree(pidl);
    return false;
}

// 已隐藏应用在设置页最多直接列出多少项（其余用「恢复全部」）
static constexpr size_t kHiddenVisible = 10;

// 把 hiddenApps 里的条目（应用名或完整路径）压缩成适合按钮的短标签
static std::wstring ShortenHiddenEntry(const std::wstring& entry) {
    std::wstring label = entry;
    size_t slash = label.find_last_of(L"\\/");
    if (slash != std::wstring::npos) label = label.substr(slash + 1);
    auto stripExt = [&label](const wchar_t* ext) {
        size_t n = wcslen(ext);
        if (label.size() > n) {
            std::wstring tail = label.substr(label.size() - n);
            std::transform(tail.begin(), tail.end(), tail.begin(), ::towlower);
            if (tail == ext) label = label.substr(0, label.size() - n);
        }
    };
    stripExt(L".exe"); stripExt(L".lnk"); stripExt(L".url");
    if (label.size() > 16) label = label.substr(0, 15) + L"…";
    return label;
}

namespace Settings {

// ---- Layout grid ----------------------------------------------------------
// 默认窗口 920 x 900：侧栏 220 | 间距 28 | 卡片 640 | 右边距 32 = 920
constexpr float kSidebarW = 220.0f;
constexpr float kContentX = 248.0f;
constexpr float kContentRightPad = 32.0f;
constexpr float kContentY = 30.0f;
constexpr float kHeaderH = 56.0f;     // 页标题 + 副标题占用的高度，卡片从其下方开始
constexpr float kCardW = 640.0f;      // 默认宽度下的卡片宽（也是按钮行的等比缩放基准）
constexpr float kSegW = 264.0f;       // 4 项分段控件宽度
constexpr float kThemeSegW = 360.0f;  // 5 项主题分段控件宽度（每项 72px）
constexpr float kSegH = 28.0f;
constexpr float kTrackOffset = 265.0f;
constexpr float kTrackW = 175.0f;
constexpr float kRowGap = 10.0f;
// 侧栏标签
constexpr float kTabX = 14.0f;
constexpr float kTabY = 64.0f;
constexpr float kTabW = 192.0f;
constexpr float kTabH = 40.0f;
constexpr float kTabStep = 48.0f;
constexpr int   kTabCount = 6;

// 分段控件矩形：绘制与点击命中共用同一套几何，避免两侧偏移不一致。
static D2D1_RECT_F SegmentRect(float x, float y, float w, float h, float segW) {
    float segX = x + w - segW - 16.0f;
    float segY = y + (h - kSegH) * 0.5f;
    return D2D1::RectF(segX, segY, segX + segW, segY + kSegH);
}

// 多按钮行按 640px 基准宽度等比缩放，窗口变窄时最后一个按钮也不会溢出卡片。
static float RefX(float contentX, float cardW, float refX) { return contentX + refX * (cardW / kCardW); }
static float RefW(float cardW, float refW) { return refW * (cardW / kCardW); }

float SettingsWindow::ContentWidth() const {
    float w = m_winWidth - kContentX - kContentRightPad;
    return (std::max)(560.0f, w);
}

static std::wstring GetExecutableDir() {
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring path = exePath;
    size_t lastSlash = path.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos) {
        return path.substr(0, lastSlash);
    }
    return L".";
}

SettingsWindow::SettingsWindow()
    : m_hwnd(nullptr)
    , m_winWidth(920.0f)
    , m_winHeight(900.0f)
    , m_activeTab(0)
    , m_hoveredTab(-1)
    , m_activeSlider(-1)
    , m_hoveredButton(-1)
    , m_mouseX(-1)
    , m_mouseY(-1)
    , m_widgetsScrollY(0.0f)
    , m_widgetsScrollMax(0.0f)
    , m_pBrushBg(nullptr)
    , m_pBrushSidebarBg(nullptr)
    , m_pBrushCardBg(nullptr)
    , m_pBrushBorder(nullptr)
    , m_pBrushTextTitle(nullptr)
    , m_pBrushTextDesc(nullptr)
    , m_pBrushAccent(nullptr)
    , m_pBrushToggleOff(nullptr)
    , m_pBrushWhite(nullptr)
    , m_pFormatTitle(nullptr)
    , m_pFormatSubtitle(nullptr)
    , m_pFormatItemTitle(nullptr)
    , m_pFormatItemDesc(nullptr)
    , m_pFormatTab(nullptr)
    , m_pFormatButton(nullptr) {
}

SettingsWindow::~SettingsWindow() {
    if (m_pFormatButton) m_pFormatButton->Release();
    if (m_pFormatTab) m_pFormatTab->Release();
    if (m_pFormatItemDesc) m_pFormatItemDesc->Release();
    if (m_pFormatItemTitle) m_pFormatItemTitle->Release();
    if (m_pFormatSubtitle) m_pFormatSubtitle->Release();
    if (m_pFormatTitle) m_pFormatTitle->Release();

    if (m_pBrushWhite) m_pBrushWhite->Release();
    if (m_pBrushToggleOff) m_pBrushToggleOff->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushTextDesc) m_pBrushTextDesc->Release();
    if (m_pBrushTextTitle) m_pBrushTextTitle->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushCardBg) m_pBrushCardBg->Release();
    if (m_pBrushSidebarBg) m_pBrushSidebarBg->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

bool SettingsWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MacDesktopSettingsWindow";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SettingsWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    // Fit inside the work area on small / high-DPI screens, then center there.
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    float availW = static_cast<float>(workArea.right - workArea.left);
    float availH = static_cast<float>(workArea.bottom - workArea.top);
    if (availW > 200.0f && m_winWidth > availW - 24.0f) {
        m_winWidth = (std::max)(840.0f, availW - 24.0f);
    }
    if (availH > 200.0f && m_winHeight > availH - 24.0f) {
        m_winHeight = (std::max)(620.0f, availH - 24.0f);
    }
    int posX = workArea.left + static_cast<int>((availW - m_winWidth) / 2.0f);
    int posY = workArea.top + static_cast<int>((availH - m_winHeight) / 2.0f);

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        CLASS_NAME,
        L"Mac 偏好设置",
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

    // Remove window border and enable clean transparent alpha channel without gray acrylic corner artifacts
    Core::RemoveWindowBorder(m_hwnd);

    if (!m_d2d.Initialize(m_hwnd)) return false;

    // 圆角裁剪的 DWM 毛玻璃（卡片圆角 16px），模糊只出现在窗口圆角卡片内。
    // 必须放在 Direct2D 渲染目标创建之后，否则会被初始化过程重置。
    Core::EnableRoundedBlurBehind(m_hwnd, 0, 0,
        static_cast<int>(m_winWidth), static_cast<int>(m_winHeight), 16);

    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        rt->CreateSolidColorBrush(D2D1::ColorF(0.11f, 0.12f, 0.15f, 0.98f), &m_pBrushBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.11f, 0.98f), &m_pBrushSidebarBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.045f), &m_pBrushCardBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.10f), &m_pBrushBorder);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.96f, 0.98f, 0.98f), &m_pBrushTextTitle);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.58f, 0.62f, 0.69f, 0.90f), &m_pBrushTextDesc);
        rt->CreateSolidColorBrush(GetAccentColor(), &m_pBrushAccent);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.22f, 0.23f, 0.26f, 0.95f), &m_pBrushToggleOff);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_pBrushWhite);
        ApplyTheme();
    }

    auto dwrite = m_d2d.GetDWriteFactory();
    if (dwrite) {
        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 23.0f, L"zh-CN", &m_pFormatTitle);
        if (m_pFormatTitle) {
            m_pFormatTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"zh-CN", &m_pFormatSubtitle);
        if (m_pFormatSubtitle) {
            m_pFormatSubtitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"zh-CN", &m_pFormatItemTitle);
        if (m_pFormatItemTitle) {
            m_pFormatItemTitle->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            m_pFormatItemTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"zh-CN", &m_pFormatItemDesc);
        if (m_pFormatItemDesc) {
            m_pFormatItemDesc->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            m_pFormatItemDesc->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-CN", &m_pFormatTab);
        if (m_pFormatTab) {
            m_pFormatTab->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"zh-CN", &m_pFormatButton);
        if (m_pFormatButton) {
            m_pFormatButton->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pFormatButton->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    return true;
}

void SettingsWindow::Show(bool show) {
    if (m_hwnd) {
        ShowWindow(m_hwnd, show ? SW_SHOW : SW_HIDE);
        if (show) {
            SetForegroundWindow(m_hwnd);
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }
}

bool SettingsWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void SettingsWindow::SyncConfig(const AppConfig& cfg) {
    m_config = cfg;
    ApplyTheme();
}

void SettingsWindow::ApplyTheme() {
    ThemePalette p = GetThemePalette(m_config.themePreset, m_config.accentColor, m_config.dockBgOpacity, m_config.widgetOpacity);
    // 普通主题：设置面板使用完全不透明的纯色背景（主背景与侧边栏强制 alpha=1.0），
    // 卡片高光层仍为半透明，叠加在不透明底色上即为纯色卡片。
    // 液态玻璃（预设 4）：必须保持调色板里的零 alpha，不能强制不透明，
    // 由 Create() 中开启的 DWM 圆角模糊直接透出桌面 —— 完全没有背景色。
    D2D1_COLOR_F windowBg = p.windowBg;
    D2D1_COLOR_F sidebarBg = p.sidebarBg;
    if (m_config.themePreset != 4) {
        windowBg.a = 1.0f;
        sidebarBg.a = 1.0f;
    }
    if (m_pBrushBg) m_pBrushBg->SetColor(windowBg);
    if (m_pBrushSidebarBg) m_pBrushSidebarBg->SetColor(sidebarBg);
    if (m_pBrushCardBg) m_pBrushCardBg->SetColor(p.cardBg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(p.border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(p.accent);
    if (m_hwnd) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

D2D1_COLOR_F SettingsWindow::GetAccentColor() const {
    switch (m_config.accentColor) {
        case 1: return D2D1::ColorF(0.188f, 0.820f, 0.345f, 1.0f); // 翡翠绿 #30D158
        case 2: return D2D1::ColorF(0.749f, 0.353f, 0.949f, 1.0f); // 霓虹紫 #BF5AF2
        case 3: return D2D1::ColorF(1.000f, 0.271f, 0.227f, 1.0f); // 珊瑚红 #FF453A
        default: return D2D1::ColorF(0.039f, 0.518f, 1.000f, 1.0f); // Mac经典蓝 #0A84FF
    }
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<SettingsWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(m_hwnd, &ps);
            Render();
            EndPaint(m_hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            OnLButtonDown(x, y);
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            OnLButtonUp(x, y);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            OnMouseMove(x, y);
            return 0;
        }
        case WM_KEYDOWN: {
            OnKeyDown(wParam);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (m_activeTab == 3) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                OnMouseWheel(delta);
                return 0;
            }
            break;
        }
        case WM_DESTROY: {
            m_hwnd = nullptr;
            return 0;
        }
    }
    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

void SettingsWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;

    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    // Outer rounded card (clean, non-artifacting true macOS window curvature)
    D2D1_ROUNDED_RECT mainCard = D2D1::RoundedRect(
        D2D1::RectF(0.0f, 0.0f, m_winWidth, m_winHeight),
        16.0f, 16.0f
    );
    rt->FillRoundedRectangle(mainCard, m_pBrushBg);
    rt->DrawRoundedRectangle(mainCard, m_pBrushBorder, 1.0f);

    // 1. Sidebar background
    float sidebarW = kSidebarW;
    D2D1_ROUNDED_RECT sideCard = D2D1::RoundedRect(
        D2D1::RectF(0.0f, 0.0f, sidebarW, m_winHeight),
        16.0f, 16.0f
    );
    rt->FillRoundedRectangle(sideCard, m_pBrushSidebarBg);
    rt->DrawLine(D2D1::Point2F(sidebarW, 0.0f), D2D1::Point2F(sidebarW, m_winHeight), m_pBrushBorder, 1.0f);

    // 2. Header and Mac buttons
    DrawHeader(rt);

    // 3. Left tabs
    DrawSidebar(rt);

    // 4. Right content area
    DrawTabContent(rt);

    m_d2d.EndDraw();
}

void SettingsWindow::DrawHeader(ID2D1RenderTarget* rt) {
    // Mac Window control dots
    float cy = 25.0f;
    float r = 6.0f;

    // Red (Close)
    ID2D1SolidColorBrush* pBrushRed = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.36f, 0.34f, 1.0f), &pBrushRed);
    if (pBrushRed) {
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(22.0f, cy), r, r), pBrushRed);
        pBrushRed->Release();
    }

    // Yellow (Minimize)
    ID2D1SolidColorBrush* pBrushYellow = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.76f, 0.20f, 1.0f), &pBrushYellow);
    if (pBrushYellow) {
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(42.0f, cy), r, r), pBrushYellow);
        pBrushYellow->Release();
    }

    // Green (Disabled/Placeholder)
    ID2D1SolidColorBrush* pBrushGreen = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.18f, 0.80f, 0.35f, 1.0f), &pBrushGreen);
    if (pBrushGreen) {
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(62.0f, cy), r, r), pBrushGreen);
        pBrushGreen->Release();
    }

    // Window title in header (strictly aligned and vertically centered with dots)
    if (m_pFormatItemTitle && m_pBrushTextTitle) {
        D2D1_RECT_F titleRect = D2D1::RectF(88.0f, cy - 14.0f, kSidebarW - 8.0f, cy + 14.0f);
        rt->DrawTextW(L"系统偏好设置", 6, m_pFormatItemTitle, titleRect, m_pBrushTextTitle);
    }
}

void SettingsWindow::DrawSidebar(ID2D1RenderTarget* rt) {
    const wchar_t* tabNames[] = {
        L"🖥️  常规与系统",
        L"⚓  底部 Dock 栏",
        L"🚀  应用启动台",
        L"🧩  桌面小组件",
        L"🎨  个性化主题",
        L"⚙️  配置与关于"
    };

    float tabY = kTabY;
    float tabH = kTabH;
    float tabW = kTabW;
    float tabX = kTabX;

    for (int i = 0; i < kTabCount; ++i) {
        D2D1_ROUNDED_RECT tabPill = D2D1::RoundedRect(
            D2D1::RectF(tabX, tabY, tabX + tabW, tabY + tabH),
            8.0f, 8.0f
        );

        if (i == m_activeTab) {
            if (m_pBrushAccent) m_pBrushAccent->SetColor(GetAccentColor());
            rt->FillRoundedRectangle(tabPill, m_pBrushAccent);
        } else if (i == m_hoveredTab) {
            ID2D1SolidColorBrush* pHover = nullptr;
            rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.07f), &pHover);
            if (pHover) {
                rt->FillRoundedRectangle(tabPill, pHover);
                pHover->Release();
            }
        }

        if (m_pFormatTab) {
            D2D1_RECT_F textRect = D2D1::RectF(tabX + 16.0f, tabY, tabX + tabW - 8.0f, tabY + tabH);
            rt->DrawTextW(tabNames[i], static_cast<UINT32>(wcslen(tabNames[i])), m_pFormatTab, textRect, (i == m_activeTab) ? m_pBrushWhite : m_pBrushTextTitle);
        }

        tabY += kTabStep;
    }

    // Subtle version footer at bottom of sidebar
    if (m_pFormatItemDesc && m_pBrushTextDesc) {
        std::wstring verText = L"Macify v" + std::wstring(APP_VERSION_WSTRING);
        D2D1_RECT_F verRect = D2D1::RectF(kTabX + 6.0f, m_winHeight - 36.0f, kSidebarW - 16.0f, m_winHeight - 14.0f);
        rt->DrawTextW(verText.c_str(), static_cast<UINT32>(verText.length()), m_pFormatItemDesc, verRect, m_pBrushTextDesc);
    }
}

void SettingsWindow::DrawTabContent(ID2D1RenderTarget* rt) {
    float contentX = kContentX;
    float contentY = kContentY;

    switch (m_activeTab) {
        case 0: DrawGeneralTab(rt, contentX, contentY); break;
        case 1: DrawDockTab(rt, contentX, contentY); break;
        case 2: DrawDrawerTab(rt, contentX, contentY); break;
        case 3: DrawWidgetsTab(rt, contentX, contentY); break;
        case 4: DrawAppearanceTab(rt, contentX, contentY); break;
        case 5: DrawAboutTab(rt, contentX, contentY); break;
    }
}

void SettingsWindow::DrawGeneralTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    // Title
    rt->DrawTextW(L"常规与系统", 5, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    rt->DrawTextW(L"管理自启动、原生任务栏智能托管与游戏全屏休眠机制", 24, m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 550.0f, contentY + 48.0f), m_pBrushTextDesc);

    float cardY = contentY + kHeaderH;
    float cardW = ContentWidth();
    float cardH = 54.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"开机自动启动", L"随 Windows 用户登录自动无感启动桌面套件", m_config.autoStart, 1);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"智能隐藏 Windows 原生任务栏", L"自动隐藏原生底部任务栏，尽享沉浸式纯净 Mac 桌面体验", m_config.hideWindowsTaskbar, 2);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"全屏与游戏模式自动休眠", L"检测到全屏应用或大型 3D 游戏时，立即暂停渲染定时器以节省 CPU 与显卡", m_config.gameModeSuspend, 3);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"常驻系统托盘控制图标", L"在任务栏右下角托盘区保留程序控制图标与快捷管理入口", m_config.showTrayIcon, 4);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"拖拽固定应用即时气泡提醒", L"从应用启动台拖拽图标至底部 Dock 栏固定成功时显示系统提示", m_config.notifyOnAppDrop, 5);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"灵动岛 (顶部胶囊)", L"屏幕顶部居中胶囊：常显时间日期，悬停展开媒体控制 / 天气 / 倒数日", m_config.islandEnabled, 20);
}

void SettingsWindow::DrawDockTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    rt->DrawTextW(L"底部 Dock 栏精细控制", 12, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    rt->DrawTextW(L"实时调节 Dock 图标尺寸、高斯钟形放大曲线、边距与自动避让策略", 33, m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 550.0f, contentY + 48.0f), m_pBrushTextDesc);

    float cardY = contentY + kHeaderH;
    float cardW = ContentWidth();
    float cardH = 48.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"基础图标尺寸", L"未悬停时的静止图标像素大小", m_config.dockBaseSize, 36.0f, 72.0f, L"px", 1);
    cardY += cardH + 8.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"悬停放大尺寸", L"鼠标悬停时的最高像素放大尺寸", m_config.dockMaxSize, 64.0f, 130.0f, L"px", 2);
    cardY += cardH + 8.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"放大感应跨度", L"Mac 钟形曲线影响左右相邻图标的感应半径", m_config.dockSpread, 90.0f, 260.0f, L"px", 3);
    cardY += cardH + 8.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"屏幕底部边距", L"Dock 栏距离屏幕物理底部的悬浮高度", m_config.dockBottomMargin, 0.0f, 80.0f, L"px", 4);
    cardY += cardH + 8.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"底座毛玻璃透明度", L"Dock 栏半透明黑色毛玻璃背景的深邃度", m_config.dockBgOpacity * 100.0f, 20.0f, 100.0f, L"%", 5);
    cardY += cardH + 8.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"显示运行状态指示点", L"在正在运行的应用下方显示白光状态指示点", m_config.dockShowRunningDot, 6);
    cardY += cardH + 8.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"显示图标悬停文字气泡", L"鼠标悬停在图标上方时弹出浮动应用名称", m_config.dockShowTooltip, 7);
    cardY += cardH + 8.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"窗口重叠时自动向下滑出隐藏", L"当最大化窗口或有窗口遮挡 Dock 栏时智能避让隐藏", m_config.dockAutoHide, 8);
    cardY += cardH + 8.0f;

    std::vector<std::wstring> speedOptions = { L"极速", L"标准", L"缓慢" };
    int selSpeed = std::clamp(m_config.dockSlideSpeed, 0, 2);
    DrawSegmentedRow(rt, contentX, cardY, cardW, cardH, L"自动隐藏滑出速度", L"Dock 自动隐藏与唤出时的动画过渡节奏", speedOptions, selSpeed, 5, kSegW);
}

void SettingsWindow::DrawDrawerTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    rt->DrawTextW(L"应用启动台 (Launchpad)", 16, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    rt->DrawTextW(L"个性化网格列数、从资源管理器添加外部应用与即时全盘索引", 28, m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 550.0f, contentY + 48.0f), m_pBrushTextDesc);

    float cardY = contentY + kHeaderH;
    float cardW = ContentWidth();
    float cardH = 54.0f;

    std::vector<std::wstring> colOptions = { L"5 列", L"6 列", L"7 列", L"8 列" };
    int selCol = m_config.drawerColumns - 5;
    if (selCol < 0) selCol = 0; if (selCol > 3) selCol = 3;
    DrawSegmentedRow(rt, contentX, cardY, cardW, cardH, L"应用网格展示列数", L"抽屉横向每行所排列的应用图标数目", colOptions, selCol, 1, kSegW);
    cardY += cardH + 10.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"启动台图标尺寸", L"抽屉网格内各应用图标的显示像素", m_config.drawerIconSize, 42.0f, 72.0f, L"px", 6);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"失去焦点自动收起", L"鼠标点击启动台窗口外部区域时自动平滑隐藏", m_config.drawerAutoCloseOnBlur, 9);
    cardY += cardH + 10.0f;

    DrawToggleRow(rt, contentX, cardY, cardW, cardH, L"打开时自动聚焦搜索框", L"呼出启动台时光标自动闪烁，支持中文与拼音首字母秒搜", m_config.drawerSearchAutoFocus, 10);
    cardY += cardH + 16.0f;

    DrawButton(rt, contentX, cardY, 240.0f, 38.0f, L"➕ 添加外部应用 (.exe / .lnk)...", true, 5);
    DrawButton(rt, contentX + 252.0f, cardY, 190.0f, 38.0f, L"🔄 重新全盘扫描应用", false, 1);

    if (!m_config.hiddenApps.empty()) {
        cardY += 50.0f;
        std::wstring restoreText = L"♻️ 恢复全部已删除图标 (" + std::to_wstring(m_config.hiddenApps.size()) + L" 项屏蔽)";
        DrawButton(rt, contentX, cardY, 260.0f, 38.0f, restoreText.c_str(), false, 6);

        // 已隐藏应用管理：两列列出被屏蔽的条目，点哪一项就只恢复哪一个。
        const size_t total = m_config.hiddenApps.size();
        const size_t shown = (std::min)(total, kHiddenVisible);
        const float gap = 10.0f;
        const float colW = (cardW - gap) * 0.5f;
        const float listTop = cardY + 46.0f;
        for (size_t i = 0; i < shown; ++i) {
            std::wstring label = L"↩ 恢复 " + ShortenHiddenEntry(m_config.hiddenApps[i]);
            float bx = contentX + static_cast<float>(i % 2) * (colW + gap);
            float by = listTop + static_cast<float>(i / 2) * 36.0f;
            DrawButton(rt, bx, by, colW, 30.0f, label.c_str(), false, static_cast<int>(1000 + i));
        }
        if (total > shown) {
            std::wstring more = L"另有 " + std::to_wstring(total - shown) + L" 项未列出，可点击上方「恢复全部」";
            float my = listTop + static_cast<float>((shown + 1) / 2) * 36.0f;
            rt->DrawTextW(more.c_str(), static_cast<UINT32>(more.length()), m_pFormatItemDesc, D2D1::RectF(contentX, my, contentX + cardW, my + 20.0f), m_pBrushTextDesc);
        }
    }
}

void SettingsWindow::DrawWidgetsTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    // 需要将内容限制在卡片区域内并支持滚动
    rt->DrawTextW(L"桌面毛玻璃小组件", 8, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    rt->DrawTextW(L"时钟、黄历、天气、性能、音乐、番茄钟等组件自由布局与拖拽缩放（滚轮滚动查看更多）", 45, m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 640.0f, contentY + 48.0f), m_pBrushTextDesc);

    // 将可滚动卡片限制在标题下方，避免滚动时卡片文字覆盖标题
    const float cardW = ContentWidth();
    rt->PushAxisAlignedClip(
        D2D1::RectF(contentX - 24.0f, contentY + kHeaderH - 4.0f, contentX + cardW + 24.0f, m_winHeight),
        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    float scroll = m_widgetsScrollY;
    auto Y = [scroll](float y) { return y - scroll; };
    float cardY = contentY + kHeaderH + 6.0f;
    float cardH = 54.0f;
    float gap = kRowGap;

    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用数字时钟挂件", L"在桌面上显示优雅时钟与公历日期", m_config.widgetClockEnabled, 11); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"24 小时制时间制式", L"关闭则使用 12 小时制显示时间", m_config.widgetClock24Hour, 12); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用磁盘容量监控组件", L"实时统计系统盘与各硬盘驱动器剩余容量", m_config.widgetDiskEnabled, 15); cardY += cardH + gap;
    DrawSliderRow(rt, contentX, Y(cardY), cardW, cardH, L"磁盘刷新轮询周期", L"定时读取各驱动器剩余容量的时间间隔 (极低功耗)", static_cast<float>(m_config.widgetDiskRefreshMin), 10.0f, 30.0f, L"分钟", 7); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用系统性能监控组件", L"实时统计 CPU 负载与物理内存使用率 (双圆角量规)", m_config.widgetSysMonEnabled, 17); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用桌面迷你日历组件", L"桌面常驻当月公历网格并高亮今日焦点", m_config.widgetCalendarEnabled, 18); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用桌面灵感便签组件", L"在桌面上记录待办备忘与灵感清单 (支持桌面勾选与交互)", m_config.widgetMemoEnabled, 19); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用桌面音乐控制组件", L"毛玻璃卡片显示当前播放曲目，支持播放/暂停与切歌", m_config.widgetMusicEnabled, 21); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用倒数日组件", L"桌面常驻纪念日 / 倒数日倒计时 (可在组件内点击编辑)", m_config.widgetCountdownEnabled, 22); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用天气组件", L"自动联网获取实时气温与天气状况 (无需 API Key)", m_config.widgetWeatherEnabled, 23); cardY += cardH + gap;

    // 新增组件
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用番茄钟组件", L"专注 / 短休息 / 长休息计时，自动记录完成轮次", m_config.widgetPomodoroEnabled, 24); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用黄历组件", L"农历、干支生肖、节气与每日宜忌", m_config.widgetAlmanacEnabled, 25); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用音频频谱组件", L"随媒体播放跳动的彩色频谱（媒体播放时激活）", m_config.widgetSpectrumEnabled, 26); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用桌面便签组件", L"暖黄色纸张便签，单击桌面便签直接编辑", m_config.widgetNotesEnabled, 27); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用时光组件", L"照片自动轮播，把回忆放在桌面上", m_config.widgetMomentsEnabled, 28); cardY += cardH + gap;

    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"锁定小组件位置与大小", L"锁定后禁止鼠标随意拖动或缩放", m_config.widgetLockPosition, 16); cardY += cardH + gap;
    DrawSliderRow(rt, contentX, Y(cardY), cardW, cardH, L"小组件半透明度", L"组件亚克力半透明磨砂卡片的透明强度", m_config.widgetOpacity * 100.0f, 30.0f, 100.0f, L"%", 8); cardY += cardH + gap;
    std::vector<std::wstring> sizeOptions = { L"紧凑 200px", L"标准 220px", L"宽屏 260px", L"超大 300px" };
    DrawSegmentedRow(rt, contentX, Y(cardY), cardW, cardH, L"组件标准规范尺寸", L"一键将所有桌面组件统一设置为规范宽度", sizeOptions, std::clamp(m_config.widgetSizePreset, 0, 3), 4, kSegW); cardY += cardH + gap + 4.0f;

    auto BX = [contentX, cardW](float refX) { return RefX(contentX, cardW, refX); };
    auto BW = [cardW](float refW) { return RefW(cardW, refW); };
    DrawButton(rt, BX(0.0f), Y(cardY), BW(260.0f), 36.0f, L"↺ 恢复默认尺寸与排布", false, 7);
    DrawButton(rt, BX(274.0f), Y(cardY), BW(180.0f), 36.0f, L"➕ 添加新备忘待办...", true, 8);
    DrawButton(rt, BX(468.0f), Y(cardY), BW(172.0f), 36.0f, L"🧹 清除已完成备忘", false, 9);
    cardY += 44.0f;

    std::wstring cityLabel = L"🌤 天气城市: " + m_config.weatherCity;
    DrawButton(rt, BX(0.0f), Y(cardY), BW(260.0f), 36.0f, cityLabel.c_str(), false, 11);
    DrawButton(rt, BX(274.0f), Y(cardY), BW(180.0f), 36.0f, L"➕ 添加倒数日...", true, 12);
    DrawButton(rt, BX(468.0f), Y(cardY), BW(172.0f), 36.0f, L"🧹 清除全部倒数日", false, 13);
    cardY += 44.0f;

    // 时光文件夹 + 系统功能按钮
    std::wstring folderLabel = L"🖼 照片文件夹: " + (m_config.momentsFolder.empty() ? L"点击选择" : m_config.momentsFolder);
    DrawButton(rt, BX(0.0f), Y(cardY), BW(300.0f), 36.0f, folderLabel.c_str(), false, 14);
    DrawButton(rt, BX(314.0f), Y(cardY), BW(200.0f), 36.0f, L"🖼 壁纸文件夹", false, 15);
    cardY += 44.0f;

    // 系统美化功能
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"双击桌面隐藏/显示图标", L"双击桌面空白处即可切换桌面图标的显示状态", m_config.hideDesktopIcons, 29); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"任务栏透明美化", L"让 Windows 原生任务栏呈现半透明毛玻璃质感", m_config.taskbarTransparent, 30); cardY += cardH + gap;
    DrawToggleRow(rt, contentX, Y(cardY), cardW, cardH, L"启用静态壁纸轮播", L"按设定周期自动切换壁纸文件夹中的图片（点上方壁纸文件夹设置）", m_config.wallpaperEnabled, 31); cardY += cardH + gap;

    rt->PopAxisAlignedClip();

    // 计算最大滚动量（保留底部留出窗口高度的一部分）
    float totalH = (cardY - contentY) + 20.0f;
    m_widgetsScrollMax = std::max(0.0f, totalH - (m_winHeight - contentY - 20.0f));
}

void SettingsWindow::DrawAppearanceTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    rt->DrawTextW(L"个性化主题与外观", 8, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    rt->DrawTextW(L"选择全局色彩主题、强调高光色与圆角曲率", 20, m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 500.0f, contentY + 48.0f), m_pBrushTextDesc);

    float cardY = contentY + kHeaderH;
    float cardW = ContentWidth();
    float cardH = 58.0f;

    // 5 个主题预设：主题行使用更宽的分段控件（每项 72px），避免文字拥挤。
    std::vector<std::wstring> themeOptions = { L"深邃黑", L"太空灰", L"冰晶玻璃", L"极光紫", L"液态玻璃" };
    int selTheme = std::clamp(m_config.themePreset, 0, 4);
    DrawSegmentedRow(rt, contentX, cardY, cardW, cardH, L"主题视觉预设", L"切换全局毛玻璃色调与边框对比度", themeOptions, selTheme, 2, kThemeSegW);
    cardY += cardH + 12.0f;

    std::vector<std::wstring> colorOptions = { L"经典蓝", L"翡翠绿", L"紫罗兰", L"珊瑚红" };
    int selAccent = std::clamp(m_config.accentColor, 0, 3);
    DrawSegmentedRow(rt, contentX, cardY, cardW, cardH, L"系统高亮强调色", L"滑动条轨道、开关激活与选定项的高亮色彩", colorOptions, selAccent, 3, kSegW);
    cardY += cardH + 12.0f;

    DrawSliderRow(rt, contentX, cardY, cardW, cardH, L"面板圆角曲率", L"启动台抽屉等面板的圆角弧度（Dock 两端固定为 50% 胶囊圆角）", m_config.cornerRadius, 12.0f, 32.0f, L"px", 9);
}

void SettingsWindow::DrawAboutTab(ID2D1RenderTarget* rt, float contentX, float contentY) {
    rt->DrawTextW(L"配置管理与关于", 7, m_pFormatTitle, D2D1::RectF(contentX, contentY, contentX + 400.0f, contentY + 26.0f), m_pBrushTextTitle);
    std::wstring aboutSubtitle = L"Mac 风格超轻量桌面美化套件 v" + std::wstring(APP_VERSION_WSTRING) + L" - 专为 Windows 设计";
    rt->DrawTextW(aboutSubtitle.c_str(), static_cast<UINT32>(aboutSubtitle.length()), m_pFormatSubtitle, D2D1::RectF(contentX, contentY + 28.0f, contentX + 550.0f, contentY + 48.0f), m_pBrushTextDesc);

    float cardY = contentY + kHeaderH;
    float cardW = ContentWidth();

    // Feature card
    D2D1_ROUNDED_RECT infoCard = D2D1::RoundedRect(
        D2D1::RectF(contentX, cardY, contentX + cardW, cardY + 120.0f),
        12.0f, 12.0f
    );
    rt->FillRoundedRectangle(infoCard, m_pBrushCardBg);
    rt->DrawRoundedRectangle(infoCard, m_pBrushBorder, 1.0f);

    const wchar_t* lines[] = {
        L"🌟 Direct2D 硬件加速极致平滑渲染 (60/120Hz 丝滑钟形曲线)",
        L"⚡ 超低开销架构：鼠标离开即完全暂停定时器，静止待机 0.00% CPU",
        L"🛡️ 内存优化版：WIC 原生 96px 约束与即时 GDI 句柄释放，无内存泄漏",
        L"📁 配置文件就绪：设置将自动实时持久化保存于 config.json"
    };

    float lineY = cardY + 14.0f;
    for (int i = 0; i < 4; ++i) {
        rt->DrawTextW(lines[i], static_cast<UINT32>(wcslen(lines[i])), m_pFormatItemDesc, D2D1::RectF(contentX + 16.0f, lineY, contentX + cardW - 16.0f, lineY + 22.0f), m_pBrushTextTitle);
        lineY += 24.0f;
    }

    cardY += 134.0f;

    // Shortcuts quick reference card
    D2D1_ROUNDED_RECT shortcutCard = D2D1::RoundedRect(
        D2D1::RectF(contentX, cardY, contentX + cardW, cardY + 76.0f),
        12.0f, 12.0f
    );
    rt->FillRoundedRectangle(shortcutCard, m_pBrushCardBg);
    rt->DrawRoundedRectangle(shortcutCard, m_pBrushBorder, 1.0f);

    const wchar_t* scLines[] = {
        L"⌨️ 快捷键速查：Alt + Space 一键呼出/收起启动台（支持拼音首字母秒搜）",
        L"🖱️ 快捷操作：Alt + 鼠标左键拖拽桌面小组件；Shift + 点击 Dock 图标新开实例"
    };
    rt->DrawTextW(scLines[0], static_cast<UINT32>(wcslen(scLines[0])), m_pFormatItemDesc, D2D1::RectF(contentX + 16.0f, cardY + 13.0f, contentX + cardW - 16.0f, cardY + 35.0f), m_pBrushTextTitle);
    rt->DrawTextW(scLines[1], static_cast<UINT32>(wcslen(scLines[1])), m_pFormatItemDesc, D2D1::RectF(contentX + 16.0f, cardY + 41.0f, contentX + cardW - 16.0f, cardY + 63.0f), m_pBrushTextDesc);

    cardY += 94.0f;

    // Actions
    DrawButton(rt, RefX(contentX, cardW, 0.0f), cardY, RefW(cardW, 150.0f), 38.0f, L"↺ 恢复默认设置", false, 2);
    DrawButton(rt, RefX(contentX, cardW, 162.0f), cardY, RefW(cardW, 156.0f), 38.0f, L"💾 保存并应用", true, 3);
    DrawButton(rt, RefX(contentX, cardW, 330.0f), cardY, RefW(cardW, 148.0f), 38.0f, L"⚡ 快速重启", false, 4);
    DrawButton(rt, RefX(contentX, cardW, 490.0f), cardY, RefW(cardW, 150.0f), 38.0f, L"📖 新手引导", false, 10);

    // 配置备份：导出 / 导入 JSON
    cardY += 50.0f;
    DrawButton(rt, RefX(contentX, cardW, 0.0f), cardY, RefW(cardW, 240.0f), 38.0f, L"📤 导出配置文件...", false, 16);
    DrawButton(rt, RefX(contentX, cardW, 252.0f), cardY, RefW(cardW, 240.0f), 38.0f, L"📥 导入配置文件...", false, 17);
    if (m_pFormatItemDesc) {
        const wchar_t* cfgHint = L"导出的 JSON 可备份或迁移到另一台电脑；导入会覆盖当前全部设置并立即生效。";
        rt->DrawTextW(cfgHint, static_cast<UINT32>(wcslen(cfgHint)), m_pFormatItemDesc, D2D1::RectF(contentX, cardY + 46.0f, contentX + cardW, cardY + 68.0f), m_pBrushTextDesc);
    }
}

void SettingsWindow::DrawToggleRow(ID2D1RenderTarget* rt, float x, float y, float w, float h,
                                  const wchar_t* title, const wchar_t* desc, bool state, int toggleId) {
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 16.0f, 16.0f);
    rt->FillRoundedRectangle(card, m_pBrushCardBg);
    rt->DrawRoundedRectangle(card, m_pBrushBorder, 0.8f);

    // Right capsule switch (vertically centered)
    float switchW = 46.0f;
    float switchH = 24.0f;
    float switchX = x + w - switchW - 16.0f;
    float switchY = y + (h - switchH) / 2.0f;
    float textMaxX = switchX - 14.0f;

    // Left text (strictly vertically centered relative to card height)
    float textTop = y + (h - 34.0f) / 2.0f;
    if (m_pFormatItemTitle) {
        rt->DrawTextW(title, static_cast<UINT32>(wcslen(title)), m_pFormatItemTitle, D2D1::RectF(x + 16.0f, textTop, textMaxX, textTop + 17.0f), m_pBrushTextTitle);
    }
    if (m_pFormatItemDesc) {
        rt->DrawTextW(desc, static_cast<UINT32>(wcslen(desc)), m_pFormatItemDesc, D2D1::RectF(x + 16.0f, textTop + 18.0f, textMaxX, textTop + 34.0f), m_pBrushTextDesc);
    }

    D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(D2D1::RectF(switchX, switchY, switchX + switchW, switchY + switchH), 12.0f, 12.0f);
    if (state) {
        if (m_pBrushAccent) m_pBrushAccent->SetColor(GetAccentColor());
        rt->FillRoundedRectangle(pill, m_pBrushAccent);
    } else {
        rt->FillRoundedRectangle(pill, m_pBrushToggleOff);
    }

    float knobR = 9.0f;
    float knobX = state ? (switchX + switchW - knobR - 3.0f) : (switchX + knobR + 3.0f);
    float knobY = switchY + switchH / 2.0f;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, knobY), knobR, knobR), m_pBrushWhite);
}

void SettingsWindow::DrawSliderRow(ID2D1RenderTarget* rt, float x, float y, float w, float h,
                                  const wchar_t* title, const wchar_t* desc, float value, float minVal, float maxVal,
                                  const wchar_t* unit, int sliderId) {
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 16.0f, 16.0f);
    rt->FillRoundedRectangle(card, m_pBrushCardBg);
    rt->DrawRoundedRectangle(card, m_pBrushBorder, 0.8f);

    // Slider track
    float trackX = x + w - kTrackOffset;
    float trackW = kTrackW;
    float trackY = y + h / 2.0f;
    float textMaxX = trackX - 16.0f;

    // Left text (strictly vertically centered)
    float textTop = y + (h - 34.0f) / 2.0f;
    if (m_pFormatItemTitle) {
        rt->DrawTextW(title, static_cast<UINT32>(wcslen(title)), m_pFormatItemTitle, D2D1::RectF(x + 16.0f, textTop, textMaxX, textTop + 17.0f), m_pBrushTextTitle);
    }
    if (m_pFormatItemDesc) {
        rt->DrawTextW(desc, static_cast<UINT32>(wcslen(desc)), m_pFormatItemDesc, D2D1::RectF(x + 16.0f, textTop + 18.0f, textMaxX, textTop + 34.0f), m_pBrushTextDesc);
    }
    float clampedVal = (value < minVal) ? minVal : ((value > maxVal) ? maxVal : value);
    float ratio = (clampedVal - minVal) / (maxVal - minVal);

    D2D1_ROUNDED_RECT bgTrack = D2D1::RoundedRect(D2D1::RectF(trackX, trackY - 2.5f, trackX + trackW, trackY + 2.5f), 2.5f, 2.5f);
    rt->FillRoundedRectangle(bgTrack, m_pBrushToggleOff);

    if (m_pBrushAccent) m_pBrushAccent->SetColor(GetAccentColor());
    D2D1_ROUNDED_RECT fillTrack = D2D1::RoundedRect(D2D1::RectF(trackX, trackY - 2.5f, trackX + trackW * ratio, trackY + 2.5f), 2.5f, 2.5f);
    rt->FillRoundedRectangle(fillTrack, m_pBrushAccent);

    // Knob
    float knobX = trackX + trackW * ratio;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, trackY), 7.5f, 7.5f), m_pBrushWhite);

    // Value text badge (vertically centered with track)
    wchar_t valBuf[32];
    swprintf_s(valBuf, L"%d %s", static_cast<int>(clampedVal), unit);
    D2D1_RECT_F textRect = D2D1::RectF(trackX + trackW + 12.0f, y, x + w - 10.0f, y + h);
    rt->DrawTextW(valBuf, static_cast<UINT32>(wcslen(valBuf)), m_pFormatButton, textRect, m_pBrushTextTitle);
}

void SettingsWindow::DrawSegmentedRow(ID2D1RenderTarget* rt, float x, float y, float w, float h,
                                     const wchar_t* title, const wchar_t* desc, const std::vector<std::wstring>& options, int selectedIdx, int segId,
                                     float segWidth) {
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 12.0f, 12.0f);
    rt->FillRoundedRectangle(card, m_pBrushCardBg);
    rt->DrawRoundedRectangle(card, m_pBrushBorder, 0.8f);

    // Segmented capsule (geometry shared with the click hit-test)
    D2D1_RECT_F segRect = SegmentRect(x, y, w, h, segWidth);
    float segW = segRect.right - segRect.left;
    float segX = segRect.left;
    float segY = segRect.top;
    float segH = segRect.bottom - segRect.top;
    float textMaxX = segX - 16.0f;

    // Left text (vertically centered)
    float textTop = y + (h - 34.0f) / 2.0f;
    if (m_pFormatItemTitle) {
        rt->DrawTextW(title, static_cast<UINT32>(wcslen(title)), m_pFormatItemTitle, D2D1::RectF(x + 16.0f, textTop, textMaxX, textTop + 17.0f), m_pBrushTextTitle);
    }
    if (m_pFormatItemDesc) {
        rt->DrawTextW(desc, static_cast<UINT32>(wcslen(desc)), m_pFormatItemDesc, D2D1::RectF(x + 16.0f, textTop + 18.0f, textMaxX, textTop + 34.0f), m_pBrushTextDesc);
    }

    D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(D2D1::RectF(segX, segY, segX + segW, segY + segH), 6.0f, 6.0f);
    rt->FillRoundedRectangle(pill, m_pBrushToggleOff);

    float itemW = segW / options.size();
    for (size_t i = 0; i < options.size(); ++i) {
        float ix = segX + i * itemW;
        if (static_cast<int>(i) == selectedIdx) {
            D2D1_ROUNDED_RECT activePill = D2D1::RoundedRect(D2D1::RectF(ix + 2.0f, segY + 2.0f, ix + itemW - 2.0f, segY + segH - 2.0f), 5.0f, 5.0f);
            if (m_pBrushAccent) m_pBrushAccent->SetColor(GetAccentColor());
            rt->FillRoundedRectangle(activePill, m_pBrushAccent);
        }
        D2D1_RECT_F tRect = D2D1::RectF(ix, segY, ix + itemW, segY + segH);
        rt->DrawTextW(options[i].c_str(), static_cast<UINT32>(options[i].length()), m_pFormatButton, tRect, (static_cast<int>(i) == selectedIdx) ? m_pBrushWhite : m_pBrushTextDesc);
    }
}

void SettingsWindow::DrawButton(ID2D1RenderTarget* rt, float x, float y, float w, float h,
                               const wchar_t* text, bool isPrimary, int buttonId) {
    D2D1_ROUNDED_RECT btnRect = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 8.0f, 8.0f);

    if (isPrimary) {
        if (m_pBrushAccent) m_pBrushAccent->SetColor(GetAccentColor());
        rt->FillRoundedRectangle(btnRect, m_pBrushAccent);
    } else {
        ID2D1SolidColorBrush* pBtnBg = nullptr;
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, (m_hoveredButton == buttonId) ? 0.12f : 0.07f), &pBtnBg);
        if (pBtnBg) {
            rt->FillRoundedRectangle(btnRect, pBtnBg);
            pBtnBg->Release();
        }
        rt->DrawRoundedRectangle(btnRect, m_pBrushBorder, 1.0f);
    }

    D2D1_RECT_F tRect = D2D1::RectF(x, y, x + w, y + h);
    if (m_pFormatButton) {
        rt->DrawTextW(text, static_cast<UINT32>(wcslen(text)), m_pFormatButton, tRect, m_pBrushWhite);
    }
}

void SettingsWindow::OnLButtonDown(int x, int y) {
    // 1. Check Mac close button (Red dot) & minimize button (Yellow dot)
    if (x >= 12 && x <= 32 && y >= 14 && y <= 34) {
        Show(false);
        return;
    }
    if (x >= 32 && x <= 52 && y >= 14 && y <= 34) {
        ShowWindow(m_hwnd, SW_MINIMIZE);
        return;
    }

    // 2. Drag window header
    if (y < 46 && x > 70) {
        ReleaseCapture();
        SendMessageW(m_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return;
    }

    // 3. Click sidebar tab (same pills as DrawSidebar)
    if (x >= kTabX && x <= kTabX + kTabW &&
        y >= kTabY && y <= kTabY + (kTabCount - 1) * kTabStep + kTabH) {
        int tabIdx = static_cast<int>((y - kTabY) / kTabStep);
        if (tabIdx >= 0 && tabIdx < kTabCount) {
            m_activeTab = tabIdx;
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return;
        }
    }

    // 4. Click controls in right content area
    float contentX = kContentX;
    float cardW = ContentWidth();

    // Check sliders drag
    if (m_activeTab == 1) { // Dock Tab
        float cardY = kContentY + kHeaderH;
        float cardH = 48.0f;
        for (int sid = 1; sid <= 5; ++sid) {
            float trackX = contentX + cardW - kTrackOffset;
            float trackW = kTrackW;
            if (x >= trackX - 10 && x <= trackX + trackW + 10 && y >= cardY && y <= cardY + cardH) {
                m_activeSlider = sid;
                SetCapture(m_hwnd);
                float ratio = std::clamp((x - trackX) / trackW, 0.0f, 1.0f);
                HandleSliderDrag(sid, ratio);
                return;
            }
            cardY += cardH + 8.0f;
        }

        // Toggles in Dock tab
        int tids[] = { 6, 7, 8 };
        for (int tid : tids) {
            float switchX = contentX + cardW - 46.0f - 16.0f;
            if (x >= switchX - 10 && x <= switchX + 56 && y >= cardY && y <= cardY + cardH) {
                HandleToggleClick(tid);
                return;
            }
            cardY += cardH + 8.0f;
        }

        // Slide speed segmented row (segId = 5)
        D2D1_RECT_F sr = SegmentRect(contentX, cardY, cardW, cardH, kSegW);
        if (x >= sr.left && x <= sr.right && y >= cardY && y <= cardY + cardH) {
            int opt = static_cast<int>((x - sr.left) / ((sr.right - sr.left) / 3.0f));
            HandleSegmentClick(5, std::clamp(opt, 0, 2));
            return;
        }
    } else if (m_activeTab == 0) { // General Tab
        float cardY = kContentY + kHeaderH;
        float cardH = 54.0f;
        for (int tid = 1; tid <= 5; ++tid) {
            float switchX = contentX + cardW - 46.0f - 16.0f;
            if (x >= switchX - 10 && x <= switchX + 56 && y >= cardY && y <= cardY + cardH) {
                HandleToggleClick(tid);
                return;
            }
            cardY += cardH + 10.0f;
        }
        // Row 6: Dynamic Island toggle
        {
            float switchX = contentX + cardW - 46.0f - 16.0f;
            if (x >= switchX - 10 && x <= switchX + 56 && y >= cardY && y <= cardY + cardH) {
                HandleToggleClick(20);
                return;
            }
        }
    } else if (m_activeTab == 2) { // Drawer Tab
        float cardY = kContentY + kHeaderH;
        float cardH = 54.0f;
        // Segmented columns
        D2D1_RECT_F sr = SegmentRect(contentX, cardY, cardW, cardH, kSegW);
        if (x >= sr.left && x <= sr.right && y >= cardY && y <= cardY + cardH) {
            int opt = static_cast<int>((x - sr.left) / ((sr.right - sr.left) / 4.0f));
            HandleSegmentClick(1, std::clamp(opt, 0, 3));
            return;
        }
        cardY += cardH + 10.0f;

        // Slider 6 (Icon size)
        float trackX = contentX + cardW - kTrackOffset;
        if (x >= trackX - 10 && x <= trackX + kTrackW + 10 && y >= cardY && y <= cardY + cardH) {
            m_activeSlider = 6;
            SetCapture(m_hwnd);
            float ratio = std::clamp((x - trackX) / kTrackW, 0.0f, 1.0f);
            HandleSliderDrag(6, ratio);
            return;
        }
        cardY += cardH + 10.0f;

        // Toggles 9, 10
        int tids[] = { 9, 10 };
        for (int tid : tids) {
            float switchX = contentX + cardW - 46.0f - 16.0f;
            if (x >= switchX - 10 && x <= switchX + 56 && y >= cardY && y <= cardY + cardH) {
                HandleToggleClick(tid);
                return;
            }
            cardY += cardH + 10.0f;
        }
        cardY += 16.0f;

        // Button 5 (Add from File Explorer)
        if (x >= contentX && x <= contentX + 240.0f && y >= cardY && y <= cardY + 38.0f) {
            HandleButtonClick(5);
            return;
        }
        // Button 1 (Scan apps)
        if (x >= contentX + 252.0f && x <= contentX + 442.0f && y >= cardY && y <= cardY + 38.0f) {
            HandleButtonClick(1);
            return;
        }

        // Button 6 (Restore hidden apps) + per-entry restore buttons
        if (!m_config.hiddenApps.empty()) {
            float btnY = cardY + 50.0f;
            if (x >= contentX && x <= contentX + 260.0f && y >= btnY && y <= btnY + 38.0f) {
                HandleButtonClick(6);
                return;
            }
            const size_t shown = (std::min)(m_config.hiddenApps.size(), kHiddenVisible);
            const float gap = 10.0f;
            const float colW = (cardW - gap) * 0.5f;
            const float listTop = btnY + 46.0f;
            for (size_t i = 0; i < shown; ++i) {
                float bx = contentX + static_cast<float>(i % 2) * (colW + gap);
                float by = listTop + static_cast<float>(i / 2) * 36.0f;
                if (x >= bx && x <= bx + colW && y >= by && y <= by + 30.0f) {
                    HandleButtonClick(static_cast<int>(1000 + i));
                    return;
                }
            }
        }
    } else if (m_activeTab == 3) { // Widgets Tab
        // 若点击落在标题区，直接忽略（滚动后卡片会被裁剪在标题下方）
        if (y < kContentY + kHeaderH - 4.0f) return;
        float cardY = kContentY + kHeaderH + 6.0f;
        float cardH = 54.0f;
        float gap = kRowGap;
        float switchX = contentX + cardW - 46.0f - 16.0f;
        float trackX = contentX + cardW - kTrackOffset;
        float cy = y + m_widgetsScrollY; // 补偿绘制时的滚动偏移

        auto checkToggle = [&](int tid) -> bool {
            if (x >= switchX - 10 && x <= switchX + 56 && cy >= cardY && cy <= cardY + cardH) {
                HandleToggleClick(tid);
                return true;
            }
            cardY += cardH + gap;
            return false;
        };
        auto checkSlider = [&](int sid) -> bool {
            if (x >= trackX - 10 && x <= trackX + kTrackW + 10 && cy >= cardY && cy <= cardY + cardH) {
                m_activeSlider = sid;
                SetCapture(m_hwnd);
                float ratio = std::clamp((x - trackX) / kTrackW, 0.0f, 1.0f);
                HandleSliderDrag(sid, ratio);
                return true;
            }
            cardY += cardH + gap;
            return false;
        };

        if (checkToggle(11)) return; // 时钟
        if (checkToggle(12)) return; // 24h
        if (checkToggle(15)) return; // 磁盘
        if (checkSlider(7)) return;  // 磁盘刷新
        if (checkToggle(17)) return; // 性能
        if (checkToggle(18)) return; // 日历
        if (checkToggle(19)) return; // 便签
        if (checkToggle(21)) return; // 音乐
        if (checkToggle(22)) return; // 倒数日
        if (checkToggle(23)) return; // 天气
        if (checkToggle(24)) return; // 番茄钟
        if (checkToggle(25)) return; // 黄历
        if (checkToggle(26)) return; // 频谱
        if (checkToggle(27)) return; // 便签纸
        if (checkToggle(28)) return; // 时光
        if (checkToggle(16)) return; // 锁定
        if (checkSlider(8)) return;  // 透明度

        // 尺寸分段
        D2D1_RECT_F sr = SegmentRect(contentX, cardY, cardW, cardH, kSegW);
        if (x >= sr.left && x <= sr.right && cy >= cardY && cy <= cardY + cardH) {
            int opt = static_cast<int>((x - sr.left) / ((sr.right - sr.left) / 4.0f));
            HandleSegmentClick(4, std::clamp(opt, 0, 3));
            return;
        }
        cardY += cardH + gap + 4.0f;

        // 按钮行 1（与 DrawWidgetsTab 相同：按 640px 基准宽度等比缩放）
        auto clickBtn = [&](float refX, float refW, int id) -> bool {
            float bx = RefX(contentX, cardW, refX);
            float bw = RefW(cardW, refW);
            if (x >= bx && x <= bx + bw && cy >= cardY && cy <= cardY + 36.0f) {
                HandleButtonClick(id);
                return true;
            }
            return false;
        };
        if (clickBtn(0.0f, 260.0f, 7)) return;
        if (clickBtn(274.0f, 180.0f, 8)) return;
        if (clickBtn(468.0f, 172.0f, 9)) return;

        cardY += 44.0f;
        if (clickBtn(0.0f, 260.0f, 11)) return;
        if (clickBtn(274.0f, 180.0f, 12)) return;
        if (clickBtn(468.0f, 172.0f, 13)) return;

        cardY += 44.0f;
        if (clickBtn(0.0f, 300.0f, 14)) return; // 时光文件夹
        if (clickBtn(314.0f, 200.0f, 15)) return; // 壁纸文件夹

        cardY += 44.0f;
        if (checkToggle(29)) return; // 双击隐藏图标
        if (checkToggle(30)) return; // 任务栏透明
        if (checkToggle(31)) return; // 壁纸轮播
    } else if (m_activeTab == 4) { // Appearance Tab
        float cardY = kContentY + kHeaderH;
        float cardH = 58.0f;

        // Theme segmented (5 options, wider control)
        D2D1_RECT_F themeSr = SegmentRect(contentX, cardY, cardW, cardH, kThemeSegW);
        if (x >= themeSr.left && x <= themeSr.right && y >= cardY && y <= cardY + cardH) {
            int opt = static_cast<int>((x - themeSr.left) / ((themeSr.right - themeSr.left) / 5.0f));
            HandleSegmentClick(2, std::clamp(opt, 0, 4));
            return;
        }
        cardY += cardH + 12.0f;

        // Color segmented
        D2D1_RECT_F accentSr = SegmentRect(contentX, cardY, cardW, cardH, kSegW);
        if (x >= accentSr.left && x <= accentSr.right && y >= cardY && y <= cardY + cardH) {
            int opt = static_cast<int>((x - accentSr.left) / ((accentSr.right - accentSr.left) / 4.0f));
            HandleSegmentClick(3, std::clamp(opt, 0, 3));
            return;
        }
        cardY += cardH + 12.0f;

        // Slider 9 (Corner radius)
        float trackX = contentX + cardW - kTrackOffset;
        if (x >= trackX - 10 && x <= trackX + kTrackW + 10 && y >= cardY && y <= cardY + cardH) {
            m_activeSlider = 9;
            SetCapture(m_hwnd);
            float ratio = std::clamp((x - trackX) / kTrackW, 0.0f, 1.0f);
            HandleSliderDrag(9, ratio);
            return;
        }
    } else if (m_activeTab == 5) { // About Tab
        float cardY = kContentY + kHeaderH + 134.0f + 94.0f;
        auto clickAbout = [&](float refX, float refW, int id) -> bool {
            float bx = RefX(contentX, cardW, refX);
            float bw = RefW(cardW, refW);
            if (x >= bx && x <= bx + bw && y >= cardY && y <= cardY + 38.0f) {
                HandleButtonClick(id);
                return true;
            }
            return false;
        };
        if (clickAbout(0.0f, 150.0f, 2)) return;
        if (clickAbout(162.0f, 156.0f, 3)) return;
        if (clickAbout(330.0f, 148.0f, 4)) return;
        if (clickAbout(490.0f, 150.0f, 10)) return;

        // 第二行：导出 / 导入配置（与 DrawAboutTab 的 cardY += 50 对应）
        cardY += 50.0f;
        if (clickAbout(0.0f, 240.0f, 16)) return;
        if (clickAbout(252.0f, 240.0f, 17)) return;
    }
}

void SettingsWindow::OnLButtonUp(int x, int y) {
    if (m_activeSlider != -1) {
        m_activeSlider = -1;
        ReleaseCapture();
        SaveAndApply();
    }
}

void SettingsWindow::OnMouseMove(int x, int y) {
    m_mouseX = x;
    m_mouseY = y;

    // Hover tab
    if (x >= kTabX && x <= kTabX + kTabW) {
        int tabIdx = static_cast<int>((y - kTabY) / kTabStep);
        if (y >= kTabY && tabIdx >= 0 && tabIdx < kTabCount) {
            if (m_hoveredTab != tabIdx) {
                m_hoveredTab = tabIdx;
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        } else {
            if (m_hoveredTab != -1) {
                m_hoveredTab = -1;
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        }
    } else {
        if (m_hoveredTab != -1) {
            m_hoveredTab = -1;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }

    // Active slider dragging
    if (m_activeSlider != -1) {
        float trackX = kContentX + ContentWidth() - kTrackOffset;
        float ratio = std::clamp((x - trackX) / kTrackW, 0.0f, 1.0f);
        HandleSliderDrag(m_activeSlider, ratio);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void SettingsWindow::OnKeyDown(WPARAM vk) {
    if (vk == VK_ESCAPE) {
        Show(false);
    }
}

void SettingsWindow::OnMouseWheel(int delta) {
    float step = 60.0f;
    m_widgetsScrollY -= (delta / 120.0f) * step;
    if (m_widgetsScrollY < 0.0f) m_widgetsScrollY = 0.0f;
    if (m_widgetsScrollY > m_widgetsScrollMax) m_widgetsScrollY = m_widgetsScrollMax;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsWindow::HandleToggleClick(int toggleId) {
    switch (toggleId) {
        case 1:
            m_config.autoStart = !m_config.autoStart;
            AppConfig::SetRegistryAutoStart(m_config.autoStart);
            break;
        case 2:
            m_config.hideWindowsTaskbar = !m_config.hideWindowsTaskbar;
            AppConfig::ApplyTaskbarVisibility(m_config.hideWindowsTaskbar);
            break;
        case 3:
            m_config.gameModeSuspend = !m_config.gameModeSuspend;
            break;
        case 4:
            m_config.showTrayIcon = !m_config.showTrayIcon;
            break;
        case 5:
            m_config.notifyOnAppDrop = !m_config.notifyOnAppDrop;
            break;
        case 6:
            m_config.dockShowRunningDot = !m_config.dockShowRunningDot;
            break;
        case 7:
            m_config.dockShowTooltip = !m_config.dockShowTooltip;
            break;
        case 8:
            m_config.dockAutoHide = !m_config.dockAutoHide;
            break;
        case 9:
            m_config.drawerAutoCloseOnBlur = !m_config.drawerAutoCloseOnBlur;
            break;
        case 10:
            m_config.drawerSearchAutoFocus = !m_config.drawerSearchAutoFocus;
            break;
        case 11:
            m_config.widgetClockEnabled = !m_config.widgetClockEnabled;
            break;
        case 12:
            m_config.widgetClock24Hour = !m_config.widgetClock24Hour;
            break;
        case 13:
            m_config.widgetClockShowSeconds = !m_config.widgetClockShowSeconds;
            break;
        case 14:
            m_config.widgetClockShowDate = !m_config.widgetClockShowDate;
            break;
        case 15:
            m_config.widgetDiskEnabled = !m_config.widgetDiskEnabled;
            break;
        case 16:
            m_config.widgetLockPosition = !m_config.widgetLockPosition;
            break;
        case 17:
            m_config.widgetSysMonEnabled = !m_config.widgetSysMonEnabled;
            break;
        case 18:
            m_config.widgetCalendarEnabled = !m_config.widgetCalendarEnabled;
            break;
        case 19:
            m_config.widgetMemoEnabled = !m_config.widgetMemoEnabled;
            break;
        case 20:
            m_config.islandEnabled = !m_config.islandEnabled;
            break;
        case 21:
            m_config.widgetMusicEnabled = !m_config.widgetMusicEnabled;
            break;
        case 22:
            m_config.widgetCountdownEnabled = !m_config.widgetCountdownEnabled;
            break;
        case 23:
            m_config.widgetWeatherEnabled = !m_config.widgetWeatherEnabled;
            break;
        case 24:
            m_config.widgetPomodoroEnabled = !m_config.widgetPomodoroEnabled;
            break;
        case 25:
            m_config.widgetAlmanacEnabled = !m_config.widgetAlmanacEnabled;
            break;
        case 26:
            m_config.widgetSpectrumEnabled = !m_config.widgetSpectrumEnabled;
            break;
        case 27:
            m_config.widgetNotesEnabled = !m_config.widgetNotesEnabled;
            break;
        case 28:
            m_config.widgetMomentsEnabled = !m_config.widgetMomentsEnabled;
            break;
        case 29:
            m_config.hideDesktopIcons = !m_config.hideDesktopIcons;
            break;
        case 30:
            m_config.taskbarTransparent = !m_config.taskbarTransparent;
            break;
        case 31:
            m_config.wallpaperEnabled = !m_config.wallpaperEnabled;
            break;
    }

    SaveAndApply();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsWindow::HandleSliderDrag(int sliderId, float ratio) {
    switch (sliderId) {
        case 1: m_config.dockBaseSize = 36.0f + ratio * (72.0f - 36.0f); break;
        case 2: m_config.dockMaxSize = 64.0f + ratio * (130.0f - 64.0f); break;
        case 3: m_config.dockSpread = 90.0f + ratio * (260.0f - 90.0f); break;
        case 4: m_config.dockBottomMargin = ratio * 80.0f; break;
        case 5: m_config.dockBgOpacity = (20.0f + ratio * (100.0f - 20.0f)) / 100.0f; break;
        case 6: m_config.drawerIconSize = 42.0f + ratio * (72.0f - 42.0f); break;
        case 7: m_config.widgetDiskRefreshMin = static_cast<int>(10.0f + ratio * (30.0f - 10.0f)); break;
        case 8: m_config.widgetOpacity = (30.0f + ratio * (100.0f - 30.0f)) / 100.0f; break;
        case 9: m_config.cornerRadius = 12.0f + ratio * (32.0f - 12.0f); break;
    }

    // Live preview during dragging!
    if (m_callbacks.onDockChanged) m_callbacks.onDockChanged(m_config);
    if (m_callbacks.onDrawerChanged) m_callbacks.onDrawerChanged(m_config);
    if (m_callbacks.onWidgetsChanged) m_callbacks.onWidgetsChanged(m_config);
    if (sliderId == 9 && m_callbacks.onAppearanceChanged) m_callbacks.onAppearanceChanged(m_config);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsWindow::HandleSegmentClick(int segId, int optionIdx) {
    if (segId == 1) { // Columns
        m_config.drawerColumns = 5 + optionIdx;
    } else if (segId == 2) { // Theme
        m_config.themePreset = optionIdx;
        ApplyTheme();
        if (m_callbacks.onAppearanceChanged) m_callbacks.onAppearanceChanged(m_config);
    } else if (segId == 3) { // Accent
        m_config.accentColor = optionIdx;
        ApplyTheme();
        if (m_callbacks.onAppearanceChanged) m_callbacks.onAppearanceChanged(m_config);
    } else if (segId == 4) { // Widget size preset
        m_config.ApplyWidgetSizePreset(optionIdx);
    } else if (segId == 5) { // Dock slide speed
        m_config.dockSlideSpeed = std::clamp(optionIdx, 0, 2);
    }

    SaveAndApply();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsWindow::HandleButtonClick(int buttonId) {
    if (buttonId == 1) { // Rescan apps
        if (m_callbacks.onReloadApps) m_callbacks.onReloadApps();
        MessageBoxW(m_hwnd, L"全盘桌面与开始菜单应用快捷方式已重新扫描并索引完成！", L"应用启动台", MB_OK | MB_ICONINFORMATION);
    } else if (buttonId == 2) { // Restore defaults
        if (MessageBoxW(m_hwnd, L"确定要恢复出厂默认设置吗？", L"确认恢复", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            m_config.ResetToDefaults();
            ApplyTheme();
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 3) { // Save and apply
        SaveAndApply();
        MessageBoxW(m_hwnd, L"设置已成功持久化保存并热生效！", L"保存成功", MB_OK | MB_ICONINFORMATION);
    } else if (buttonId == 4) { // Restart
        SaveAndApply();
        if (m_callbacks.onRestartApp) {
            m_callbacks.onRestartApp();
        }
    } else if (buttonId == 5) { // Add apps from explorer
        if (m_callbacks.onAddAppsFromExplorer) {
            m_callbacks.onAddAppsFromExplorer();
        }
    } else if (buttonId == 6) { // Restore hidden apps
        if (MessageBoxW(m_hwnd, L"确定要恢复所有从启动台中删除的图标吗？\n\n恢复后之前删除的应用图标将重新在启动台中显示。", L"恢复应用图标", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            m_config.RestoreHiddenApps();
            SaveAndApply();
            if (m_callbacks.onReloadApps) {
                m_callbacks.onReloadApps();
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            MessageBoxW(m_hwnd, L"已恢复所有已删除的应用图标！", L"恢复成功", MB_OK | MB_ICONINFORMATION);
        }
    } else if (buttonId == 7) { // Reset widgets to default size and top-right layout
        m_config.ResetWidgetLayout();
        SaveAndApply();
        InvalidateRect(m_hwnd, nullptr, FALSE);
        MessageBoxW(m_hwnd, L"已恢复全部小组件的默认尺寸、并靠齐右上角 10px 紧凑排布！", L"组件排布重置", MB_OK | MB_ICONINFORMATION);
    } else if (buttonId == 8) { // Add memo
        std::wstring text;
        if (Core::ShowInputBox(m_hwnd, L"新建待办备忘", L"请输入新的备忘内容：", text) && !text.empty()) {
            Widgets::MemoItem item;
            item.text = text;
            item.done = false;
            m_config.memoItems.push_back(item);
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 9) { // Clear done memos
        m_config.memoItems.erase(
            std::remove_if(m_config.memoItems.begin(), m_config.memoItems.end(), [](const Widgets::MemoItem& it) { return it.done; }),
            m_config.memoItems.end()
        );
        SaveAndApply();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    } else if (buttonId == 10) { // Show onboarding tutorial
        if (m_callbacks.onShowOnboarding) {
            m_callbacks.onShowOnboarding();
        }
    } else if (buttonId == 11) { // Set weather city
        std::wstring city;
        if (Core::ShowInputBox(m_hwnd, L"设置天气城市", L"请输入城市名（如 北京 / Shanghai / Guangzhou）：", city) && !city.empty()) {
            m_config.weatherCity = city;
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 12) { // Add countdown event
        std::wstring title;
        if (!Core::ShowInputBox(m_hwnd, L"新建倒数日", L"请输入事件名称（如 生日 / 纪念日）：", title) || title.empty()) return;
        std::wstring date;
        if (!Core::ShowInputBox(m_hwnd, L"新建倒数日", L"请输入目标日期（格式 YYYY-MM-DD）：", date) || date.empty()) return;
        Widgets::CountdownEvent ev;
        ev.title = title;
        ev.date = date;
        ev.showOnIsland = true;
        m_config.countdownItems.push_back(ev);
        SaveAndApply();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    } else if (buttonId == 13) { // Clear all countdown events
        if (MessageBoxW(m_hwnd, L"确定要清除全部倒数日吗？", L"确认清除", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            m_config.countdownItems.clear();
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 14) { // Pick moments photo folder
        std::wstring folder;
        if (PickFolder(m_hwnd, L"选择时光组件的照片文件夹", folder)) {
            m_config.momentsFolder = folder;
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 15) { // Pick wallpaper folder
        std::wstring folder;
        if (PickFolder(m_hwnd, L"选择壁纸轮播文件夹", folder)) {
            m_config.wallpaperFolder = folder;
            m_config.wallpaperEnabled = true;
            SaveAndApply();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (buttonId == 16) { // Export config
        wchar_t fileBuf[MAX_PATH] = L"Macify-config-backup.json";
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"Macify 配置文件 (*.json)\0*.json\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"json";
        ofn.lpstrTitle = L"导出 Macify 配置文件";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
        if (GetSaveFileNameW(&ofn)) {
            std::wstring path = fileBuf;
            m_config.SaveToFile(path);
            std::wstring msg = L"配置已导出到：\n" + path;
            MessageBoxW(m_hwnd, msg.c_str(), L"导出成功", MB_OK | MB_ICONINFORMATION);
        }
    } else if (buttonId == 17) { // Import config
        wchar_t fileBuf[MAX_PATH] = {};
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"Macify 配置文件 (*.json)\0*.json\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"json";
        ofn.lpstrTitle = L"导入 Macify 配置文件";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) {
            std::wstring path = fileBuf;
            // 先校验文件确实是一份 JSON 配置，再询问是否覆盖当前设置
            std::ifstream f(path.c_str(), std::ios::binary);
            std::stringstream ss;
            if (f.is_open()) ss << f.rdbuf();
            std::string raw = ss.str();
            if (raw.find('{') == std::string::npos) {
                MessageBoxW(m_hwnd, L"这不是有效的 Macify 配置文件（内容不是 JSON）。", L"导入失败", MB_OK | MB_ICONWARNING);
                return;
            }
            if (MessageBoxW(m_hwnd, L"导入将覆盖当前的全部设置（主题、Dock、启动台、小组件等），确定继续吗？", L"导入配置", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                return;
            }
            AppConfig imported;
            imported.ResetToDefaults();
            imported.LoadFromFile(path);
            m_config = imported;
            // 同步系统级副作用（开机自启注册表、任务栏显隐），再应用主题并保存
            AppConfig::SetRegistryAutoStart(m_config.autoStart);
            AppConfig::ApplyTaskbarVisibility(m_config.hideWindowsTaskbar);
            ApplyTheme();
            SaveAndApply();
            if (m_callbacks.onReloadApps) m_callbacks.onReloadApps();
            InvalidateRect(m_hwnd, nullptr, FALSE);
            MessageBoxW(m_hwnd, L"配置已导入并立即生效！", L"导入成功", MB_OK | MB_ICONINFORMATION);
        }
    } else if (buttonId >= 1000) { // 逐项恢复单个已隐藏的应用
        size_t idx = static_cast<size_t>(buttonId - 1000);
        if (idx < m_config.hiddenApps.size()) {
            m_config.UnhideHiddenEntryAt(idx);
            SaveAndApply();
            if (m_callbacks.onReloadApps) m_callbacks.onReloadApps();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }
}

void SettingsWindow::SaveAndApply() {
    // 1. Notify components
    if (m_callbacks.onDockChanged) m_callbacks.onDockChanged(m_config);
    if (m_callbacks.onDrawerChanged) m_callbacks.onDrawerChanged(m_config);
    if (m_callbacks.onWidgetsChanged) m_callbacks.onWidgetsChanged(m_config);
    if (m_callbacks.onSystemChanged) m_callbacks.onSystemChanged(m_config);
    if (m_callbacks.onAppearanceChanged) m_callbacks.onAppearanceChanged(m_config);

    // 2. Keep global SettingsManager synchronized
    SettingsManager::Instance().Config() = m_config;

    // 3. Save to config.json
    std::wstring configPath = GetExecutableDir() + L"\\config.json";
    m_config.SaveToFile(configPath);
}

} // namespace Settings