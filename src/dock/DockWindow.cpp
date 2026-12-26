#include "DockWindow.h"
#include "../core/Backdrop.h"
#include "../settings/AppSettings.h"
#include <dwmapi.h>
#include <tlhelp32.h>
#include <cmath>
#include <algorithm>
#include <shellapi.h>
#include <unordered_set>
#include <unordered_map>
#include <cstdint>
#include <fstream>
#include <sstream>

namespace Dock {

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

constexpr UINT_PTR TIMER_ANIM_ID = 1001;
constexpr UINT_PTR TIMER_SLIDE_ID = 1002;
constexpr UINT_PTR TIMER_POLL_ID = 1003;
constexpr float PI = 3.14159265358979323846f;

// 生成可平铺的磨砂颗粒贴图（96px 随机细颗粒）：亮颗粒为极弱白点、暗颗粒为极弱压暗，
// 叠在 Dock 玻璃底部上形成类似宏观磨砂玻璃的细腻颗粒质感。
static ID2D1Bitmap* CreateFrostNoiseBitmap(ID2D1RenderTarget* rt) {
    if (!rt) return nullptr;
    constexpr UINT N = 96;
    std::vector<UINT32> px(N * N);
    uint32_t s = 0x9E3779B9u;
    auto nextRand = [&s]() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    };
    for (UINT i = 0; i < N * N; ++i) {
        uint32_t r = nextRand();
        float mag = static_cast<float>(r & 0xFFFFu) / 65535.0f;
        bool light = ((r >> 16) & 1u) == 0u;
        float alpha = light ? (0.012f + mag * 0.060f) : (0.010f + mag * 0.065f);
        UINT a = static_cast<UINT>(alpha * 255.0f + 0.5f);
        if (a > 255) a = 255;
        if (light) {
            UINT v = a; // 白色预乘：RGB = alpha
            px[i] = (a << 24) | (v << 16) | (v << 8) | v;
        } else {
            px[i] = (a << 24); // 黑色预乘：RGB = 0
        }
    }
    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    ID2D1Bitmap* bmp = nullptr;
    if (FAILED(rt->CreateBitmap(D2D1::SizeU(N, N), px.data(), N * sizeof(UINT32), &props, &bmp))) {
        return nullptr;
    }
    return bmp;
}

DockWindow::DockWindow()
    : m_hwnd(nullptr)
    , m_baseSize(58.0f)
    , m_maxSize(92.0f)
    , m_spread(155.0f)
    , m_padding(20.0f)
    , m_endPadding(28.0f)
    , m_barVisualHeight(78.0f)
    , m_bottomMargin(36.0f)
    , m_barHeight(150.0f)
    , m_barWidth(450.0f)
    , m_bgOpacity(0.80f)
    , m_lastD2DWidth(0)
    , m_lastD2DHeight(0)
    , m_showDot(true)
    , m_showTooltip(true)
    , m_autoHideEnabled(false)
    , m_slideSpeed(1)
    , m_cornerRadius(26.0f)
    , m_themeBgColor(D2D1::ColorF(0.10f, 0.11f, 0.14f, 0.80f))
    , m_themeBorderColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f))
    , m_lastOverlapCheckMs(0)
    , m_lastRunningCheckMs(0)
    , m_lastForegroundHwnd(nullptr)
    , m_lastDotForegroundHwnd(nullptr)
    , m_onOpenSettings(nullptr)
    , m_isMouseTracking(false)
    , m_isMouseInside(false)
    , m_mouseX(-1000)
    , m_mouseY(-1000)
    , m_isAnimating(false)
    , m_hoveredIndex(-1)
    , m_isContextMenuOpen(false)
    , m_isOverlapped(false)
    , m_hideProgress(0.0f)
    , m_targetHideProgress(0.0f)
    , m_hideGraceFrames(0)
    , m_isSlideAnimating(false)
    , m_blurApplied(false)
    , m_blurW(-1)
    , m_blurTop(-1)
    , m_blurBottom(-1)
    , m_blurRadius(-1)
    , m_externalDragActive(false)
    , m_insertIndex(-1)
    , m_insertGap(0.0f)
    , m_targetInsertGap(0.0f)
    , m_dragItemIndex(-1)
    , m_dragStartPos{ 0, 0 }
    , m_dragItemCurrentX(0.0f)
    , m_dragItemCurrentY(0.0f)
    , m_isDraggingItem(false)
    , m_isDragItemOutOfDock(false)
    , m_pBrushBg(nullptr)
    , m_pBrushBorder(nullptr)
    , m_pBrushDot(nullptr)
    , m_pBrushText(nullptr)
    , m_pBrushSmoke(nullptr)
    , m_pBrushInsertSlot(nullptr)
    , m_pNoiseBitmap(nullptr)
    , m_pBrushNoise(nullptr)
    , m_pTextFormatTooltip(nullptr) {
}

DockWindow::~DockWindow() {
    if (m_hwnd) {
        KillTimer(m_hwnd, TIMER_ANIM_ID);
        KillTimer(m_hwnd, TIMER_SLIDE_ID);
        KillTimer(m_hwnd, TIMER_POLL_ID);
    }
    for (auto& eff : m_vanishEffects) {
        if (eff.pBitmap) eff.pBitmap->Release();
    }
    m_vanishEffects.clear();

    if (m_pTextFormatTooltip) m_pTextFormatTooltip->Release();
    if (m_pBrushNoise) m_pBrushNoise->Release();
    if (m_pNoiseBitmap) m_pNoiseBitmap->Release();
    if (m_pBrushInsertSlot) m_pBrushInsertSlot->Release();
    if (m_pBrushSmoke) m_pBrushSmoke->Release();
    if (m_pBrushText) m_pBrushText->Release();
    if (m_pBrushDot) m_pBrushDot->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

bool DockWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MinimalMacDockWindow";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DockWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    RECT workArea;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);

    // Initial estimation of window coordinates
    int initialW = 480;
    int initialH = static_cast<int>(m_barHeight);
    int initialX = (screenWidth - initialW) / 2;
    int initialY = static_cast<int>(workArea.bottom - m_barHeight - m_bottomMargin);

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        CLASS_NAME,
        L"MacDock",
        WS_POPUP,
        initialX,
        initialY,
        initialW,
        initialH,
        nullptr,
        nullptr,
        GetModuleHandle(nullptr),
        this
    );

    if (!m_hwnd) return false;

    // Remove any Windows 11 outer border / frame to keep window 100% borderless & transparent
    Core::RemoveWindowBorder(m_hwnd);
    DragAcceptFiles(m_hwnd, TRUE);

    // Initialize Direct2D
    if (!m_d2d.Initialize(m_hwnd)) return false;

    // Create brushes
    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        // Deep modern frosted glass dark background
        rt->CreateSolidColorBrush(D2D1::ColorF(0.10f, 0.11f, 0.14f, 0.80f), &m_pBrushBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &m_pBrushBorder);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.95f, 0.98f, 0.95f), &m_pBrushDot);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.96f), &m_pBrushText);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.85f), &m_pBrushSmoke);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.28f, 0.60f, 1.0f, 0.22f), &m_pBrushInsertSlot);
        // 磨砂颗粒：可平铺噪点贴图 + 平铺画刷
        m_pNoiseBitmap = CreateFrostNoiseBitmap(rt);
        if (m_pNoiseBitmap) {
            D2D1_BITMAP_BRUSH_PROPERTIES bbp = D2D1::BitmapBrushProperties(
                D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
                D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            rt->CreateBitmapBrush(m_pNoiseBitmap, bbp, D2D1::BrushProperties(), &m_pBrushNoise);
        }
    }

    // Create tooltip font
    auto dwrite = m_d2d.GetDWriteFactory();
    if (dwrite) {
        dwrite->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            12.0f,
            L"zh-CN",
            &m_pTextFormatTooltip
        );
        if (m_pTextFormatTooltip) {
            m_pTextFormatTooltip->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pTextFormatTooltip->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    UpdateLayout();
    SetTimer(m_hwnd, TIMER_POLL_ID, 50, nullptr);
    return true;
}

void DockWindow::Show(bool show) {
    if (m_hwnd) {
        ShowWindow(m_hwnd, show ? SW_SHOW : SW_HIDE);
        UpdateWindow(m_hwnd);
    }
}

void DockWindow::Suspend() {
    if (!m_hwnd) return;
    ShowWindow(m_hwnd, SW_HIDE);
    KillTimer(m_hwnd, TIMER_ANIM_ID);
    KillTimer(m_hwnd, TIMER_SLIDE_ID);
    KillTimer(m_hwnd, TIMER_POLL_ID);
    m_isSlideAnimating = false;
    m_isAnimating = false;
}

void DockWindow::Resume() {
    if (!m_hwnd) return;
    m_hideProgress = 0.0f;
    m_targetHideProgress = 0.0f;
    m_isOverlapped = false;
    SetTimer(m_hwnd, TIMER_POLL_ID, 50, nullptr);
    ShowWindow(m_hwnd, SW_SHOW);
    UpdateLayoutPosition();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DockWindow::AddItem(const std::wstring& name, const std::wstring& path, ItemAction action) {
    auto item = std::make_unique<DockItem>();
    item->name = name;
    item->targetPath = path;
    item->action = action;
    item->baseSize = m_baseSize;
    item->currentSize = m_baseSize;
    item->targetSize = m_baseSize;

    if (action != ItemAction::ToggleLaunchpad && action != ItemAction::OpenSettings && action != ItemAction::Power) {
        item->LoadIconFromPath(m_d2d.GetWICFactory(), m_d2d.GetRenderTarget());
    }

    m_items.push_back(std::move(item));
    UpdateLayout();
}

bool DockWindow::PinApp(const std::wstring& name, const std::wstring& path) {
    return PinAppAtIndex(name, path, -1);
}

bool DockWindow::PinAppAtIndex(const std::wstring& name, const std::wstring& path, int targetIndex) {
    // Check if app already exists in dock
    int existingIndex = -1;
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i]->name == name || (!path.empty() && m_items[i]->targetPath == path)) {
            existingIndex = static_cast<int>(i);
            break;
        }
    }

    if (existingIndex != -1) {
        // Already pinned: if targetIndex specified, move it to targetIndex!
        if (targetIndex >= 0 && targetIndex < static_cast<int>(m_items.size()) && targetIndex != existingIndex) {
            auto item = std::move(m_items[existingIndex]);
            m_items.erase(m_items.begin() + existingIndex);
            if (targetIndex > existingIndex) targetIndex--;
            m_items.insert(m_items.begin() + targetIndex, std::move(item));
            m_externalDragActive = false;
            m_insertIndex = -1;
            m_insertGap = 0.0f;
            m_targetInsertGap = 0.0f;
            UpdateLayout();
            SaveConfig();
            return true;
        }
        m_externalDragActive = false;
        m_insertIndex = -1;
        m_insertGap = 0.0f;
        m_targetInsertGap = 0.0f;
        UpdateLayout();
        return false;
    }

    auto item = std::make_unique<DockItem>();
    item->name = name;
    item->targetPath = path;
    item->action = ItemAction::LaunchApp;
    item->baseSize = m_baseSize;
    // Start with physical landing scale for smooth bounce!
    item->currentSize = m_baseSize * 1.35f;
    item->targetSize = m_baseSize;
    item->LoadIconFromPath(m_d2d.GetWICFactory(), m_d2d.GetRenderTarget());

    if (targetIndex >= 0 && targetIndex <= static_cast<int>(m_items.size())) {
        m_items.insert(m_items.begin() + targetIndex, std::move(item));
    } else {
        // Default insertion: before settings, recycle bin and power button
        auto it = m_items.end();
        for (auto i = m_items.begin(); i != m_items.end(); ++i) {
            if ((*i)->action == ItemAction::OpenSettings || (*i)->action == ItemAction::RecycleBin || (*i)->action == ItemAction::Power) {
                it = i;
                break;
            }
        }
        m_items.insert(it, std::move(item));
    }

    m_externalDragActive = false;
    m_insertIndex = -1;
    m_insertGap = 0.0f;
    m_targetInsertGap = 0.0f;

    UpdateLayout();
    SaveConfig();

    if (!m_isAnimating) {
        SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
        m_isAnimating = true;
    }
    return true;
}

int DockWindow::ComputeInsertIndex(float localX) const {
    if (m_items.empty()) return -1;
    if (localX <= m_items[0]->centerX) {
        return 0;
    }
    if (localX >= m_items.back()->centerX) {
        return static_cast<int>(m_items.size());
    }
    for (size_t i = 0; i < m_items.size() - 1; ++i) {
        float midX = (m_items[i]->centerX + m_items[i + 1]->centerX) / 2.0f;
        if (localX < midX) {
            return static_cast<int>(i + 1);
        }
    }
    return static_cast<int>(m_items.size());
}

void DockWindow::OnExternalDragMove(int screenX, int screenY) {
    RECT winRect = {};
    GetWindowRect(m_hwnd, &winRect);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    bool isNearBottom = (screenY >= winRect.top - 60 && screenY <= screenHeight);
    bool isHorzOver = (screenX >= winRect.left - 50 && screenX <= winRect.right + 50);

    if (isNearBottom) {
        m_targetHideProgress = 0.0f;
        m_hideGraceFrames = 25;
        if (!m_isSlideAnimating) {
            SetTimer(m_hwnd, TIMER_SLIDE_ID, 16, nullptr);
            m_isSlideAnimating = true;
        }
    }

    if (isNearBottom && isHorzOver && !m_items.empty()) {
        m_externalDragActive = true;
        float localX = static_cast<float>(screenX - winRect.left);
        m_insertIndex = ComputeInsertIndex(localX);
        m_targetInsertGap = m_baseSize + m_padding;
    } else {
        m_externalDragActive = false;
        m_insertIndex = -1;
        m_targetInsertGap = 0.0f;
    }

    if (!m_isAnimating) {
        SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
        m_isAnimating = true;
    }
}

void DockWindow::OnExternalDragLeave() {
    m_externalDragActive = false;
    m_insertIndex = -1;
    m_targetInsertGap = 0.0f;
    if (!m_isAnimating) {
        SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
        m_isAnimating = true;
    }
}

void DockWindow::OnDropFiles(HDROP hDrop) {
    if (!hDrop) return;

    POINT dropPt = {};
    bool hasPt = (DragQueryPoint(hDrop, &dropPt) != FALSE);

    bool droppedOnLaunchpad = false;
    DockItem* launchpadItem = nullptr;
    if (hasPt) {
        for (const auto& item : m_items) {
            if (item->action == ItemAction::ToggleLaunchpad) {
                launchpadItem = item.get();
                float halfW = (std::max)(item->currentSize, m_baseSize) / 2.0f + m_padding * 0.5f;
                if (std::abs(static_cast<float>(dropPt.x) - item->centerX) <= halfW &&
                    dropPt.y >= item->centerY - halfW && dropPt.y <= m_barHeight) {
                    droppedOnLaunchpad = true;
                }
                break;
            }
        }
    }

    int insertIdx = (!droppedOnLaunchpad && hasPt) ? ComputeInsertIndex(static_cast<float>(dropPt.x)) : -1;

    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
    bool addedAny = false;
    for (UINT i = 0; i < count; ++i) {
        wchar_t szFile[MAX_PATH] = {};
        if (DragQueryFileW(hDrop, i, szFile, MAX_PATH) > 0) {
            std::wstring filePath = szFile;
            DWORD attr = GetFileAttributesW(filePath.c_str());
            if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
                continue;
            }

            if (!droppedOnLaunchpad) {
                size_t lastSlash = filePath.find_last_of(L"\\/");
                std::wstring fileName = (lastSlash != std::wstring::npos) ? filePath.substr(lastSlash + 1) : filePath;
                size_t lastDot = fileName.find_last_of(L'.');
                std::wstring appName = (lastDot != std::wstring::npos) ? fileName.substr(0, lastDot) : fileName;

                if (PinAppAtIndex(appName, filePath, insertIdx) && insertIdx >= 0) {
                    insertIdx++;
                }
            }

            if (m_onDropFiles) {
                m_onDropFiles(filePath);
            }
            addedAny = true;
        }
    }

    if (droppedOnLaunchpad && addedAny && launchpadItem) {
        launchpadItem->currentSize = m_baseSize * 1.25f;
        launchpadItem->targetSize = m_baseSize;
        if (!m_isAnimating) {
            SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
            m_isAnimating = true;
        }
    }

    DragFinish(hDrop);
}

void DockWindow::TriggerVanishEffect(int itemIndex) {
    if (itemIndex < 0 || itemIndex >= static_cast<int>(m_items.size())) return;
    auto& item = m_items[itemIndex];

    VanishEffect effect;
    effect.centerX = item->centerX;
    effect.centerY = item->centerY;
    effect.progress = 0.0f;
    effect.pBitmap = item->pBitmap;
    if (effect.pBitmap) {
        effect.pBitmap->AddRef();
    }

    // Generate 8 smoke puff particles spreading outward in a circle
    for (int i = 0; i < 8; ++i) {
        float angle = (i / 8.0f) * 2.0f * PI + (rand() % 100 / 100.0f) * 0.4f;
        float speed = 1.8f + (rand() % 100 / 100.0f) * 2.2f;
        SmokeParticle p;
        p.x = effect.centerX + std::cos(angle) * 8.0f;
        p.y = effect.centerY + std::sin(angle) * 8.0f;
        p.vx = std::cos(angle) * speed;
        p.vy = std::sin(angle) * speed;
        p.radius = 8.0f + (rand() % 100 / 100.0f) * 5.0f;
        p.alpha = 0.85f;
        effect.particles.push_back(p);
    }

    m_vanishEffects.push_back(effect);

    m_items.erase(m_items.begin() + itemIndex);
    UpdateLayout();
    SaveConfig();

    if (!m_isAnimating) {
        SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
        m_isAnimating = true;
    }
}

void DockWindow::LoadConfig() {
    auto& cfg = Settings::SettingsManager::Instance().Config();
    if (!cfg.pinnedApps.empty()) {
        m_items.clear();
        bool hasPower = false;
        for (const auto& item : cfg.pinnedApps) {
            ItemAction act = ItemAction::LaunchApp;
            if (item.action == L"launchpad") act = ItemAction::ToggleLaunchpad;
            else if (item.action == L"settings") act = ItemAction::OpenSettings;
            else if (item.action == L"power" || item.name == L"关机") { act = ItemAction::Power; hasPower = true; }
            else if (item.action == L"recyclebin" || item.name == L"回收站" || item.path == L"shell:RecycleBinFolder") act = ItemAction::RecycleBin;

            AddItem(item.name, item.path, act);
        }
        // If power button is not in existing user config, append it to the far right by default
        if (!hasPower) {
            AddItem(L"关机", L"", ItemAction::Power);
            SaveConfig();
        }
        return;
    }

    // Default items
    m_items.clear();
    AddItem(L"启动台", L"", ItemAction::ToggleLaunchpad);
    AddItem(L"资源管理器", L"C:\\Windows\\explorer.exe", ItemAction::LaunchApp);
    AddItem(L"回收站", L"shell:RecycleBinFolder", ItemAction::RecycleBin);
    AddItem(L"设置", L"", ItemAction::OpenSettings);
    AddItem(L"关机", L"", ItemAction::Power);
}

void DockWindow::SaveConfig() {
    auto& cfg = Settings::SettingsManager::Instance().Config();
    cfg.pinnedApps.clear();

    for (size_t i = 0; i < m_items.size(); ++i) {
        const auto& item = m_items[i];
        Settings::PinnedAppConfig pa;
        pa.name = item->name;
        pa.path = item->targetPath;
        if (item->action == ItemAction::ToggleLaunchpad) {
            pa.action = L"launchpad";
            pa.icon = L"launchpad";
        } else if (item->action == ItemAction::OpenSettings) {
            pa.action = L"settings";
            pa.icon = L"settings";
        } else if (item->action == ItemAction::Power) {
            pa.action = L"power";
            pa.icon = L"power";
        } else if (item->action == ItemAction::RecycleBin) {
            pa.action = L"recyclebin";
            pa.path = L"shell:RecycleBinFolder";
        } else {
            pa.action = L"launch";
        }
        cfg.pinnedApps.push_back(pa);
    }

    std::wstring configPath = GetExecutableDir() + L"\\config.json";
    cfg.SaveToFile(configPath);
}

void DockWindow::DrawLaunchpadIcon(ID2D1RenderTarget* rt, const D2D1_RECT_F& rect) {
    float width = rect.right - rect.left;
    float height = rect.bottom - rect.top;
    float size = (width < height) ? width : height;
    float radius = size * 0.22f;

    // 1. Base squircle
    D2D1_ROUNDED_RECT baseSquircle = D2D1::RoundedRect(rect, radius, radius);
    ID2D1SolidColorBrush* pBrush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.13f, 0.15f, 0.21f, 0.95f), &pBrush);
    if (pBrush) {
        rt->FillRoundedRectangle(baseSquircle, pBrush);
        pBrush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f));
        rt->DrawRoundedRectangle(baseSquircle, pBrush, 1.2f);
        pBrush->Release();
    }

    // 2. 3x3 colorful app grid inside
    float margin = size * 0.19f;
    float gridW = size - margin * 2.0f;
    float tileSize = gridW / 3.6f;
    float gap = (gridW - 3.0f * tileSize) / 2.0f;
    float tileRadius = tileSize * 0.28f;

    const D2D1_COLOR_F colors[3][3] = {
        { D2D1::ColorF(0.18f, 0.54f, 0.98f, 1.0f), D2D1::ColorF(0.96f, 0.32f, 0.35f, 1.0f), D2D1::ColorF(0.18f, 0.80f, 0.44f, 1.0f) },
        { D2D1::ColorF(0.98f, 0.60f, 0.12f, 1.0f), D2D1::ColorF(0.65f, 0.35f, 0.98f, 1.0f), D2D1::ColorF(0.15f, 0.78f, 0.90f, 1.0f) },
        { D2D1::ColorF(0.95f, 0.32f, 0.65f, 1.0f), D2D1::ColorF(0.98f, 0.80f, 0.18f, 1.0f), D2D1::ColorF(0.32f, 0.45f, 0.98f, 1.0f) }
    };

    ID2D1SolidColorBrush* pTileBrush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &pTileBrush);
    if (pTileBrush) {
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                float tLeft = rect.left + margin + c * (tileSize + gap);
                float tTop = rect.top + margin + r * (tileSize + gap);
                D2D1_ROUNDED_RECT tile = D2D1::RoundedRect(
                    D2D1::RectF(tLeft, tTop, tLeft + tileSize, tTop + tileSize),
                    tileRadius,
                    tileRadius
                );
                pTileBrush->SetColor(colors[r][c]);
                rt->FillRoundedRectangle(tile, pTileBrush);
            }
        }
        pTileBrush->Release();
    }
}

void DockWindow::DrawSettingsIcon(ID2D1RenderTarget* rt, const D2D1_RECT_F& rect) {
    float width = rect.right - rect.left;
    float height = rect.bottom - rect.top;
    float size = (width < height) ? width : height;
    float radius = size * 0.22f;

    // 1. Base squircle
    D2D1_ROUNDED_RECT baseSquircle = D2D1::RoundedRect(rect, radius, radius);
    ID2D1SolidColorBrush* pBrush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.18f, 0.20f, 0.25f, 0.95f), &pBrush);
    if (pBrush) {
        rt->FillRoundedRectangle(baseSquircle, pBrush);
        pBrush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f));
        rt->DrawRoundedRectangle(baseSquircle, pBrush, 1.2f);
    }

    // 2. Precision mechanical gear
    float cx = (rect.left + rect.right) / 2.0f;
    float cy = (rect.top + rect.bottom) / 2.0f;
    float outerR = size * 0.25f;
    float holeR = size * 0.08f;
    float toothW = size * 0.10f;
    float toothH = size * 0.12f;

    D2D1_MATRIX_3X2_F oldTransform;
    rt->GetTransform(&oldTransform);

    ID2D1SolidColorBrush* pGearBrush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.85f, 0.88f, 0.92f, 0.96f), &pGearBrush);

    if (pGearBrush) {
        for (int i = 0; i < 8; ++i) {
            float angle = i * 45.0f;
            rt->SetTransform(D2D1::Matrix3x2F::Rotation(angle, D2D1::Point2F(cx, cy)) * oldTransform);
            D2D1_ROUNDED_RECT tooth = D2D1::RoundedRect(
                D2D1::RectF(cx - toothW / 2.0f, cy - outerR - toothH * 0.45f, cx + toothW / 2.0f, cy - outerR + toothH * 0.55f),
                2.5f,
                2.5f
            );
            rt->FillRoundedRectangle(tooth, pGearBrush);
        }

        rt->SetTransform(oldTransform);

        D2D1_ELLIPSE body = D2D1::Ellipse(D2D1::Point2F(cx, cy), outerR, outerR);
        rt->FillEllipse(body, pGearBrush);

        pGearBrush->SetColor(D2D1::ColorF(0.18f, 0.20f, 0.25f, 1.0f));
        D2D1_ELLIPSE hole = D2D1::Ellipse(D2D1::Point2F(cx, cy), holeR, holeR);
        rt->FillEllipse(hole, pGearBrush);

        pGearBrush->SetColor(D2D1::ColorF(0.85f, 0.88f, 0.92f, 0.96f));
        D2D1_ELLIPSE axle = D2D1::Ellipse(D2D1::Point2F(cx, cy), holeR * 0.45f, holeR * 0.45f);
        rt->FillEllipse(axle, pGearBrush);

        pGearBrush->Release();
    }

    if (pBrush) pBrush->Release();
}

void DockWindow::DrawPowerIcon(ID2D1RenderTarget* rt, const D2D1_RECT_F& rect) {
    float width = rect.right - rect.left;
    float height = rect.bottom - rect.top;
    float size = (width < height) ? width : height;
    float radius = size * 0.22f;

    // 1. Base squircle
    D2D1_ROUNDED_RECT baseSquircle = D2D1::RoundedRect(rect, radius, radius);
    ID2D1SolidColorBrush* pBrush = nullptr;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.20f, 0.17f, 0.20f, 0.95f), &pBrush);
    if (pBrush) {
        rt->FillRoundedRectangle(baseSquircle, pBrush);
        pBrush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f));
        rt->DrawRoundedRectangle(baseSquircle, pBrush, 1.2f);
        pBrush->Release();
    }

    // 2. Power Symbol (IEC 5009 standard: open circular arc + vertical bar)
    float cx = (rect.left + rect.right) / 2.0f;
    float cy = (rect.top + rect.bottom) / 2.0f;
    float r = size * 0.22f;
    float strokeW = size * 0.075f;

    ID2D1SolidColorBrush* pSymbolBrush = nullptr;
    // Apple macOS Crimson Coral Red (#FF453A)
    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.28f, 0.24f, 0.96f), &pSymbolBrush);

    if (pSymbolBrush && m_d2d.GetFactory()) {
        ID2D1StrokeStyle* pStrokeStyle = nullptr;
        D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND
        );
        m_d2d.GetFactory()->CreateStrokeStyle(sp, nullptr, 0, &pStrokeStyle);

        // Circular arc sweeping clockwise (300 degree open arc with 60 deg top gap)
        float startX = cx + r * 0.50f;
        float startY = cy - r * 0.866f;
        float endX = cx - r * 0.50f;
        float endY = cy - r * 0.866f;

        ID2D1PathGeometry* pPath = nullptr;
        if (SUCCEEDED(m_d2d.GetFactory()->CreatePathGeometry(&pPath)) && pPath) {
            ID2D1GeometrySink* pSink = nullptr;
            if (SUCCEEDED(pPath->Open(&pSink)) && pSink) {
                pSink->BeginFigure(D2D1::Point2F(startX, startY), D2D1_FIGURE_BEGIN_HOLLOW);
                pSink->AddArc(D2D1::ArcSegment(
                    D2D1::Point2F(endX, endY),
                    D2D1::SizeF(r, r),
                    0.0f,
                    D2D1_SWEEP_DIRECTION_CLOCKWISE,
                    D2D1_ARC_SIZE_LARGE
                ));
                pSink->EndFigure(D2D1_FIGURE_END_OPEN);
                pSink->Close();
                pSink->Release();

                rt->DrawGeometry(pPath, pSymbolBrush, strokeW, pStrokeStyle);
            }
            pPath->Release();
        }

        // Vertical bar through the top gap
        rt->DrawLine(
            D2D1::Point2F(cx, cy - r * 1.18f),
            D2D1::Point2F(cx, cy - r * 0.08f),
            pSymbolBrush,
            strokeW,
            pStrokeStyle
        );

        if (pStrokeStyle) pStrokeStyle->Release();
        pSymbolBrush->Release();
    }
}

void DockWindow::PerformShutdown() {
    if (MessageBoxW(
        m_hwnd,
        L"您确定现在要关闭计算机吗？\n\n请在关机前保存所有未保存的工作与文档。",
        L"系统关机确认",
        MB_YESNO | MB_ICONQUESTION | MB_TOPMOST
    ) == IDYES) {
        HANDLE hToken = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            TOKEN_PRIVILEGES tp = {};
            LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr);
            CloseHandle(hToken);
        }
        ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER);
        ShellExecuteW(nullptr, L"open", L"shutdown.exe", L"/s /t 0", nullptr, SW_HIDE);
    }
}

void DockWindow::PerformReboot() {
    if (MessageBoxW(
        m_hwnd,
        L"您确定现在要重新启动计算机吗？\n\n请在重启前保存所有未保存的工作与文档。",
        L"系统重启确认",
        MB_YESNO | MB_ICONQUESTION | MB_TOPMOST
    ) == IDYES) {
        HANDLE hToken = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            TOKEN_PRIVILEGES tp = {};
            LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr);
            CloseHandle(hToken);
        }
        ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER);
        ShellExecuteW(nullptr, L"open", L"shutdown.exe", L"/r /t 0", nullptr, SW_HIDE);
    }
}

void DockWindow::PerformSleep() {
    typedef BOOLEAN (WINAPI *PFN_SetSuspendState)(BOOLEAN, BOOLEAN, BOOLEAN);
    HMODULE hPowrProf = LoadLibraryW(L"powrprof.dll");
    if (hPowrProf) {
        auto pfn = (PFN_SetSuspendState)GetProcAddress(hPowrProf, "SetSuspendState");
        if (pfn) {
            pfn(FALSE, TRUE, FALSE);
        }
        FreeLibrary(hPowrProf);
    } else {
        ShellExecuteW(nullptr, L"open", L"rundll32.exe", L"powrprof.dll,SetSuspendState 0,1,0", nullptr, SW_HIDE);
    }
}

void DockWindow::OnRButtonUp(int x, int y) {
    int clickedIndex = -1;
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (std::abs(static_cast<float>(x) - m_items[i]->centerX) < m_items[i]->currentSize / 2.0f &&
            std::abs(static_cast<float>(y) - m_items[i]->centerY) < m_items[i]->currentSize / 2.0f) {
            clickedIndex = static_cast<int>(i);
            break;
        }
    }

    RECT winRect = {};
    GetWindowRect(m_hwnd, &winRect);

    float barBottom = m_barHeight - 6.0f;
    float barTop = barBottom - m_barVisualHeight;

    if (clickedIndex >= 0 && clickedIndex < static_cast<int>(m_items.size())) {
        auto& item = m_items[clickedIndex];
        HMENU hMenu = CreatePopupMenu();

        if (item->action == ItemAction::Power) {
            AppendMenuW(hMenu, MF_STRING, 1010, L"⏻ 关闭计算机...");
            AppendMenuW(hMenu, MF_STRING, 1011, L"🔄 重新启动...");
            AppendMenuW(hMenu, MF_STRING, 1012, L"💤 睡眠");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, 1002, L"从程序坞中移除");
        } else {
            std::wstring openText = L"打开 " + item->name;
            AppendMenuW(hMenu, MF_STRING, 1001, openText.c_str());

            if (item->action == ItemAction::LaunchApp) {
                AppendMenuW(hMenu, MF_STRING, 1004, L"新开实例");
                AppendMenuW(hMenu, MF_STRING, 1005, L"打开文件所在位置");
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, 1002, L"从程序坞中移除");
            } else if (item->action == ItemAction::RecycleBin) {
                SHQUERYRBINFO qrb = { sizeof(SHQUERYRBINFO) };
                bool hasItems = (SHQueryRecycleBinW(nullptr, &qrb) == S_OK && qrb.i64NumItems > 0);
                UINT emptyFlags = hasItems ? MF_STRING : (MF_STRING | MF_DISABLED | MF_GRAYED);
                AppendMenuW(hMenu, emptyFlags, 1003, L"清空回收站");
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, 1002, L"从程序坞中移除");
            }
        }

        // Position popup cleanly ABOVE the dock and centered horizontally on the clicked icon
        int itemScreenCenterX = winRect.left + static_cast<int>(item->centerX);
        float iconBaseline = barBottom - (m_barVisualHeight - m_baseSize) / 2.0f;
        float iconTop = iconBaseline - item->currentSize;
        float visualTopY = (std::min)(barTop, iconTop);
        int menuScreenY = winRect.top + static_cast<int>(visualTopY) - 10;

        m_isContextMenuOpen = true;
        SetForegroundWindow(m_hwnd);

        int cmd = TrackPopupMenuEx(
            hMenu,
            TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_CENTERALIGN,
            itemScreenCenterX,
            menuScreenY,
            m_hwnd,
            nullptr
        );

        DestroyMenu(hMenu);
        PostMessageW(m_hwnd, WM_NULL, 0, 0);
        m_isContextMenuOpen = false;

        // Check if mouse left dock while menu was active
        POINT curPt;
        GetCursorPos(&curPt);
        if (!PtInRect(&winRect, curPt)) {
            OnMouseLeave();
            if (!m_isAnimating) {
                SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
                m_isAnimating = true;
            }
        }

        if (cmd == 1001) {
            if (item->action == ItemAction::LaunchApp) {
                ActivateOrLaunchApp(item->targetPath, false);
            } else if (item->action == ItemAction::ToggleLaunchpad && m_onToggleLaunchpad) {
                m_onToggleLaunchpad();
            } else if (item->action == ItemAction::OpenSettings) {
                if (m_onOpenSettings) {
                    m_onOpenSettings();
                } else {
                    MessageBoxW(m_hwnd, L"设置面板模块就绪！", L"设置", MB_OK | MB_ICONINFORMATION);
                }
            } else if (item->action == ItemAction::RecycleBin) {
                ShellExecuteW(nullptr, L"open", L"shell:RecycleBinFolder", nullptr, nullptr, SW_SHOWNORMAL);
            } else if (item->action == ItemAction::Power) {
                PerformShutdown();
            }
        } else if (cmd == 1002) {
            TriggerVanishEffect(clickedIndex);
        } else if (cmd == 1003 && item->action == ItemAction::RecycleBin) {
            if (SUCCEEDED(SHEmptyRecycleBinW(m_hwnd, nullptr, 0))) {
                item->ReloadIcon(m_d2d.GetWICFactory(), m_d2d.GetRenderTarget());
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        } else if (cmd == 1004 && item->action == ItemAction::LaunchApp) {
            ActivateOrLaunchApp(item->targetPath, true);
        } else if (cmd == 1005 && item->action == ItemAction::LaunchApp) {
            std::wstring resolved = DockItem::ResolvePath(item->targetPath);
            if (resolved.empty()) resolved = item->targetPath;
            std::wstring param = L"/select,\"" + resolved + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", param.c_str(), nullptr, SW_SHOWNORMAL);
        } else if (cmd == 1010) {
            PerformShutdown();
        } else if (cmd == 1011) {
            PerformReboot();
        } else if (cmd == 1012) {
            PerformSleep();
        }
    } else {
        // Right clicked blank area of the dock bar
        HMENU hMenu = CreatePopupMenu();
        AppendMenuW(hMenu, MF_STRING | MF_DISABLED, 0, L"Macify");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, 2001, L"打开启动台");
        AppendMenuW(hMenu, MF_STRING, 2002, L"设置");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, 2003, L"退出程序");

        int clickScreenX = winRect.left + x;
        int menuScreenY = winRect.top + static_cast<int>(barTop) - 10;

        m_isContextMenuOpen = true;
        SetForegroundWindow(m_hwnd);

        int cmd = TrackPopupMenuEx(
            hMenu,
            TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_CENTERALIGN,
            clickScreenX,
            menuScreenY,
            m_hwnd,
            nullptr
        );

        DestroyMenu(hMenu);
        PostMessageW(m_hwnd, WM_NULL, 0, 0);
        m_isContextMenuOpen = false;

        POINT curPt;
        GetCursorPos(&curPt);
        if (!PtInRect(&winRect, curPt)) {
            OnMouseLeave();
            if (!m_isAnimating) {
                SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
                m_isAnimating = true;
            }
        }

        if (cmd == 2001 && m_onToggleLaunchpad) {
            m_onToggleLaunchpad();
        } else if (cmd == 2002) {
            if (m_onOpenSettings) {
                m_onOpenSettings();
            }
        } else if (cmd == 2003) {
            PostQuitMessage(0);
        }
    }
}

void DockWindow::UpdateLayout() {
    if (m_items.empty()) return;

    // Calculate total width generously with end padding, inter-item spacing and insertion gap
    float totalItemWidth = 0.0f;
    for (const auto& item : m_items) {
        totalItemWidth += item->currentSize;
    }
    m_barWidth = totalItemWidth + (m_items.size() - 1) * m_padding + m_endPadding * 2.0f + m_insertGap;

    UpdateBlurRegion();
    UpdateLayoutPosition();
}

void DockWindow::UpdateBlurRegion() {
    if (!m_hwnd) return;
    const int barW = static_cast<int>(std::lround(m_barWidth));
    const int barBottom = static_cast<int>(std::lround(m_barHeight - 6.0f));
    const int barTop = static_cast<int>(std::lround(m_barHeight - 6.0f - m_barVisualHeight));
    // 底座两端固定为 50% 圆角：半径 = 底座高度的一半，形成完整胶囊形。
    const int radius = static_cast<int>(std::lround(m_barVisualHeight * 0.5f));
    if (m_blurApplied && barW == m_blurW && barTop == m_blurTop && barBottom == m_blurBottom && radius == m_blurRadius) {
        return; // 几何未变，避免重复调用 DWM
    }
    m_blurApplied = true;
    m_blurW = barW;
    m_blurTop = barTop;
    m_blurBottom = barBottom;
    m_blurRadius = radius;
    // 仅对 Dock 底座圆角条开启毛玻璃模糊，不覆盖上方悬停放大图标区域
    Core::EnableRoundedBlurBehind(m_hwnd, 0, barTop, barW, barBottom, radius);
}

void DockWindow::UpdateLayoutPosition() {
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);

    bool isTaskbarAtBottom = (workArea.bottom < screenHeight - 10);
    int baselineY = workArea.bottom;

    int restingY = static_cast<int>(baselineY - m_barHeight - m_bottomMargin);
    // When hidden, dock slides neatly below work area boundary
    int hiddenY = isTaskbarAtBottom ? (baselineY - 4) : (screenHeight - 4);

    int currentY = static_cast<int>(restingY + (hiddenY - restingY) * m_hideProgress);
    int winX = static_cast<int>((screenWidth - m_barWidth) / 2);
    int winW = static_cast<int>(m_barWidth);
    int winH = static_cast<int>(m_barHeight);

    SetWindowPos(m_hwnd, nullptr, winX, currentY, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    if (winW != m_lastD2DWidth || winH != m_lastD2DHeight) {
        m_d2d.Resize(winW, winH);
        m_lastD2DWidth = winW;
        m_lastD2DHeight = winH;
    }

    // Compute center X of each icon (leaving insertion gap if dragging over dock)
    float currentX = m_endPadding;
    float barBottom = m_barHeight - 6.0f;
    float iconBaseline = barBottom - (m_barVisualHeight - m_baseSize) / 2.0f;

    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_insertIndex >= 0 && static_cast<int>(i) == m_insertIndex && m_insertGap > 0.0f) {
            currentX += m_insertGap;
        }
        m_items[i]->centerX = currentX + m_items[i]->currentSize / 2.0f;
        m_items[i]->centerY = iconBaseline - m_items[i]->currentSize / 2.0f;
        currentX += m_items[i]->currentSize + m_padding;
    }

    InvalidateRect(m_hwnd, nullptr, FALSE);
}

struct OverlapContext {
    HWND dockHwnd;
    int dockTop;
    int dockLeft;
    int dockRight;
    int screenHeight;
    bool hasOverlap;
    bool passedDesktopLayer;
};

static BOOL CALLBACK EnumOverlapProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<OverlapContext*>(lParam);
    if (!hwnd || hwnd == ctx->dockHwnd) return TRUE;

    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;

    // Filter invisible or non-app styles
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
    if (!(style & WS_VISIBLE)) return TRUE;

    LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
    // Ignore click-through transparent overlays
    if (exStyle & WS_EX_TRANSPARENT) return TRUE;

    // Tool windows without taskbar entry are usually popups/tooltips, ignore unless large
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) {
        return TRUE;
    }

    wchar_t cls[64] = {};
    GetClassNameW(hwnd, cls, 63);

    // If we encounter Progman or WorkerW (Desktop), any window enumerated AFTER it in Z-order
    // is behind the desktop (e.g. Win+D Show Desktop mode)
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0) {
        ctx->passedDesktopLayer = true;
        return TRUE;
    }
    if (ctx->passedDesktopLayer) {
        return TRUE; // Ignore windows hidden behind the desktop
    }

    // Ignore desktop wallpaper and system shells
    if (wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(cls, L"Windows.UI.Core.CoreWindow") == 0) {
        return TRUE;
    }

    // Ignore our own windows
    if (wcscmp(cls, L"MinimalMacDockWindow") == 0 || 
        wcscmp(cls, L"MinimalMacDrawerWindow") == 0 || 
        wcscmp(cls, L"MinimalDesktopWidgetHost") == 0 ||
        wcscmp(cls, L"MacDesktopSettingsWindow") == 0 ||
        wcscmp(cls, L"MacifyOnboardingWindow") == 0) {
        return TRUE;
    }

    // Filter cloaked windows (hidden by Windows 10/11: UWP suspended, virtual desktop, etc.)
    int cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return TRUE;
    }

    // Ensure the window is on the same monitor as the dock
    HMONITOR hWinMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL);
    HMONITOR hDockMon = MonitorFromWindow(ctx->dockHwnd, MONITOR_DEFAULTTOPRIMARY);
    if (hWinMon && hDockMon && hWinMon != hDockMon) {
        return TRUE;
    }

    // Ignore owned popup windows that are not main app windows
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) {
        return TRUE;
    }

    // Check window bounds
    RECT rc;
    if (GetWindowRect(hwnd, &rc)) {
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w >= 180 && h >= 120) {
            // Window bottom enters the dock visual vertical area
            if (rc.bottom > ctx->dockTop && rc.top < ctx->screenHeight) {
                // Window horizontally intersects the dock area
                if (rc.right > ctx->dockLeft && rc.left < ctx->dockRight) {
                    ctx->hasOverlap = true;
                    return FALSE; // Found real overlap! Stop enumeration
                }
            }
        }
    }

    return TRUE;
}

bool DockWindow::CheckOverlap() {
    // If Launchpad is currently open, do not auto-hide the dock
    if (m_isLaunchpadOpen && m_isLaunchpadOpen()) {
        return false;
    }

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int baselineY = workArea.bottom;

    // Visual dock top: Dock sits from (baselineY - m_barVisualHeight - m_bottomMargin) to (baselineY - m_bottomMargin).
    // A window only overlaps if its bottom edge actually enters this visual area!
    int dockVisualTop = baselineY - static_cast<int>(m_barVisualHeight + m_bottomMargin);

    // Left and right bounds of the resting dock bar with 15px margin
    int winW = static_cast<int>(m_barWidth);
    int winX = (screenWidth - winW) / 2;
    int dockLeft = winX - 15;
    int dockRight = winX + winW + 15;

    OverlapContext ctx;
    ctx.dockHwnd = m_hwnd;
    ctx.dockTop = dockVisualTop;
    ctx.dockLeft = dockLeft;
    ctx.dockRight = dockRight;
    ctx.screenHeight = screenHeight;
    ctx.hasOverlap = false;
    ctx.passedDesktopLayer = false;

    EnumWindows(EnumOverlapProc, reinterpret_cast<LPARAM>(&ctx));

    return ctx.hasOverlap;
}

void DockWindow::ApplySettings(float baseSize, float maxSize, float spread, float bottomMargin, 
                               float barVisualHeight, float bgOpacity, bool showDot, bool showTooltip, bool autoHide, int slideSpeed) {
    m_baseSize = baseSize;
    m_maxSize = maxSize;
    m_spread = spread;
    m_bottomMargin = bottomMargin;
    m_barVisualHeight = barVisualHeight;
    m_bgOpacity = bgOpacity;
    m_showDot = showDot;
    m_showTooltip = showTooltip;
    m_autoHideEnabled = autoHide;
    m_slideSpeed = slideSpeed;

    UpdateBlurRegion();

    if (m_pBrushBg) {
        // 使用主题调色板给定的 alpha（主题可单独控制底座通透度；如冰晶玻璃更透明）
        m_pBrushBg->SetColor(D2D1::ColorF(m_themeBgColor.r, m_themeBgColor.g, m_themeBgColor.b, m_themeBgColor.a));
    }

    for (auto& item : m_items) {
        item->baseSize = m_baseSize;
        item->currentSize = m_baseSize;
        item->targetSize = m_baseSize;
    }

    UpdateLayout();
    UpdateLayoutPosition();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DockWindow::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, float cornerRadius) {
    m_themeBgColor = bg;
    m_themeBorderColor = border;
    m_cornerRadius = cornerRadius;

    UpdateBlurRegion();

    if (m_pBrushBg) {
        m_pBrushBg->SetColor(D2D1::ColorF(bg.r, bg.g, bg.b, bg.a));
    }
    if (m_pBrushBorder) {
        m_pBrushBorder->SetColor(border);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DockWindow::UpdateAutoHide() {
    if (!m_autoHideEnabled) {
        if (m_hideProgress > 0.0f) {
            m_targetHideProgress = 0.0f;
            if (!m_isSlideAnimating) {
                SetTimer(m_hwnd, TIMER_SLIDE_ID, 16, nullptr);
                m_isSlideAnimating = true;
            }
        }
        return;
    }

    if (m_isContextMenuOpen) {
        return;
    }

    ULONGLONG now = GetTickCount64();
    HWND fg = GetForegroundWindow();
    bool fgChanged = (fg != m_lastForegroundHwnd);

    if (fgChanged || now - m_lastOverlapCheckMs >= 250) {
        m_lastForegroundHwnd = fg;
        m_lastOverlapCheckMs = now;
        m_isOverlapped = CheckOverlap();
    }

    POINT pt;
    GetCursorPos(&pt);

    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    bool isTaskbarAtBottom = (workArea.bottom < screenHeight - 10);
    int baselineY = workArea.bottom;

    int winW = static_cast<int>(m_barWidth);
    int winH = static_cast<int>(m_barHeight);
    int winX = static_cast<int>((screenWidth - m_barWidth) / 2);
    int restingY = static_cast<int>(baselineY - m_barHeight - m_bottomMargin);

    RECT restingRect = { winX, restingY, winX + winW, restingY + winH };
    bool isHorizontallyOverDock = (pt.x >= winX - 30 && pt.x <= winX + winW + 30);
    bool isMouseInRestingDock = PtInRect(&restingRect, pt);

    RECT currentWinRect = {};
    GetWindowRect(m_hwnd, &currentWinRect);
    bool isMouseInCurrentWindow = PtInRect(&currentWinRect, pt);

    // Trigger zone detection:
    // When dock is hidden or retreating, user triggers reveal by moving mouse to the bottom boundary of the desktop/work area
    // within the dock's horizontal span.
    // If the Windows taskbar is visible at the bottom (pt.y >= baselineY), the user is interacting with the Windows taskbar!
    // Never trigger Dock reveal from inside the Windows taskbar.
    // 底部唤出触发带高度(px):只有鼠标进入这条紧贴屏幕/工作区底边的窄带时才滑出 Dock。
    // 数值越小越"贴底",越不会在鼠标尚未到达底部时误触发。
    constexpr int REVEAL_TRIGGER_HEIGHT = 4;
    bool isTriggerActive = false;
    if (isHorizontallyOverDock) {
        if (isTaskbarAtBottom) {
            // 任务栏在底部:触发带位于任务栏上边缘正上方
            isTriggerActive = (pt.y >= baselineY - REVEAL_TRIGGER_HEIGHT && pt.y < baselineY);
        } else {
            // 任务栏隐藏:触发带位于屏幕底边
            isTriggerActive = (pt.y >= screenHeight - REVEAL_TRIGGER_HEIGHT);
        }
    }

    if (!m_isOverlapped) {
        // On desktop: dock always stays fully visible
        m_targetHideProgress = 0.0f;
        m_hideGraceFrames = 0;
    } else {
        // When overlapping window exists
        if (m_targetHideProgress == 0.0f) {
            // Dock is currently visible or staying visible:
            // It stays shown if mouse is in the dock window, or inside the resting dock rect,
            // or in the margin between dock and baselineY (still interacting with dock area).
            bool isMouseInDockArea = (isMouseInCurrentWindow || isMouseInRestingDock || m_isMouseInside);
            if (isHorizontallyOverDock && pt.y >= restingRect.top && pt.y < baselineY) {
                isMouseInDockArea = true;
            }

            // If mouse moved onto the Windows taskbar (pt.y >= baselineY), it has explicitly left the dock!
            if (isTaskbarAtBottom && pt.y >= baselineY) {
                isMouseInDockArea = false;
            }

            if (isMouseInDockArea) {
                m_hideGraceFrames = 12; // ~600ms grace period
            } else {
                if (m_hideGraceFrames > 0) {
                    m_hideGraceFrames--;
                } else {
                    m_targetHideProgress = 1.0f;
                }
            }
        } else {
            // Dock is currently retreating or hidden (m_targetHideProgress == 1.0f):
            // 只在鼠标真正进入底部窄触发带时才唤出 Dock。
            // 不再用整个 resting dock 矩形(约 150px 高)触发——那会导致鼠标
            // "还没到底部"就弹出 Dock。回退动画扫过鼠标也不会误触发。
            if (isTriggerActive) {
                m_targetHideProgress = 0.0f;
                m_hideGraceFrames = 12;
            }
        }
    }

    if (m_hideProgress != m_targetHideProgress) {
        if (!m_isSlideAnimating) {
            SetTimer(m_hwnd, TIMER_SLIDE_ID, 16, nullptr);
            m_isSlideAnimating = true;
        }
    }
}

void DockWindow::AnimateSlide() {
    float speedFactor = 0.22f;
    if (m_slideSpeed == 0) speedFactor = 0.42f;
    else if (m_slideSpeed == 2) speedFactor = 0.12f;

    float diff = m_targetHideProgress - m_hideProgress;
    if (std::abs(diff) > 0.005f) {
        // Silky smooth ease-out interpolation
        m_hideProgress += diff * speedFactor;
    } else {
        m_hideProgress = m_targetHideProgress;
    }

    UpdateLayoutPosition();

    if (m_hideProgress == m_targetHideProgress) {
        KillTimer(m_hwnd, TIMER_SLIDE_ID);
        m_isSlideAnimating = false;
    }
}

static std::wstring GetLowerResolvedPath(DockItem& item) {
    if (!item.cachedResolvedLower.empty()) return item.cachedResolvedLower;
    if (item.targetPath.empty()) return L"";
    std::wstring resolved = DockItem::ResolvePath(item.targetPath);
    if (resolved.empty()) resolved = item.targetPath;
    std::transform(resolved.begin(), resolved.end(), resolved.begin(), ::towlower);
    item.cachedResolvedLower = resolved;
    return item.cachedResolvedLower;
}

static std::wstring ExtractLowerExeName(const std::wstring& path) {
    if (path.empty()) return L"";
    std::wstring resolved = DockItem::ResolvePath(path);
    if (resolved.empty()) resolved = path;
    size_t slash = resolved.find_last_of(L"\\/");
    std::wstring fname = (slash != std::wstring::npos) ? resolved.substr(slash + 1) : resolved;
    std::transform(fname.begin(), fname.end(), fname.begin(), ::towlower);
    return fname;
}

struct RunningWinScanCtx {
    std::unordered_set<std::wstring> fullPaths;
    std::unordered_set<std::wstring> exeNames;
    std::vector<DWORD> pids;   // 供延后查询完整路径（exe 名匹配不上时才查）
    bool hasExplorerWindow = false;
};

static BOOL CALLBACK EnumRunningWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<RunningWinScanCtx*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;

    LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) return TRUE;

    int cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return TRUE;
    }

    RECT rc = {};
    if (!GetWindowRect(hwnd, &rc) || (rc.right - rc.left) <= 0 || (rc.bottom - rc.top) <= 0) {
        return TRUE;
    }

    wchar_t cls[64] = {};
    GetClassNameW(hwnd, cls, 63);
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        return TRUE;
    }
    if (wcscmp(cls, L"CabinetWClass") == 0 || wcscmp(cls, L"ExploreWClass") == 0) {
        ctx->hasExplorerWindow = true;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return TRUE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hProc) {
        wchar_t procPath[MAX_PATH] = {};
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(hProc, 0, procPath, &size)) {
            std::wstring p = procPath;
            std::transform(p.begin(), p.end(), p.begin(), ::towlower);
            ctx->fullPaths.insert(p);
            size_t slash = p.find_last_of(L"\\/");
            std::wstring exe = (slash != std::wstring::npos) ? p.substr(slash + 1) : p;
            ctx->exeNames.insert(std::move(exe));
        }
        CloseHandle(hProc);
    }
    return TRUE;
}

// 进程快照：只收集 exe 名与 PID（轻量，通常 <1ms）。
// 不依赖"可见窗口"，托盘后台运行、窗口被过滤、启动器拉起的子进程都能覆盖。
static void CollectProcessSnapshot(RunningWinScanCtx& ctx) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring exe = pe.szExeFile;
            if (exe.empty()) continue;
            std::transform(exe.begin(), exe.end(), exe.begin(), ::towlower);
            ctx.exeNames.insert(exe);
            if (pe.th32ProcessID > 4) ctx.pids.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

// 按需查询完整路径（较慢，约 10ms）：只在 exe 名匹配不上、需要目录前缀兜底时调用。
// 用 PID→路径 缓存，稳态下只需为新增 PID 调 OpenProcess，几乎无开销。
static void CollectProcessFullPaths(RunningWinScanCtx& ctx) {
    static std::unordered_map<DWORD, std::wstring> s_pidPathCache;
    std::unordered_set<DWORD> currentPids(ctx.pids.begin(), ctx.pids.end());
    for (auto it = s_pidPathCache.begin(); it != s_pidPathCache.end(); ) {
        if (!currentPids.count(it->first)) it = s_pidPathCache.erase(it);
        else ++it;
    }
    for (DWORD pid : ctx.pids) {
        auto it = s_pidPathCache.find(pid);
        if (it != s_pidPathCache.end()) {
            if (!it->second.empty()) ctx.fullPaths.insert(it->second);
            continue;
        }
        std::wstring path;
        HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (hProc) {
            wchar_t procPath[MAX_PATH] = {};
            DWORD size = MAX_PATH;
            if (QueryFullProcessImageNameW(hProc, 0, procPath, &size)) {
                path = procPath;
                std::transform(path.begin(), path.end(), path.begin(), ::towlower);
            }
            CloseHandle(hProc);
        }
        s_pidPathCache.emplace(pid, path);
        if (!path.empty()) ctx.fullPaths.insert(path);
    }
}

// 判断目录是否足够"专属"，可用于按安装目录前缀匹配启动器拉起的子进程。
// 排除盘符根、Program Files、Windows、用户目录等宽泛目录，避免误点亮。
static bool IsSpecificAppDir(const std::wstring& dirLower) {
    if (dirLower.size() < 3) return false;
    std::vector<std::wstring> comps;
    size_t start = 0;
    while (start <= dirLower.size()) {
        size_t pos = dirLower.find(L'\\', start);
        std::wstring comp = (pos == std::wstring::npos) ? dirLower.substr(start) : dirLower.substr(start, pos - start);
        if (!comp.empty()) comps.push_back(comp);
        if (pos == std::wstring::npos) break;
        start = pos + 1;
    }
    if (comps.size() <= 1) return false; // 盘符根
    if (comps[0].size() != 2 || comps[0][1] != L':') return false; // UNC 等保守跳过
    if (comps.size() == 2) {
        const std::wstring& c = comps[1];
        if (c == L"windows" || c == L"program files" || c == L"program files (x86)" ||
            c == L"programdata" || c == L"users" || c == L"temp") return false;
    }
    if (comps.size() == 3 && comps[1] == L"users") return false; // 用户主目录
    if (comps.size() == 4 && comps[1] == L"users" &&
        (comps[3] == L"desktop" || comps[3] == L"documents" || comps[3] == L"downloads")) return false;
    return true;
}

void DockWindow::UpdateRunningStates() {
    RunningWinScanCtx ctx;
    EnumWindows(EnumRunningWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    CollectProcessSnapshot(ctx); // 轻量：只取 exe 名 + PID

    bool changed = false;
    std::vector<DockItem*> pendingDir;

    // 统计 Dock 中每个 exe 名出现的次数：多个图标解析出同名 exe（如鹰角启动器与
    // 蓝色星原都指向通用 launcher.exe）时，不能靠 exe 名判定运行状态，否则会串状态。
    std::unordered_map<std::wstring, int> exeNameCount;
    for (auto& item : m_items) {
        if (item->action != ItemAction::LaunchApp || item->targetPath.empty()) continue;
        std::wstring resolved = GetLowerResolvedPath(*item);
        size_t slash = resolved.find_last_of(L"\\/");
        std::wstring exe = (slash != std::wstring::npos) ? resolved.substr(slash + 1) : resolved;
        ++exeNameCount[exe];
    }

    // 第一轮（快速）：按完整路径 / 唯一 exe 名 / explorer 窗口直接判定
    for (auto& item : m_items) {
        bool running = false;
        if (item->action == ItemAction::LaunchApp && !item->targetPath.empty()) {
            std::wstring resolved = GetLowerResolvedPath(*item);
            size_t slash = resolved.find_last_of(L"\\/");
            std::wstring exe = (slash != std::wstring::npos) ? resolved.substr(slash + 1) : resolved;

            if (exe == L"explorer.exe") {
                running = ctx.hasExplorerWindow;
            } else if (!resolved.empty() && resolved.length() > 4 && resolved.substr(resolved.length() - 4) == L".exe") {
                bool byFullPath = (ctx.fullPaths.find(resolved) != ctx.fullPaths.end());
                // 仅当该 exe 名在 Dock 中唯一时才允许按名匹配，避免同名 exe 共用运行状态
                bool byUniqueName = (exeNameCount[exe] == 1) &&
                                    (ctx.exeNames.find(exe) != ctx.exeNames.end());
                running = byFullPath || byUniqueName;
                if (!running && slash != std::wstring::npos) {
                    std::wstring dir = resolved.substr(0, slash);
                    if (IsSpecificAppDir(dir)) pendingDir.push_back(item.get());
                }
            }
        }
        if (item->isRunning != running) {
            item->isRunning = running;
            changed = true;
        }
    }

    // 第二轮（仅在需要目录兜底时）：查询完整路径，匹配专属安装目录前缀。
    // 启动器类应用的快捷方式目标（etalien_launcher.exe / 通用 launcher.exe）与
    // 实际运行进程（etalien.exe 等）exe 名不同，但都在同一安装目录下。
    if (!pendingDir.empty()) {
        CollectProcessFullPaths(ctx);
        for (DockItem* it : pendingDir) {
            std::wstring resolved = GetLowerResolvedPath(*it);
            size_t slash = resolved.find_last_of(L"\\/");
            if (slash == std::wstring::npos) continue;
            std::wstring dir = resolved.substr(0, slash);
            std::wstring prefix = dir + L"\\";
            bool running = (ctx.fullPaths.find(resolved) != ctx.fullPaths.end());
            if (!running) {
                for (const auto& p : ctx.fullPaths) {
                    if (p.compare(0, prefix.size(), prefix) == 0) {
                        running = true;
                        break;
                    }
                }
            }
            if (it->isRunning != running) {
                it->isRunning = running;
                changed = true;
            }
        }
    }

    if (changed && m_hwnd) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

// 健壮地把目标窗口切到前台。
// Dock 是 WS_EX_NOACTIVATE 的无焦点工具窗口，Windows 的前台锁定机制会静默拒绝
// 此类进程调用 SetForegroundWindow，导致点击已运行程序"没反应"。
// 通过临时把本线程附加到当前前台窗口所在线程的输入队列来合法取得前台设置权限。
static void BringWindowToFrontRobust(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);

    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != curThread) {
        attached = (AttachThreadInput(curThread, fgThread, TRUE) != FALSE);
    }
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    if (attached) {
        AttachThreadInput(curThread, fgThread, FALSE);
    }
}

struct FindAppWinCtx {
    std::wstring targetFullLower;
    std::wstring targetExeLower;
    bool matchFull = false;
    HWND foundHwnd = nullptr;
};

static BOOL CALLBACK EnumAppWindowProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<FindAppWinCtx*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;
    LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) return TRUE;

    int cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return TRUE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hProc) {
        wchar_t procPath[MAX_PATH] = {};
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(hProc, 0, procPath, &size)) {
            std::wstring p = procPath;
            std::transform(p.begin(), p.end(), p.begin(), ::towlower);
            bool matched = false;
            if (ctx->matchFull) {
                matched = (p == ctx->targetFullLower);
            } else {
                size_t slash = p.find_last_of(L"\\/");
                std::wstring exe = (slash != std::wstring::npos) ? p.substr(slash + 1) : p;
                matched = (exe == ctx->targetExeLower);
            }
            if (matched) {
                ctx->foundHwnd = hwnd;
                CloseHandle(hProc);
                return FALSE;
            }
        }
        CloseHandle(hProc);
    }
    return TRUE;
}

void DockWindow::ActivateOrLaunchApp(const std::wstring& targetPath, bool forceNewInstance) {
    if (targetPath.empty()) return;

    std::wstring resolved = DockItem::ResolvePath(targetPath);
    if (resolved.empty()) resolved = targetPath;

    // 1) 优先激活已运行的实例（shift 强制新开时跳过）
    if (!forceNewInstance) {
        std::wstring lower = resolved;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
        size_t slash = lower.find_last_of(L"\\/");
        std::wstring exe = (slash != std::wstring::npos) ? lower.substr(slash + 1) : lower;

        if (!exe.empty() && exe.length() > 4 && exe.substr(exe.length() - 4) == L".exe" && exe != L"explorer.exe") {
            FindAppWinCtx ctx;
            ctx.targetFullLower = lower;
            ctx.targetExeLower = exe;
            ctx.matchFull = (slash != std::wstring::npos);
            EnumWindows(EnumAppWindowProc, reinterpret_cast<LPARAM>(&ctx));
            if (ctx.foundHwnd) {
                BringWindowToFrontRobust(ctx.foundHwnd);
                return;
            }
        }
    }

    // 2) 未找到已运行窗口则启动。
    // 优先用原始 .lnk（保留工作目录/参数/提权信息）；失败再用解析出的真实 exe；最后尝试提权。
    HINSTANCE hInst = ShellExecuteW(nullptr, L"open", targetPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(hInst) <= 32 && !resolved.empty() && resolved != targetPath) {
        hInst = ShellExecuteW(nullptr, L"open", resolved.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    if (reinterpret_cast<INT_PTR>(hInst) <= 32) {
        // 多数游戏启动器需要管理员权限：尝试 runas 提权启动
        hInst = ShellExecuteW(nullptr, L"runas", targetPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void DockWindow::OnMouseMove(int x, int y) {
    if (m_isContextMenuOpen) {
        return;
    }

    // Internal icon dragging (reorder within dock or drag out to remove)
    if (m_dragItemIndex >= 0 && m_dragItemIndex < static_cast<int>(m_items.size())) {
        int dx = x - m_dragStartPos.x;
        int dy = y - m_dragStartPos.y;
        // 提高拖拽激活阈值到 10px，避免点击时轻微手抖被误判为拖拽（会吞掉启动点击）
        if (!m_isDraggingItem && (dx * dx + dy * dy) > 100) {
            m_isDraggingItem = true;
        }

        if (m_isDraggingItem) {
            m_dragItemCurrentX = static_cast<float>(x);
            m_dragItemCurrentY = static_cast<float>(y);

            // Dragged far above or below the dock onto the desktop
            m_isDragItemOutOfDock = (y < -35 || y > m_barHeight + 50);

            if (!m_isDragItemOutOfDock) {
                // Reorder: swap with left neighbor
                if (m_dragItemIndex > 0 && x < m_items[m_dragItemIndex - 1]->centerX) {
                    std::swap(m_items[m_dragItemIndex], m_items[m_dragItemIndex - 1]);
                    m_dragItemIndex--;
                    UpdateLayout();
                }
                // Reorder: swap with right neighbor
                else if (m_dragItemIndex < static_cast<int>(m_items.size()) - 1 && x > m_items[m_dragItemIndex + 1]->centerX) {
                    std::swap(m_items[m_dragItemIndex], m_items[m_dragItemIndex + 1]);
                    m_dragItemIndex++;
                    UpdateLayout();
                }
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return;
        }
    }

    m_mouseX = x;
    m_mouseY = y;
    m_isMouseInside = true;

    if (!m_isMouseTracking) {
        TRACKMOUSEEVENT tme = {};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = m_hwnd;
        TrackMouseEvent(&tme);
        m_isMouseTracking = true;
    }

    if (!m_isAnimating) {
        SetTimer(m_hwnd, TIMER_ANIM_ID, 16, nullptr);
        m_isAnimating = true;
    }

    // Calculate target sizes for all icons based on distance to mouse X
    m_hoveredIndex = -1;
    for (size_t i = 0; i < m_items.size(); ++i) {
        auto& item = m_items[i];
        float dist = std::abs(static_cast<float>(x) - item->centerX);
        if (dist < m_spread) {
            float factor = std::cos((dist / m_spread) * (PI / 2.0f));
            factor = factor * factor; // Cosine squared smoothing
            item->targetSize = m_baseSize + (m_maxSize - m_baseSize) * factor;
        } else {
            item->targetSize = m_baseSize;
        }

        // Check hover
        if (std::abs(static_cast<float>(x) - item->centerX) < item->currentSize / 2.0f &&
            std::abs(static_cast<float>(y) - item->centerY) < item->currentSize / 2.0f) {
            m_hoveredIndex = static_cast<int>(i);
        }
    }
}

void DockWindow::OnMouseLeave() {
    if (m_isContextMenuOpen) {
        return;
    }

    m_isMouseTracking = false;
    m_isMouseInside = false;
    m_mouseX = -1000;
    m_mouseY = -1000;
    m_hoveredIndex = -1;

    for (auto& item : m_items) {
        item->targetSize = m_baseSize;
    }
}

void DockWindow::AnimateStep() {
    bool hasDelta = false;
    bool sizeChanged = false;
    for (auto& item : m_items) {
        float diff = item->targetSize - item->currentSize;
        if (std::abs(diff) > 0.35f) {
            item->currentSize += diff * 0.35f;
            hasDelta = true;
            sizeChanged = true;
        } else {
            item->currentSize = item->targetSize;
        }
    }

    // 图标从底部向上放大，几何中心随 currentSize 上移；必须每帧同步 centerX/centerY，
    // 否则鼠标命中区域停留在放大前的位置，点放大后的图标上半部分会"没反应/打不开"。
    if (sizeChanged) {
        float cx = m_endPadding;
        float barBottom = m_barHeight - 6.0f;
        float iconBaseline = barBottom - (m_barVisualHeight - m_baseSize) / 2.0f;
        for (size_t i = 0; i < m_items.size(); ++i) {
            if (m_insertIndex >= 0 && static_cast<int>(i) == m_insertIndex && m_insertGap > 0.0f) {
                cx += m_insertGap;
            }
            m_items[i]->centerX = cx + m_items[i]->currentSize / 2.0f;
            m_items[i]->centerY = iconBaseline - m_items[i]->currentSize / 2.0f;
            cx += m_items[i]->currentSize + m_padding;
        }
    }

    // Smoothly animate insertion gap
    float gapDiff = m_targetInsertGap - m_insertGap;
    if (std::abs(gapDiff) > 0.4f) {
        m_insertGap += gapDiff * 0.30f;
        hasDelta = true;
    } else {
        m_insertGap = m_targetInsertGap;
    }

    // Animate active vanishing smoke effects
    for (auto it = m_vanishEffects.begin(); it != m_vanishEffects.end(); ) {
        it->progress += 0.05f; // ~20 frames (~330ms)
        for (auto& p : it->particles) {
            p.x += p.vx;
            p.y += p.vy;
            p.radius += 0.45f;
            p.alpha = (1.0f - it->progress) * 0.85f;
        }
        if (it->progress >= 1.0f) {
            if (it->pBitmap) it->pBitmap->Release();
            it = m_vanishEffects.erase(it);
        } else {
            ++it;
            hasDelta = true;
        }
    }

    // Update layout smoothly
    float totalItemWidth = 0.0f;
    for (const auto& item : m_items) {
        totalItemWidth += item->currentSize;
    }
    float newBarWidth = totalItemWidth + (m_items.size() - 1) * m_padding + m_endPadding * 2.0f + m_insertGap;
    bool widthChanged = std::abs(newBarWidth - m_barWidth) > 0.25f;
    if (widthChanged) {
        m_barWidth = newBarWidth;
        UpdateLayoutPosition();
    }

    if (hasDelta || widthChanged || m_isDraggingItem || !m_vanishEffects.empty()) {
        Render();
    }

    if (!hasDelta && !m_externalDragActive && m_vanishEffects.empty() && !m_isDraggingItem) {
        KillTimer(m_hwnd, TIMER_ANIM_ID);
        m_isAnimating = false;
    }
}

void DockWindow::OnLButtonDown(int x, int y) {
    m_dragItemIndex = -1;
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (std::abs(static_cast<float>(x) - m_items[i]->centerX) < m_items[i]->currentSize / 2.0f &&
            std::abs(static_cast<float>(y) - m_items[i]->centerY) < m_items[i]->currentSize / 2.0f) {
            m_dragItemIndex = static_cast<int>(i);
            m_dragStartPos = { x, y };
            m_isDraggingItem = false;
            m_isDragItemOutOfDock = false;
            SetCapture(m_hwnd);
            break;
        }
    }
}

void DockWindow::OnLButtonUp(int x, int y) {
    if (GetCapture() == m_hwnd) {
        ReleaseCapture();
    }

    // 抬起时再次复核位移：即便过程中被误判为拖拽，只要最终位移很小（视作一次点击），
    // 就按点击处理，避免"点图标没反应/打不开应用"。
    int upDx = x - m_dragStartPos.x;
    int upDy = y - m_dragStartPos.y;
    bool realDrag = (upDx * upDx + upDy * upDy) > 100;

    if (m_isDraggingItem && realDrag && m_dragItemIndex >= 0 && m_dragItemIndex < static_cast<int>(m_items.size())) {
        if (m_isDragItemOutOfDock) {
            // Dragged out onto desktop: remove with smoke poof effect!
            if (m_items[m_dragItemIndex]->action != ItemAction::ToggleLaunchpad) {
                TriggerVanishEffect(m_dragItemIndex);
            }
        } else {
            // Reordering finished! Save new layout order
            SaveConfig();
        }

        m_isDraggingItem = false;
        m_dragItemIndex = -1;
        m_isDragItemOutOfDock = false;
        UpdateLayout();
        return;
    }

    m_isDraggingItem = false;
    m_dragItemIndex = -1;
    m_isDragItemOutOfDock = false;

    for (auto& item : m_items) {
        if (std::abs(static_cast<float>(x) - item->centerX) < item->currentSize / 2.0f &&
            std::abs(static_cast<float>(y) - item->centerY) < item->currentSize / 2.0f) {
            
            if (item->action == ItemAction::LaunchApp) {
                bool shiftHeld = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                ActivateOrLaunchApp(item->targetPath, shiftHeld);
                // 点击后立刻触发一次运行状态检测，让指示点尽快出现
                m_lastRunningCheckMs = 0;
            } else if (item->action == ItemAction::ToggleLaunchpad) {
                if (m_onToggleLaunchpad) {
                    m_onToggleLaunchpad();
                }
            } else if (item->action == ItemAction::OpenSettings) {
                if (m_onOpenSettings) {
                    m_onOpenSettings();
                } else {
                    MessageBoxW(m_hwnd, L"设置面板模块就绪！", L"设置", MB_OK | MB_ICONINFORMATION);
                }
            } else if (item->action == ItemAction::RecycleBin) {
                ShellExecuteW(nullptr, L"open", L"shell:RecycleBinFolder", nullptr, nullptr, SW_SHOWNORMAL);
            } else if (item->action == ItemAction::Power) {
                PerformShutdown();
            }
            break;
        }
    }
}

void DockWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;

    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    // 1. Draw rounded dock bar background (clean, no outer border)
    float barBottom = m_barHeight - 6.0f;
    float barTop = barBottom - m_barVisualHeight;

    // 两端 50% 圆角：半径取底座高度的一半，左右两端成为完整半圆（胶囊形）。
    const float capsuleRadius = (barBottom - barTop) * 0.5f;
    D2D1_ROUNDED_RECT roundedBar = D2D1::RoundedRect(
        D2D1::RectF(0.0f, barTop, m_barWidth, barBottom),
        capsuleRadius,
        capsuleRadius
    );

    rt->FillRoundedRectangle(roundedBar, m_pBrushBg);
    // 叠加磨砂颗粒（仅底座圆角条内部），形成毛玻璃磨砂质感。
    // 液态玻璃主题不填充任何底色（alpha = 0），此时也不叠加颗粒，保持完全无底色。
    if (m_pBrushNoise && m_themeBgColor.a > 0.01f) {
        rt->FillRoundedRectangle(roundedBar, m_pBrushNoise);
    }
    rt->DrawRoundedRectangle(roundedBar, m_pBrushBorder, 1.2f);

    float iconBaseline = barBottom - (m_barVisualHeight - m_baseSize) / 2.0f;

    // Draw Insertion Placeholder Slot if drag is active over dock
    if (m_insertGap > 10.0f && m_insertIndex >= 0 && !m_items.empty()) {
        float gapCenterX = 0.0f;
        if (m_insertIndex == 0) {
            gapCenterX = m_endPadding + m_insertGap / 2.0f;
        } else if (m_insertIndex >= static_cast<int>(m_items.size())) {
            gapCenterX = m_items.back()->centerX + m_items.back()->currentSize / 2.0f + m_padding + m_insertGap / 2.0f;
        } else {
            gapCenterX = m_items[m_insertIndex - 1]->centerX + m_items[m_insertIndex - 1]->currentSize / 2.0f + m_padding + m_insertGap / 2.0f;
        }

        float slotHalf = (std::min)(m_insertGap * 0.45f, m_baseSize * 0.48f);
        D2D1_ROUNDED_RECT slotRect = D2D1::RoundedRect(
            D2D1::RectF(gapCenterX - slotHalf, iconBaseline - m_baseSize, gapCenterX + slotHalf, iconBaseline),
            14.0f, 14.0f
        );

        if (m_pBrushInsertSlot) rt->FillRoundedRectangle(slotRect, m_pBrushInsertSlot);
        if (m_pBrushBorder) rt->DrawRoundedRectangle(slotRect, m_pBrushBorder, 1.5f);
    }

    // 2. Draw Icons
    for (size_t idx = 0; idx < m_items.size(); ++idx) {
        const auto& item = m_items[idx];

        // If this item is actively being dragged internally, draw placeholder at its slot
        if (m_isDraggingItem && static_cast<int>(idx) == m_dragItemIndex) {
            float size = item->currentSize;
            float left = item->centerX - size / 2.0f;
            float bottom = iconBaseline;
            float top = bottom - size;
            D2D1_ROUNDED_RECT ghostSlot = D2D1::RoundedRect(D2D1::RectF(left, top, left + size, bottom), 14.0f, 14.0f);
            if (m_pBrushInsertSlot) rt->FillRoundedRectangle(ghostSlot, m_pBrushInsertSlot);
            continue;
        }

        float size = item->currentSize;
        float left = item->centerX - size / 2.0f;
        float bottom = iconBaseline;
        float top = bottom - size;

        D2D1_RECT_F iconRect = D2D1::RectF(left, top, left + size, bottom);

        if (item->action == ItemAction::ToggleLaunchpad) {
            DrawLaunchpadIcon(rt, iconRect);
        } else if (item->action == ItemAction::OpenSettings) {
            DrawSettingsIcon(rt, iconRect);
        } else if (item->action == ItemAction::Power) {
            DrawPowerIcon(rt, iconRect);
        } else if (item->pBitmap) {
            rt->DrawBitmap(
                item->pBitmap,
                iconRect,
                1.0f,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
            );
        } else {
            D2D1_ROUNDED_RECT fallbackRect = D2D1::RoundedRect(iconRect, 14.0f, 14.0f);
            rt->FillRoundedRectangle(fallbackRect, m_pBrushBorder);
        }

        // Draw running dot if active
        if (m_showDot && item->isRunning) {
            D2D1_ELLIPSE dot = D2D1::Ellipse(
                D2D1::Point2F(item->centerX, barBottom - 5.0f),
                2.8f,
                2.8f
            );
            rt->FillEllipse(dot, m_pBrushDot);
        }
    }

    // Draw internally dragged floating item
    if (m_isDraggingItem && m_dragItemIndex >= 0 && m_dragItemIndex < static_cast<int>(m_items.size())) {
        const auto& dragItem = m_items[m_dragItemIndex];
        float floatSize = m_baseSize * (m_isDragItemOutOfDock ? 0.85f : 1.15f);
        float floatAlpha = m_isDragItemOutOfDock ? 0.60f : 0.95f;
        D2D1_RECT_F floatRect = D2D1::RectF(
            m_dragItemCurrentX - floatSize / 2.0f,
            m_dragItemCurrentY - floatSize / 2.0f,
            m_dragItemCurrentX + floatSize / 2.0f,
            m_dragItemCurrentY + floatSize / 2.0f
        );

        if (dragItem->action == ItemAction::ToggleLaunchpad) {
            DrawLaunchpadIcon(rt, floatRect);
        } else if (dragItem->action == ItemAction::OpenSettings) {
            DrawSettingsIcon(rt, floatRect);
        } else if (dragItem->action == ItemAction::Power) {
            DrawPowerIcon(rt, floatRect);
        } else if (dragItem->pBitmap) {
            rt->DrawBitmap(dragItem->pBitmap, floatRect, floatAlpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
    }

    // Draw active vanishing smoke effects
    for (const auto& effect : m_vanishEffects) {
        if (effect.pBitmap && effect.progress < 0.60f) {
            float fadeAlpha = (1.0f - effect.progress / 0.60f);
            float scale = (1.0f - effect.progress * 0.75f);
            float sz = m_baseSize * scale;
            rt->DrawBitmap(
                effect.pBitmap,
                D2D1::RectF(effect.centerX - sz / 2.0f, effect.centerY - sz / 2.0f, effect.centerX + sz / 2.0f, effect.centerY + sz / 2.0f),
                fadeAlpha,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
            );
        }

        if (m_pBrushSmoke) {
            for (const auto& p : effect.particles) {
                if (p.alpha > 0.03f) {
                    m_pBrushSmoke->SetColor(D2D1::ColorF(0.96f, 0.97f, 1.0f, p.alpha));
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(p.x, p.y), p.radius, p.radius), m_pBrushSmoke);
                    m_pBrushSmoke->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, p.alpha * 0.35f));
                    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(p.x, p.y), p.radius, p.radius), m_pBrushSmoke, 1.2f);
                }
            }
        }
    }

    // 3. Draw tooltip pill for hovered item
    if (m_showTooltip && !m_isContextMenuOpen && m_hoveredIndex >= 0 && m_hoveredIndex < static_cast<int>(m_items.size())) {
        const auto& item = m_items[m_hoveredIndex];
        float tipWidth = 88.0f;
        float tipHeight = 26.0f;
        float tipX = item->centerX - tipWidth / 2.0f;
        float iconTop = iconBaseline - item->currentSize;
        float tipY = iconTop - tipHeight - 8.0f;

        if (tipY < 4.0f) tipY = 4.0f;

        D2D1_ROUNDED_RECT tipRect = D2D1::RoundedRect(
            D2D1::RectF(tipX, tipY, tipX + tipWidth, tipY + tipHeight),
            8.0f,
            8.0f
        );

        rt->FillRoundedRectangle(tipRect, m_pBrushBg);
        rt->DrawRoundedRectangle(tipRect, m_pBrushBorder, 1.0f);

        if (m_pTextFormatTooltip) {
            rt->DrawTextW(
                item->name.c_str(),
                static_cast<UINT32>(item->name.length()),
                m_pTextFormatTooltip,
                D2D1::RectF(tipX, tipY, tipX + tipWidth, tipY + tipHeight),
                m_pBrushText
            );
        }
    }

    m_d2d.EndDraw();
}

LRESULT CALLBACK DockWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DockWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<DockWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<DockWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DockWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_NCHITTEST: {
        short screenX = static_cast<short>(LOWORD(lParam));
        short screenY = static_cast<short>(HIWORD(lParam));
        POINT pt = { screenX, screenY };
        ScreenToClient(m_hwnd, &pt);

        // When mostly hidden (retreating or hidden):
        // Only the top 4px trigger strip captures mouse. The rest of the window is transparent to clicks!
        if (m_hideProgress > 0.85f) {
            if (pt.y >= 0 && pt.y <= 4) {
                return HTCLIENT;
            }
            return HTTRANSPARENT;
        }

        // When visible: only the visual dock bar and magnified icons capture mouse
        float barBottom = m_barHeight - 6.0f;
        float barTop = barBottom - m_barVisualHeight;
        float iconTop = barTop - (m_maxSize - m_baseSize) - 10.0f;

        if (pt.y >= iconTop && pt.y <= m_barHeight && pt.x >= 0 && pt.x <= static_cast<int>(m_barWidth)) {
            return HTCLIENT;
        }
        return HTTRANSPARENT;
    }

    case WM_MOUSEMOVE:
        OnMouseMove(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_MOUSELEAVE:
        OnMouseLeave();
        return 0;

    case WM_LBUTTONDOWN:
        OnLButtonDown(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_LBUTTONUP:
        OnLButtonUp(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_RBUTTONUP:
        OnRButtonUp(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_DROPFILES:
        OnDropFiles(reinterpret_cast<HDROP>(wParam));
        return 0;

    case WM_TIMER:
        if (wParam == TIMER_ANIM_ID) {
            AnimateStep();
        } else if (wParam == TIMER_SLIDE_ID) {
            AnimateSlide();
        } else if (wParam == TIMER_POLL_ID) {
            // 运行指示点检测独立于"自动隐藏"开关：无论是否开启自动隐藏都要更新。
            // 前台窗口变化（打开/切换/关闭应用）时立即刷新，否则每 120ms 轻量轮询一次，
            // 让指示点出现/消失都接近即时。
            if (m_showDot) {
                ULONGLONG now = GetTickCount64();
                HWND fg = GetForegroundWindow();
                bool fgChanged = (fg != m_lastDotForegroundHwnd);
                if (fgChanged || now - m_lastRunningCheckMs >= 120) {
                    m_lastDotForegroundHwnd = fg;
                    m_lastRunningCheckMs = now;
                    UpdateRunningStates();
                }
            }
            UpdateAutoHide();
        }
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
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

} // namespace Dock
