#include "DrawerWindow.h"
#include "AppScanner.h"
#include "../core/Backdrop.h"
#include "../settings/AppSettings.h"
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <algorithm>
#include <cwctype>
#include <cmath>
#include <thread>

namespace Drawer {

constexpr UINT_PTR TIMER_CARET_ID = 3001;
constexpr UINT_PTR TIMER_LONG_PRESS_ID = 3002;
constexpr UINT_PTR TIMER_LAUNCH_ANIM_ID = 3003;
constexpr UINT_PTR TIMER_DELETE_ANIM_ID = 3004;
constexpr UINT_PTR TIMER_TOAST_ID = 3005;
constexpr UINT WM_APP_SCAN_DONE = WM_APP + 41;
// Drag-to-trash drop zone metrics (shown at bottom center while dragging an icon)
constexpr float TRASH_ZONE_W = 248.0f;
constexpr float TRASH_ZONE_W_HOVER = 276.0f;
constexpr float TRASH_ZONE_H = 56.0f;
constexpr float TRASH_ZONE_BOTTOM_PAD = 18.0f;
constexpr float TRASH_ZONE_HIT_PAD = 12.0f;

DrawerWindow::DrawerWindow()
    : m_hwnd(nullptr)
    , m_dragIndex(-1)
    , m_dragStart{ 0, 0 }
    , m_dragCurrent{ 0, 0 }
    , m_isDragging(false)
    , m_winWidth(780.0f)
    , m_winHeight(580.0f)
    , m_columns(5)
    , m_cellWidth(144.0f)
    , m_cellHeight(104.0f)
    , m_gridPaddingX(30.0f)
    , m_iconSize(48.0f)
    , m_autoCloseOnBlur(true)
    , m_autoFocusSearch(true)
    , m_cornerRadius(22.0f)
    , m_caretVisible(true)
    , m_selectedIndex(0)
    , m_hoveredIndex(-1)
    , m_scrollOffset(0.0f)
    , m_listTop(72.0f)
    , m_listBottom(564.0f)
    , m_pBrushBg(nullptr)
    , m_pBrushBorder(nullptr)
    , m_pBrushSearchBg(nullptr)
    , m_pBrushSearchBorder(nullptr)
    , m_pBrushSearchText(nullptr)
    , m_pBrushPlaceholder(nullptr)
    , m_pBrushCaret(nullptr)
    , m_pBrushHover(nullptr)
    , m_pBrushSelected(nullptr)
    , m_pBrushItemText(nullptr)
    , m_pBrushScrollThumb(nullptr)
    , m_pBrushAddBtn(nullptr)
    , m_pBrushAddBtnHover(nullptr)
    , m_pSearchFormat(nullptr)
    , m_pItemFormat(nullptr)
    , m_pEmptyFormat(nullptr)
    , m_pAddBtnFormat(nullptr)
    , m_btnAddRect{ 0.0f, 0.0f, 0.0f, 0.0f }
    , m_isAddBtnHovered(false)
    , m_isHoveringTrash(false)
    , m_pBrushDeleteBadge(nullptr)
    , m_pBrushDeleteBadgeHover(nullptr)
    , m_pBrushWhite(nullptr) {
}

DrawerWindow::~DrawerWindow() {
    if (m_hwnd) {
        KillTimer(m_hwnd, TIMER_CARET_ID);
        KillTimer(m_hwnd, TIMER_LONG_PRESS_ID);
        KillTimer(m_hwnd, TIMER_LAUNCH_ANIM_ID);
    }

    if (m_pBrushWhite) m_pBrushWhite->Release();
    if (m_pBrushDeleteBadgeHover) m_pBrushDeleteBadgeHover->Release();
    if (m_pBrushDeleteBadge) m_pBrushDeleteBadge->Release();

    if (m_pAddBtnFormat) m_pAddBtnFormat->Release();
    if (m_pEmptyFormat) m_pEmptyFormat->Release();
    if (m_pItemFormat) m_pItemFormat->Release();
    if (m_pSearchFormat) m_pSearchFormat->Release();

    if (m_pBrushAddBtnHover) m_pBrushAddBtnHover->Release();
    if (m_pBrushAddBtn) m_pBrushAddBtn->Release();
    if (m_pBrushScrollThumb) m_pBrushScrollThumb->Release();
    if (m_pBrushItemText) m_pBrushItemText->Release();
    if (m_pBrushSelected) m_pBrushSelected->Release();
    if (m_pBrushHover) m_pBrushHover->Release();
    if (m_pBrushCaret) m_pBrushCaret->Release();
    if (m_pBrushPlaceholder) m_pBrushPlaceholder->Release();
    if (m_pBrushSearchText) m_pBrushSearchText->Release();
    if (m_pBrushSearchBorder) m_pBrushSearchBorder->Release();
    if (m_pBrushSearchBg) m_pBrushSearchBg->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

bool DrawerWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MinimalMacDrawerWindow";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DrawerWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int maxAvailW = (workArea.right - workArea.left > 100) ? (workArea.right - workArea.left - 40) : screenWidth;
    int maxAvailH = (workArea.bottom - workArea.top > 100) ? (workArea.bottom - workArea.top - 40) : screenHeight;

    // Make width and height ~68% of screen, clamped cleanly for high-DPI / small laptop screens
    m_winWidth = (std::min)(static_cast<float>(maxAvailW), (std::max)(840.0f, std::round(screenWidth * 0.68f)));
    m_winHeight = (std::min)(static_cast<float>(maxAvailH), (std::max)(560.0f, std::round(screenHeight * 0.68f)));

    m_columns = 7;
    m_gridPaddingX = 48.0f;
    m_cellWidth = (m_winWidth - m_gridPaddingX * 2.0f) / m_columns;
    m_cellHeight = 126.0f;
    m_iconSize = 58.0f;

    m_listTop = 98.0f;
    m_listBottom = m_winHeight - 24.0f;

    // Dead center on primary screen
    int winX = (screenWidth - static_cast<int>(m_winWidth)) / 2;
    int winY = (screenHeight - static_cast<int>(m_winHeight)) / 2;

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        CLASS_NAME,
        L"MacLaunchpadDrawer",
        WS_POPUP,
        winX,
        winY,
        static_cast<int>(m_winWidth),
        static_cast<int>(m_winHeight),
        nullptr,
        nullptr,
        GetModuleHandle(nullptr),
        this
    );

    if (!m_hwnd) return false;

    Core::RemoveWindowBorder(m_hwnd);
    DragAcceptFiles(m_hwnd, TRUE);

    if (!m_d2d.Initialize(m_hwnd)) return false;

    // 启用圆角裁剪的 DWM 毛玻璃（真实高斯模糊），圆角外不溢出。
    // 必须放在 Direct2D 渲染目标创建之后，否则会被初始化过程重置。
    Core::EnableRoundedBlurBehind(m_hwnd, 0, 0,
        static_cast<int>(std::lround(m_winWidth)),
        static_cast<int>(std::lround(m_winHeight)),
        static_cast<int>(std::lround(m_cornerRadius)));

    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        rt->CreateSolidColorBrush(D2D1::ColorF(0.09f, 0.10f, 0.14f, 0.94f), &m_pBrushBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &m_pBrushBorder);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f), &m_pBrushSearchBg);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f), &m_pBrushSearchBorder);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.96f), &m_pBrushSearchText);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.65f, 0.68f, 0.75f, 0.65f), &m_pBrushPlaceholder);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.35f, 0.65f, 1.0f, 0.95f), &m_pBrushCaret);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.07f), &m_pBrushHover);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.25f, 0.55f, 0.95f, 0.28f), &m_pBrushSelected);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.96f, 0.98f, 0.95f), &m_pBrushItemText);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.28f), &m_pBrushScrollThumb);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.09f), &m_pBrushAddBtn);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.04f, 0.52f, 1.0f, 0.90f), &m_pBrushAddBtnHover);
        rt->CreateSolidColorBrush(D2D1::ColorF(0.85f, 0.22f, 0.22f, 0.88f), &m_pBrushDeleteBadge);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.25f, 0.25f, 1.0f), &m_pBrushDeleteBadgeHover);
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_pBrushWhite);
    }

    auto dwrite = m_d2d.GetDWriteFactory();
    if (dwrite) {
        dwrite->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            13.5f,
            L"zh-CN",
            &m_pSearchFormat
        );
        if (m_pSearchFormat) {
            m_pSearchFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            12.0f,
            L"zh-CN",
            &m_pItemFormat
        );
        if (m_pItemFormat) {
            m_pItemFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pItemFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        }

        dwrite->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            14.0f,
            L"zh-CN",
            &m_pEmptyFormat
        );
        if (m_pEmptyFormat) {
            m_pEmptyFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pEmptyFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        dwrite->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            12.5f,
            L"zh-CN",
            &m_pAddBtnFormat
        );
        if (m_pAddBtnFormat) {
            m_pAddBtnFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pAddBtnFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    ReloadApps();
    return true;
}

static wchar_t GetGbkInitial(unsigned short gbkCode) {
    if (gbkCode < 0xB0A1 || gbkCode > 0xD7F9) return 0;
    static const unsigned short boundaries[] = {
        0xB0A1, 0xB0C5, 0xB2C1, 0xB4EE, 0xB6EA, 0xB7A2, 0xB8C1, 0xB9FE,
        0xBBF7, 0xBFA6, 0xC0AC, 0xC2E8, 0xC4C3, 0xC5B6, 0xC5BE, 0xC6DA,
        0xC8BB, 0xC8F6, 0xCBFA, 0xCDDA, 0xCEF4, 0xD1B9, 0xD4D1
    };
    static const wchar_t letters[] = L"abcdefghjklmnopqrstwxyz";
    for (int i = 22; i >= 0; --i) {
        if (gbkCode >= boundaries[i]) return letters[i];
    }
    return 0;
}

static std::wstring BuildPinyinInitials(const std::wstring& text) {
    std::wstring initials;
    for (wchar_t ch : text) {
        if (ch >= L'A' && ch <= L'Z') {
            initials += static_cast<wchar_t>(ch + 32);
        } else if ((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9')) {
            initials += ch;
        } else if (ch >= 0x4E00 && ch <= 0x9FFF) {
            char mb[4] = {};
            int len = WideCharToMultiByte(936, 0, &ch, 1, mb, 4, nullptr, nullptr);
            if (len == 2) {
                unsigned short code = (static_cast<unsigned char>(mb[0]) << 8) | static_cast<unsigned char>(mb[1]);
                wchar_t py = GetGbkInitial(code);
                if (py) initials += py;
            }
        }
    }
    return initials;
}

void DrawerWindow::ReloadApps() {
    // Synchronous rescan (startup, settings "rescan", undo). Reuses decoded icons.
    ++m_scanGeneration; // invalidate any in-flight background scan
    ReloadAppsInternal(AppScanner::ScanDesktopApps(), false);
}

void DrawerWindow::BeginAsyncScan() {
    if (m_scanInFlight || !m_hwnd) return;
    m_scanInFlight = true;
    const int generation = ++m_scanGeneration;
    HWND hwnd = m_hwnd;
    std::thread([hwnd, generation]() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        auto* scanned = new std::vector<std::unique_ptr<AppItem>>(AppScanner::ScanDesktopApps());
        if (SUCCEEDED(hr)) CoUninitialize();
        if (!PostMessageW(hwnd, WM_APP_SCAN_DONE, static_cast<WPARAM>(generation), reinterpret_cast<LPARAM>(scanned))) {
            delete scanned;
        }
    }).detach();
}

void DrawerWindow::ReloadAppsInternal(std::vector<std::unique_ptr<AppItem>> scanned, bool resetScroll) {
    // Keep the previous list around so already-decoded icons can be reused.
    std::vector<std::unique_ptr<AppItem>> previousApps = std::move(m_allApps);
    m_allApps = std::move(scanned);

    // Merge custom added applications from configuration
    auto& cfg = Settings::SettingsManager::Instance().Config();
    for (const auto& custom : cfg.customApps) {
        bool alreadyExists = false;
        for (const auto& app : m_allApps) {
            if (app->targetPath == custom.second || app->name == custom.first) {
                alreadyExists = true;
                break;
            }
        }
        if (!alreadyExists && !custom.second.empty()) {
            auto item = std::make_unique<AppItem>();
            item->name = custom.first;
            item->targetPath = custom.second;
            item->iconPath = custom.second;
            item->searchKey = custom.first;
            std::transform(item->searchKey.begin(), item->searchKey.end(), item->searchKey.begin(), ::towlower);
            item->pinyinKey = BuildPinyinInitials(custom.first);
            if (m_d2d.GetWICFactory() && m_d2d.GetRenderTarget()) {
                item->EnsureIcon(m_d2d.GetWICFactory(), m_d2d.GetRenderTarget());
            }
            m_allApps.push_back(std::move(item));
        }
    }

    // Filter out permanently deleted / hidden apps so they never appear again
    auto hit = std::remove_if(m_allApps.begin(), m_allApps.end(), [&](const std::unique_ptr<AppItem>& app) {
        return cfg.IsAppHidden(app->name, app->targetPath);
    });
    if (hit != m_allApps.end()) {
        m_allApps.erase(hit, m_allApps.end());
    }

    for (const auto& app : m_allApps) {
        if (app->pinyinKey.empty()) {
            app->pinyinKey = BuildPinyinInitials(app->name);
        }
    }

    // Reuse decoded icon bitmaps for apps that did not change, so the frequent
    // rescan on launchpad open repaints existing icons instantly with no flicker.
    for (auto& app : m_allApps) {
        if (app->pBitmap != nullptr) continue;
        for (auto& old : previousApps) {
            if (!old || old->pBitmap == nullptr) continue;
            if (old->targetPath == app->targetPath &&
                old->iconPath == app->iconPath &&
                old->customIconFile == app->customIconFile &&
                old->isShellApp == app->isShellApp) {
                app->pBitmap = old->pBitmap;
                old->pBitmap = nullptr;
                app->hIcon = old->hIcon;
                old->hIcon = nullptr;
                break;
            }
        }
    }
    previousApps.clear();

    // Case-insensitive sort on the same key used by the scanner (a->name would
    // put lowercase entries after uppercase ones).
    std::sort(m_allApps.begin(), m_allApps.end(), [](const std::unique_ptr<AppItem>& a, const std::unique_ptr<AppItem>& b) {
        return a->searchKey < b->searchKey;
    });

    m_hasLoadedApps = true;
    m_hoveredIndex = -1;
    m_isHoveringTrash = false;
    FilterApps(resetScroll);
}

void DrawerWindow::ShowToastForDeleted() {
    if (m_toastName.empty() && m_toastPath.empty()) return;
    m_toastVisible = true;
    SetTimer(m_hwnd, TIMER_TOAST_ID, 4500, nullptr);
}

void DrawerWindow::UndoLastDelete() {
    if (!m_toastVisible) return;
    auto& cfg = Settings::SettingsManager::Instance().Config();
    cfg.UnhideApp(m_toastName, m_toastPath);
    wchar_t exePathBuf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePathBuf, MAX_PATH);
    std::wstring exeDir = exePathBuf;
    size_t slash = exeDir.find_last_of(L"\\/");
    std::wstring configPath = (slash != std::wstring::npos) ? (exeDir.substr(0, slash) + L"\\config.json") : L"config.json";
    cfg.SaveToFile(configPath);

    KillTimer(m_hwnd, TIMER_TOAST_ID);
    m_toastVisible = false;
    m_toastName.clear();
    m_toastPath.clear();
    ReloadApps();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

bool DrawerWindow::AddCustomApp(const std::wstring& filePath, const std::wstring& customName) {
    if (filePath.empty()) return false;

    DWORD attr = GetFileAttributesW(filePath.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return false;
    }

    std::wstring appName = customName;
    std::wstring iconPath = filePath;

    std::wstring lowerPath = filePath;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    if (lowerPath.length() > 4 && lowerPath.substr(lowerPath.length() - 4) == L".lnk") {
        IShellLinkW* psl = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl))) {
            IPersistFile* ppf = nullptr;
            if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, (void**)&ppf))) {
                if (SUCCEEDED(ppf->Load(filePath.c_str(), STGM_READ))) {
                    wchar_t szTarget[MAX_PATH] = {};
                    WIN32_FIND_DATAW wfd = {};
                    if (SUCCEEDED(psl->GetPath(szTarget, MAX_PATH, &wfd, SLGP_UNCPRIORITY)) && wcslen(szTarget) > 0) {
                        iconPath = szTarget;
                    }
                }
                ppf->Release();
            }
            psl->Release();
        }
    }

    if (appName.empty()) {
        size_t lastSlash = filePath.find_last_of(L"\\/");
        std::wstring fileName = (lastSlash != std::wstring::npos) ? filePath.substr(lastSlash + 1) : filePath;
        size_t lastDot = fileName.find_last_of(L'.');
        appName = (lastDot != std::wstring::npos) ? fileName.substr(0, lastDot) : fileName;
        std::wstring lowerApp = appName;
        std::transform(lowerApp.begin(), lowerApp.end(), lowerApp.begin(), ::towlower);
        if (lowerApp.length() > 4 && lowerApp.substr(lowerApp.length() - 4) == L".exe") {
            appName = appName.substr(0, appName.length() - 4);
        }
    }

    // Check duplicate
    for (const auto& app : m_allApps) {
        if (app->targetPath == filePath || app->name == appName) {
            return false;
        }
    }

    auto item = std::make_unique<AppItem>();
    item->name = appName;
    item->targetPath = filePath;
    item->iconPath = iconPath;
    item->searchKey = appName;
    std::transform(item->searchKey.begin(), item->searchKey.end(), item->searchKey.begin(), ::towlower);
    item->pinyinKey = BuildPinyinInitials(appName);
    if (m_d2d.GetWICFactory() && m_d2d.GetRenderTarget()) {
        item->EnsureIcon(m_d2d.GetWICFactory(), m_d2d.GetRenderTarget());
    }

    m_allApps.push_back(std::move(item));
    for (const auto& app : m_allApps) {
        if (app->pinyinKey.empty()) {
            app->pinyinKey = BuildPinyinInitials(app->name);
        }
    }

    std::sort(m_allApps.begin(), m_allApps.end(), [](const std::unique_ptr<AppItem>& a, const std::unique_ptr<AppItem>& b) {
        return a->name < b->name;
    });

    m_hasLoadedApps = true;
    FilterApps();

    // Persist to configuration
    auto& cfg = Settings::SettingsManager::Instance().Config();
    bool existsInConfig = false;
    for (const auto& p : cfg.customApps) {
        if (p.second == filePath) {
            existsInConfig = true;
            break;
        }
    }
    if (!existsInConfig) {
        cfg.customApps.push_back({ appName, filePath });
        wchar_t exePathBuf[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePathBuf, MAX_PATH);
        std::wstring exeDir = exePathBuf;
        size_t slash = exeDir.find_last_of(L"\\/");
        std::wstring configPath = (slash != std::wstring::npos) ? (exeDir.substr(0, slash) + L"\\config.json") : L"config.json";
        cfg.SaveToFile(configPath);
    }

    InvalidateRect(m_hwnd, nullptr, FALSE);
    return true;
}

void DrawerWindow::AddCustomAppsFromDialog() {
    wchar_t fileBuf[32768] = {};
    OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = L"应用程序与快捷方式 (*.exe;*.lnk)\0*.exe;*.lnk\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = sizeof(fileBuf) / sizeof(wchar_t);
    ofn.lpstrTitle = L"从文件资源管理器选择要添加到启动台的应用 (.exe / .lnk)";
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_NODEREFERENCELINKS;

    if (GetOpenFileNameW(&ofn)) {
        const wchar_t* p = fileBuf;
        std::wstring dirOrFile = p;
        p += dirOrFile.length() + 1;

        if (*p == L'\0') {
            AddCustomApp(dirOrFile);
        } else {
            std::wstring dir = dirOrFile;
            if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
            while (*p != L'\0') {
                std::wstring fileName = p;
                AddCustomApp(dir + fileName);
                p += fileName.length() + 1;
            }
        }
    }
}

void DrawerWindow::RemoveCustomApp(const std::wstring& targetPath) {
    auto& cfg = Settings::SettingsManager::Instance().Config();
    auto it = std::remove_if(cfg.customApps.begin(), cfg.customApps.end(), [&](const std::pair<std::wstring, std::wstring>& p) {
        return p.second == targetPath;
    });
    if (it != cfg.customApps.end()) {
        cfg.customApps.erase(it, cfg.customApps.end());
        wchar_t exePathBuf[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePathBuf, MAX_PATH);
        std::wstring exeDir = exePathBuf;
        size_t slash = exeDir.find_last_of(L"\\/");
        std::wstring configPath = (slash != std::wstring::npos) ? (exeDir.substr(0, slash) + L"\\config.json") : L"config.json";
        cfg.SaveToFile(configPath);
    }

    auto ait = std::remove_if(m_allApps.begin(), m_allApps.end(), [&](const std::unique_ptr<AppItem>& app) {
        return app->targetPath == targetPath;
    });
    if (ait != m_allApps.end()) {
        m_allApps.erase(ait, m_allApps.end());
    }

    FilterApps();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

D2D1_RECT_F DrawerWindow::GetTrashZoneRect() const {
    float w = m_isHoveringTrash ? TRASH_ZONE_W_HOVER : TRASH_ZONE_W;
    float left = (m_winWidth - w) * 0.5f;
    float top = m_winHeight - TRASH_ZONE_H - TRASH_ZONE_BOTTOM_PAD;
    return D2D1::RectF(left, top, left + w, top + TRASH_ZONE_H);
}

bool DrawerWindow::IsOverTrashZone(int x, int y) const {
    if (!m_isDragging) return false;
    D2D1_RECT_F r = GetTrashZoneRect();
    return x >= r.left - TRASH_ZONE_HIT_PAD && x <= r.right + TRASH_ZONE_HIT_PAD &&
           y >= r.top - TRASH_ZONE_HIT_PAD && y <= r.bottom + TRASH_ZONE_HIT_PAD;
}

void DrawerWindow::BeginDelete(int idx, bool skipConfirm) {
    if (idx < 0 || idx >= static_cast<int>(m_filteredApps.size())) return;
    auto* app = m_filteredApps[idx];
    if (!skipConfirm) {
        std::wstring confirmMsg = L"确定要从启动台中删除应用【" + app->name + L"】吗？\n\n删除后该图标将永久屏蔽且不再在此显示（您可随时在设置中一键恢复）。";
        if (MessageBoxW(m_hwnd, confirmMsg.c_str(), L"从启动台删除应用图标", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
    }

    // Play a shrink-and-fade animation on this icon, then actually remove it.
    m_deletingName = app->name;
    m_deletingPath = app->targetPath;
    m_deletingIndex = idx;
    m_deleteAnimProgress = 0.0f;
    m_hoveredIndex = -1;
    m_pressedIndex = -1;
    m_isHoveringTrash = false;
    SetTimer(m_hwnd, TIMER_DELETE_ANIM_ID, 16, nullptr);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DrawerWindow::DeleteApp(const std::wstring& name, const std::wstring& targetPath) {
    auto& cfg = Settings::SettingsManager::Instance().Config();
    cfg.HideApp(name, targetPath);

    // Also remove from customApps if present
    auto it = std::remove_if(cfg.customApps.begin(), cfg.customApps.end(), [&](const std::pair<std::wstring, std::wstring>& p) {
        return p.second == targetPath || p.first == name;
    });
    if (it != cfg.customApps.end()) {
        cfg.customApps.erase(it, cfg.customApps.end());
    }

    // Persist to config.json
    wchar_t exePathBuf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePathBuf, MAX_PATH);
    std::wstring exeDir = exePathBuf;
    size_t slash = exeDir.find_last_of(L"\\/");
    std::wstring configPath = (slash != std::wstring::npos) ? (exeDir.substr(0, slash) + L"\\config.json") : L"config.json";
    cfg.SaveToFile(configPath);

    // Remove from m_allApps
    auto ait = std::remove_if(m_allApps.begin(), m_allApps.end(), [&](const std::unique_ptr<AppItem>& app) {
        return app->targetPath == targetPath || app->name == name;
    });
    if (ait != m_allApps.end()) {
        m_allApps.erase(ait, m_allApps.end());
    }

    m_hoveredIndex = -1;
    m_isHoveringTrash = false;

    FilterApps();
    InvalidateRect(m_hwnd, nullptr, FALSE);
    ShowToastForDeleted();
}

void DrawerWindow::OnDropFiles(HDROP hDrop) {
    if (!hDrop) return;
    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < count; ++i) {
        wchar_t szFile[MAX_PATH] = {};
        if (DragQueryFileW(hDrop, i, szFile, MAX_PATH) > 0) {
            AddCustomApp(szFile);
        }
    }
    DragFinish(hDrop);
}

void DrawerWindow::OnRButtonUp(int x, int y) {
    int clickedIdx = -1;
    if (y >= m_listTop && y <= m_listBottom && x >= m_gridPaddingX && x <= m_winWidth - m_gridPaddingX) {
        int col = static_cast<int>((x - m_gridPaddingX) / m_cellWidth);
        int row = static_cast<int>((y - m_listTop + m_scrollOffset) / m_cellHeight);
        int idx = row * m_columns + col;
        if (col >= 0 && col < m_columns && idx >= 0 && idx < static_cast<int>(m_filteredApps.size())) {
            clickedIdx = idx;
        }
    }

    POINT screenPt = { x, y };
    ClientToScreen(m_hwnd, &screenPt);

    HMENU hMenu = CreatePopupMenu();
    if (clickedIdx >= 0) {
        auto* app = m_filteredApps[clickedIdx];
        std::wstring openText = L"🚀 打开 " + app->name;
        AppendMenuW(hMenu, MF_STRING, 101, openText.c_str());
        AppendMenuW(hMenu, MF_STRING, 102, L"📌 固定到底部 Dock 栏");
        AppendMenuW(hMenu, MF_STRING, 103, L"📁 打开文件所在目录");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, 104, L"🗑️ 从启动台删除此图标 (不再在此显示)");
    } else {
        AppendMenuW(hMenu, MF_STRING, 201, L"➕ 从资源管理器添加应用 (.exe / .lnk)...");
        AppendMenuW(hMenu, MF_STRING, 202, L"🔄 重新全盘扫描桌面应用");
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, 203, L"⚙️ 系统偏好设置...");
    }

    SetForegroundWindow(m_hwnd);
    int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);

    if (cmd == 101 && clickedIdx >= 0) {
        auto* app = m_filteredApps[clickedIdx];
        ShellExecuteW(nullptr, L"open", app->targetPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        Show(false);
    } else if (cmd == 102 && clickedIdx >= 0) {
        auto* app = m_filteredApps[clickedIdx];
        if (m_onPinToDock) {
            m_onPinToDock(app->name, app->targetPath);
        }
    } else if (cmd == 103 && clickedIdx >= 0) {
        auto* app = m_filteredApps[clickedIdx];
        // Protocol shortcuts (e.g. browndust2:games/...) and shell:AppsFolder apps have no folder
        // on disk; reveal the icon source file (the game exe / launcher) instead.
        std::wstring revealPath = app->targetPath;
        auto isFileSystemPath = [](const std::wstring& p) {
            if (p.size() > 2 && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) return true;
            return p.rfind(L"\\\\", 0) == 0;
        };
        if (!isFileSystemPath(revealPath) && isFileSystemPath(app->iconPath) &&
            GetFileAttributesW(app->iconPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            revealPath = app->iconPath;
        }
        if (isFileSystemPath(revealPath)) {
            std::wstring selectArg = L"/select,\"" + revealPath + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", selectArg.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            ShellExecuteW(nullptr, L"open", L"explorer.exe", L"shell:AppsFolder", nullptr, SW_SHOWNORMAL);
        }
    } else if (cmd == 104 && clickedIdx >= 0) {
        BeginDelete(clickedIdx);
    } else if (cmd == 201) {
        AddCustomAppsFromDialog();
    } else if (cmd == 202) {
        ReloadApps();
    } else if (cmd == 203) {
        if (m_onOpenSettings) {
            m_onOpenSettings();
        }
    }
}

void DrawerWindow::FilterApps(bool resetScroll) {
    m_filteredApps.clear();
    std::wstring query = m_searchText;
    std::transform(query.begin(), query.end(), query.begin(), ::towlower);

    for (const auto& item : m_allApps) {
        if (query.empty() ||
            item->searchKey.find(query) != std::wstring::npos ||
            (!item->pinyinKey.empty() && item->pinyinKey.find(query) != std::wstring::npos)) {
            m_filteredApps.push_back(item.get());
        }
    }

    if (resetScroll) {
        m_selectedIndex = 0;
        m_scrollOffset = 0.0f;
    } else {
        // Keep the user's place (and remember it across open/close), just clamp.
        if (m_selectedIndex >= static_cast<int>(m_filteredApps.size())) {
            m_selectedIndex = m_filteredApps.empty() ? -1 : static_cast<int>(m_filteredApps.size()) - 1;
        }
        if (m_selectedIndex < 0 && !m_filteredApps.empty()) m_selectedIndex = 0;
        ClampScroll();
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DrawerWindow::ClampScroll() {
    int totalRows = (static_cast<int>(m_filteredApps.size()) + m_columns - 1) / m_columns;
    float maxScroll = totalRows * m_cellHeight - (m_listBottom - m_listTop);
    if (maxScroll < 0.0f) maxScroll = 0.0f;
    if (m_scrollOffset < 0.0f) m_scrollOffset = 0.0f;
    if (m_scrollOffset > maxScroll) m_scrollOffset = maxScroll;
}

void DrawerWindow::ScrollToSelection() {
    if (m_selectedIndex < 0) return;
    int row = m_selectedIndex / m_columns;
    float rowTop = row * m_cellHeight;
    float rowBottom = rowTop + m_cellHeight;
    float viewHeight = m_listBottom - m_listTop;
    if (rowTop < m_scrollOffset) {
        m_scrollOffset = rowTop;
    } else if (rowBottom > m_scrollOffset + viewHeight) {
        m_scrollOffset = rowBottom - viewHeight;
    }
    ClampScroll();
}

void DrawerWindow::ApplySettings(int columns, float iconSize, bool autoCloseOnBlur, bool autoFocusSearch) {
    if (columns >= 4 && columns <= 10) {
        m_columns = columns;
        m_cellWidth = (m_winWidth - m_gridPaddingX * 2.0f) / m_columns;
    }
    m_iconSize = iconSize;
    m_autoCloseOnBlur = autoCloseOnBlur;
    m_autoFocusSearch = autoFocusSearch;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DrawerWindow::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, float cornerRadius) {
    m_cornerRadius = cornerRadius;
    if (m_hwnd) {
        Core::EnableRoundedBlurBehind(m_hwnd, 0, 0,
            static_cast<int>(std::lround(m_winWidth)),
            static_cast<int>(std::lround(m_winHeight)),
            static_cast<int>(std::lround(m_cornerRadius)));
    }
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DrawerWindow::Toggle() {
    if (IsVisible()) {
        Show(false);
    } else {
        Show(true);
    }
}

void DrawerWindow::Show(bool show) {
    if (!m_hwnd) return;

    if (show) {
        // Center on the monitor that currently holds the mouse cursor (multi-monitor aware).
        POINT cursor = {};
        GetCursorPos(&cursor);
        HMONITOR hMon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        RECT work = {};
        if (hMon && GetMonitorInfoW(hMon, &mi)) {
            work = mi.rcWork;
        } else {
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        }
        int workW = work.right - work.left;
        int workH = work.bottom - work.top;
        int winW = static_cast<int>(m_winWidth);
        int winH = static_cast<int>(m_winHeight);
        if (winW > workW) winW = workW;
        if (winH > workH) winH = workH;
        int winX = work.left + (workW - winW) / 2;
        int winY = work.top + (workH - winH) / 2;
        SetWindowPos(m_hwnd, HWND_TOPMOST, winX, winY, winW, winH, SWP_SHOWWINDOW);

        m_searchText.clear();
        if (!m_hasLoadedApps) {
            ReloadApps();
        } else {
            // Paint immediately from the cached list (keeping scroll position),
            // then refresh in the background so newly installed apps appear without delay.
            FilterApps(false);
            BeginAsyncScan();
        }
        SetForegroundWindow(m_hwnd);
        SetFocus(m_hwnd);
        SetTimer(m_hwnd, TIMER_CARET_ID, 500, nullptr);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    } else {
        KillTimer(m_hwnd, TIMER_CARET_ID);
        KillTimer(m_hwnd, TIMER_LAUNCH_ANIM_ID);
        // Finish any in-flight deletion immediately so it is never lost on hide.
        if (m_deletingIndex >= 0) {
            KillTimer(m_hwnd, TIMER_DELETE_ANIM_ID);
            std::wstring name = m_deletingName;
            std::wstring path = m_deletingPath;
            m_deletingIndex = -1;
            m_deleteAnimProgress = 0.0f;
            m_deletingName.clear();
            m_deletingPath.clear();
            DeleteApp(name, path);
        }
        m_pressedIndex = -1;
        m_isDragging = false;
        m_dragIndex = -1;
        m_isHoveringTrash = false;
        m_launchingIndex = -1;
        m_launchAnimProgress = 0.0f;
        ShowWindow(m_hwnd, SW_HIDE);
    }
}

bool DrawerWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void DrawerWindow::LaunchSelected() {
    if (m_selectedIndex >= 0 && m_selectedIndex < static_cast<int>(m_filteredApps.size())) {
        auto* item = m_filteredApps[m_selectedIndex];
        std::wstring path = item->targetPath;

        // Launch asynchronously on a background thread so UI never stalls on ShellExecuteW
        std::thread([path]() {
            HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (SUCCEEDED(hr)) {
                CoUninitialize();
            }
        }).detach();

        m_launchingIndex = m_selectedIndex;
        m_launchAnimProgress = 0.0f;
        SetTimer(m_hwnd, TIMER_LAUNCH_ANIM_ID, 16, nullptr);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DrawerWindow::OnKeyDown(WPARAM vk) {
    if (vk == VK_ESCAPE) {
        Show(false);
    } else if (vk == VK_RETURN) {
        LaunchSelected();
    } else if (vk == VK_LEFT) {
        if (m_selectedIndex > 0) {
            m_selectedIndex--;
            int row = m_selectedIndex / m_columns;
            float rowTop = row * m_cellHeight;
            if (rowTop < m_scrollOffset) m_scrollOffset = rowTop;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_RIGHT) {
        if (m_selectedIndex < static_cast<int>(m_filteredApps.size()) - 1) {
            m_selectedIndex++;
            int row = m_selectedIndex / m_columns;
            float rowBottom = (row + 1) * m_cellHeight;
            float viewHeight = m_listBottom - m_listTop;
            if (rowBottom > m_scrollOffset + viewHeight) {
                m_scrollOffset = rowBottom - viewHeight;
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_UP) {
        if (m_selectedIndex >= m_columns) {
            m_selectedIndex -= m_columns;
            int row = m_selectedIndex / m_columns;
            float rowTop = row * m_cellHeight;
            if (rowTop < m_scrollOffset) m_scrollOffset = rowTop;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_DOWN) {
        if (m_selectedIndex + m_columns < static_cast<int>(m_filteredApps.size())) {
            m_selectedIndex += m_columns;
            int row = m_selectedIndex / m_columns;
            float rowBottom = (row + 1) * m_cellHeight;
            float viewHeight = m_listBottom - m_listTop;
            if (rowBottom > m_scrollOffset + viewHeight) {
                m_scrollOffset = rowBottom - viewHeight;
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_PRIOR || vk == VK_NEXT) {
        // PageUp / PageDown by a full page of rows
        int total = static_cast<int>(m_filteredApps.size());
        if (total > 0) {
            int visibleRows = static_cast<int>((m_listBottom - m_listTop) / m_cellHeight);
            if (visibleRows < 1) visibleRows = 1;
            int cur = (m_selectedIndex < 0) ? 0 : m_selectedIndex;
            int step = visibleRows * m_columns;
            cur = (vk == VK_PRIOR) ? (cur - step) : (cur + step);
            m_selectedIndex = std::clamp(cur, 0, total - 1);
            ScrollToSelection();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_HOME) {
        if (!m_filteredApps.empty()) {
            m_selectedIndex = 0;
            ScrollToSelection();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_END) {
        if (!m_filteredApps.empty()) {
            m_selectedIndex = static_cast<int>(m_filteredApps.size()) - 1;
            ScrollToSelection();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    } else if (vk == VK_BACK) {
        if (!m_searchText.empty()) {
            m_searchText.pop_back();
            FilterApps();
        }
    }
}

void DrawerWindow::OnChar(wchar_t ch) {
    if (ch >= 32) {
        m_searchText.push_back(ch);
        FilterApps();
    }
}

void DrawerWindow::OnMouseWheel(short delta) {
    int totalRows = (static_cast<int>(m_filteredApps.size()) + m_columns - 1) / m_columns;
    float maxScroll = totalRows * m_cellHeight - (m_listBottom - m_listTop);
    if (maxScroll < 0.0f) maxScroll = 0.0f;

    float step = (delta > 0 ? -m_cellHeight : m_cellHeight);
    m_scrollOffset += step;
    if (m_scrollOffset < 0.0f) m_scrollOffset = 0.0f;
    if (m_scrollOffset > maxScroll) m_scrollOffset = maxScroll;

    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DrawerWindow::OnLButtonDown(int x, int y) {
    // Undo-delete toast takes priority over the grid.
    if (m_toastVisible) {
        bool inside = x >= m_toastRect.left && x <= m_toastRect.right &&
                      y >= m_toastRect.top && y <= m_toastRect.bottom;
        if (inside) {
            if (x >= m_toastRect.right - 78.0f) {
                UndoLastDelete();
            } else {
                KillTimer(m_hwnd, TIMER_TOAST_ID);
                m_toastVisible = false;
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
            return;
        }
    }

    if (x >= m_btnAddRect.left && x <= m_btnAddRect.right && y >= m_btnAddRect.top && y <= m_btnAddRect.bottom) {
        AddCustomAppsFromDialog();
        return;
    }

    if (y >= m_listTop && y <= m_listBottom && x >= m_gridPaddingX && x <= m_winWidth - m_gridPaddingX) {
        int col = static_cast<int>((x - m_gridPaddingX) / m_cellWidth);
        int row = static_cast<int>((y - m_listTop + m_scrollOffset) / m_cellHeight);
        int idx = row * m_columns + col;
        if (col >= 0 && col < m_columns && idx >= 0 && idx < static_cast<int>(m_filteredApps.size())) {
            m_dragIndex = idx;
            m_pressedIndex = idx;
            m_selectedIndex = idx;
            m_dragStart = { x, y };
            m_dragCurrent = { x, y };
            m_isDragging = false;
            SetCapture(m_hwnd);
            SetTimer(m_hwnd, TIMER_LONG_PRESS_ID, 220, nullptr);
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }
}

void DrawerWindow::OnMouseMove(int x, int y) {
    bool inAddBtn = (x >= m_btnAddRect.left && x <= m_btnAddRect.right && y >= m_btnAddRect.top && y <= m_btnAddRect.bottom);
    if (m_isAddBtnHovered != inAddBtn) {
        m_isAddBtnHovered = inAddBtn;
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    if (m_dragIndex != -1) {
        m_dragCurrent = { x, y };
        int dx = x - m_dragStart.x;
        int dy = y - m_dragStart.y;
        if (!m_isDragging && (dx * dx + dy * dy) > 16) { // 4px threshold to activate dragging
            KillTimer(m_hwnd, TIMER_LONG_PRESS_ID);
            m_isDragging = true;
            m_pressedIndex = -1;
            m_selectedIndex = m_dragIndex;
            if (m_onDragStart && m_dragIndex >= 0 && m_dragIndex < static_cast<int>(m_filteredApps.size())) {
                POINT screenPt = { x, y };
                ClientToScreen(m_hwnd, &screenPt);
                auto* app = m_filteredApps[m_dragIndex];
                m_onDragStart(app->name, app->targetPath, !app->iconPath.empty() ? app->iconPath : app->targetPath, screenPt.x, screenPt.y);
            }
        }

        if (m_isDragging) {
            m_isHoveringTrash = IsOverTrashZone(x, y);
            POINT screenPt = m_dragCurrent;
            ClientToScreen(m_hwnd, &screenPt);
            if (m_onDragMove) {
                m_onDragMove(screenPt.x, screenPt.y);
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return;
        }
    }

    SetCursor(LoadCursor(nullptr, inAddBtn ? IDC_HAND : IDC_ARROW));

    if (y >= m_listTop && y <= m_listBottom && x >= m_gridPaddingX && x <= m_winWidth - m_gridPaddingX) {
        int col = static_cast<int>((x - m_gridPaddingX) / m_cellWidth);
        int row = static_cast<int>((y - m_listTop + m_scrollOffset) / m_cellHeight);
        int idx = row * m_columns + col;
        if (col >= 0 && col < m_columns && idx >= 0 && idx < static_cast<int>(m_filteredApps.size())) {
            if (m_hoveredIndex != idx) {
                m_hoveredIndex = idx;
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
            return;
        }
    }

    if (m_hoveredIndex != -1) {
        m_hoveredIndex = -1;
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DrawerWindow::OnLButtonUp(int x, int y) {
    KillTimer(m_hwnd, TIMER_LONG_PRESS_ID);
    if (GetCapture() == m_hwnd) {
        ReleaseCapture();
    }

    if (m_isDragging && m_dragIndex >= 0 && m_dragIndex < static_cast<int>(m_filteredApps.size())) {
        int droppedIdx = m_dragIndex;
        bool dropInTrash = IsOverTrashZone(x, y);
        if (dropInTrash) {
            if (m_onDragEnd) {
                m_onDragEnd();
            }
            m_isDragging = false;
            m_isHoveringTrash = false;
            m_dragIndex = -1;
            m_pressedIndex = -1;
            BeginDelete(droppedIdx, true);
            return;
        }
        POINT screenPt = { x, y };
        ClientToScreen(m_hwnd, &screenPt);
        auto* app = m_filteredApps[droppedIdx];
        if (m_onDropApp) {
            m_onDropApp(app->name, app->targetPath, screenPt.x, screenPt.y);
        }
        if (m_onDragEnd) {
            m_onDragEnd();
        }
        m_isDragging = false;
        m_isHoveringTrash = false;
        m_dragIndex = -1;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }

    if (m_isDragging && m_onDragEnd) {
        m_onDragEnd();
    }

    m_isDragging = false;
    m_pressedIndex = -1;
    int clickedIdx = m_dragIndex;
    m_dragIndex = -1;

    if (y >= m_listTop && y <= m_listBottom && x >= m_gridPaddingX && x <= m_winWidth - m_gridPaddingX) {
        int col = static_cast<int>((x - m_gridPaddingX) / m_cellWidth);
        int row = static_cast<int>((y - m_listTop + m_scrollOffset) / m_cellHeight);
        int idx = row * m_columns + col;
        if (col >= 0 && col < m_columns && idx >= 0 && idx < static_cast<int>(m_filteredApps.size()) && idx == clickedIdx) {
            m_selectedIndex = idx;
            LaunchSelected();
        }
    }
}

void DrawerWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;

    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    // 1. Draw rounded frosted card
    D2D1_ROUNDED_RECT cardRect = D2D1::RoundedRect(
        D2D1::RectF(0.0f, 0.0f, m_winWidth, m_winHeight),
        m_cornerRadius,
        m_cornerRadius
    );
    rt->FillRoundedRectangle(cardRect, m_pBrushBg);
    rt->DrawRoundedRectangle(cardRect, m_pBrushBorder, 1.2f);

    // 2. Draw Centered Pill Search Bar at top
    float searchW = 500.0f;
    float searchH = 42.0f;
    float searchLeft = (m_winWidth - searchW) / 2.0f;
    float searchTop = 24.0f;
    float searchRight = searchLeft + searchW;
    float searchBottom = searchTop + searchH;

    D2D1_ROUNDED_RECT searchRect = D2D1::RoundedRect(
        D2D1::RectF(searchLeft, searchTop, searchRight, searchBottom),
        21.0f,
        21.0f
    );
    rt->FillRoundedRectangle(searchRect, m_pBrushSearchBg);
    rt->DrawRoundedRectangle(searchRect, m_pBrushSearchBorder, 1.0f);

    // Add App button right of search bar
    float btnW = 126.0f;
    float btnH = searchH;
    float btnX = searchRight + 16.0f;
    float btnY = searchTop;
    m_btnAddRect = D2D1::RectF(btnX, btnY, btnX + btnW, btnY + btnH);

    D2D1_ROUNDED_RECT addBtnRounded = D2D1::RoundedRect(m_btnAddRect, 21.0f, 21.0f);
    rt->FillRoundedRectangle(addBtnRounded, m_isAddBtnHovered ? m_pBrushAddBtnHover : m_pBrushAddBtn);
    rt->DrawRoundedRectangle(addBtnRounded, m_pBrushBorder, 1.0f);

    if (m_pAddBtnFormat) {
        const wchar_t addText[] = L"➕ 添加应用";
        rt->DrawTextW(addText, 6, m_pAddBtnFormat, m_btnAddRect, m_isAddBtnHovered ? m_pBrushSearchText : m_pBrushItemText);
    }

    float textPaddingX = searchLeft + 16.0f;
    if (m_searchText.empty()) {
        if (m_pSearchFormat && m_pBrushPlaceholder) {
            const wchar_t placeholder[] = L"🔍 搜索桌面应用...";
            rt->DrawTextW(
                placeholder,
                static_cast<UINT32>(wcslen(placeholder)),
                m_pSearchFormat,
                D2D1::RectF(textPaddingX, searchTop, searchRight - 16.0f, searchBottom),
                m_pBrushPlaceholder
            );
        }
    } else {
        if (m_pSearchFormat && m_pBrushSearchText) {
            rt->DrawTextW(
                m_searchText.c_str(),
                static_cast<UINT32>(m_searchText.length()),
                m_pSearchFormat,
                D2D1::RectF(textPaddingX, searchTop, searchRight - 16.0f, searchBottom),
                m_pBrushSearchText
            );
        }
    }

    // Blinking caret
    if (m_caretVisible) {
        float caretX = textPaddingX;
        if (!m_searchText.empty() && m_d2d.GetDWriteFactory()) {
            IDWriteTextLayout* pLayout = nullptr;
            m_d2d.GetDWriteFactory()->CreateTextLayout(
                m_searchText.c_str(),
                static_cast<UINT32>(m_searchText.length()),
                m_pSearchFormat,
                searchRight - searchLeft,
                searchBottom - searchTop,
                &pLayout
            );
            if (pLayout) {
                DWRITE_TEXT_METRICS tm;
                pLayout->GetMetrics(&tm);
                caretX += tm.widthIncludingTrailingWhitespace + 2.0f;
                pLayout->Release();
            }
        }
        rt->DrawLine(
            D2D1::Point2F(caretX, searchTop + 8.0f),
            D2D1::Point2F(caretX, searchBottom - 8.0f),
            m_pBrushCaret,
            1.8f
        );
    }

    // 3. Draw Grid/Table of Apps with clipping (leave top margin so magnified first-row icons & badges aren't clipped)
    D2D1_RECT_F clipRect = D2D1::RectF(m_gridPaddingX - 24.0f, m_listTop - 22.0f, m_winWidth - m_gridPaddingX + 24.0f, m_listBottom);
    rt->PushAxisAlignedClip(clipRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    if (m_filteredApps.empty()) {
        if (m_pEmptyFormat && m_pBrushPlaceholder) {
            std::wstring title = m_searchText.empty()
                ? std::wstring(L"还没有可显示的应用")
                : (L"没有找到 “" + m_searchText + L"”");
            rt->DrawTextW(
                title.c_str(),
                static_cast<UINT32>(title.size()),
                m_pEmptyFormat,
                D2D1::RectF(0.0f, m_listTop + 118.0f, m_winWidth, m_listTop + 156.0f),
                m_pBrushPlaceholder
            );
            if (m_pItemFormat) {
                const wchar_t hint[] = L"试试其他关键词，或点击右上角“添加应用”";
                rt->DrawTextW(
                    hint,
                    static_cast<UINT32>(wcslen(hint)),
                    m_pItemFormat,
                    D2D1::RectF(0.0f, m_listTop + 162.0f, m_winWidth, m_listTop + 190.0f),
                    m_pBrushPlaceholder
                );
            }
        }
    } else {
        int startRow = static_cast<int>(m_scrollOffset / m_cellHeight);
        int visibleRows = static_cast<int>((m_listBottom - m_listTop) / m_cellHeight) + 2;
        int endRow = startRow + visibleRows;

        int totalApps = static_cast<int>(m_filteredApps.size());

        for (int row = startRow; row < endRow; ++row) {
            float rowTop = m_listTop + row * m_cellHeight - m_scrollOffset;
            float rowBottom = rowTop + m_cellHeight;

            for (int col = 0; col < m_columns; ++col) {
                int idx = row * m_columns + col;
                if (idx >= totalApps) break;

                auto* item = m_filteredApps[idx];
                float cellX = m_gridPaddingX + col * m_cellWidth;

                bool isItemBeingDragged = (m_isDragging && idx == m_dragIndex);
                bool isDeleting = (idx == m_deletingIndex);
                bool isHovered = (idx == m_hoveredIndex && !isItemBeingDragged && !isDeleting);
                bool isPressed = (idx == m_pressedIndex && !isItemBeingDragged);
                bool isLaunching = (idx == m_launchingIndex);

                if (isItemBeingDragged) {
                    D2D1_ROUNDED_RECT tileRect = D2D1::RoundedRect(
                        D2D1::RectF(cellX + 6.0f, rowTop + 4.0f, cellX + m_cellWidth - 6.0f, rowBottom - 4.0f),
                        12.0f,
                        12.0f
                    );
                    rt->DrawRoundedRectangle(tileRect, m_pBrushSearchBorder, 1.2f);
                }

                // Lazy load and render icon (grows upward/outward on mouse hover, shrinks slightly on press, pops on launch)
                item->EnsureIcon(m_d2d.GetWICFactory(), rt);
                float baseScale = isHovered ? 1.45f : 1.0f;
                if (isPressed) {
                    baseScale *= 0.88f;
                } else if (isLaunching) {
                    float pulse = std::sin(m_launchAnimProgress * 3.14159265f);
                    baseScale *= (1.0f + 0.14f * pulse);
                } else if (isDeleting) {
                    // macOS-style removal: pop up slightly, then shrink away with a soft ease.
                    float p = m_deleteAnimProgress;
                    float pop = std::sin((p < 0.3f ? p / 0.3f : 1.0f) * 1.5707963f); // fast ease-out
                    float shrink = 1.0f - (p * p);                                    // accelerating collapse
                    baseScale = (1.25f + 0.20f * pop) * shrink;
                    if (baseScale < 0.01f) baseScale = 0.01f;
                }
                float drawSize = m_iconSize * baseScale;
                float iconX = cellX + (m_cellWidth - drawSize) / 2.0f;
                float iconY = rowTop + 12.0f - (drawSize - m_iconSize) * 0.85f;
                float itemAlpha = isItemBeingDragged ? 0.30f : (isLaunching ? (1.0f - m_launchAnimProgress * 0.25f) : 1.0f);
                if (isDeleting) {
                    itemAlpha = 1.0f - m_deleteAnimProgress * m_deleteAnimProgress; // fade out
                }

                // Expanding click ripple ring behind launching icon
                if (isLaunching) {
                    float cx = iconX + drawSize * 0.5f;
                    float cy = iconY + drawSize * 0.5f;
                    float ringRadius = drawSize * (0.46f + m_launchAnimProgress * 0.42f);
                    float ringAlpha = (1.0f - m_launchAnimProgress) * 0.72f;
                    ID2D1SolidColorBrush* pRingBrush = nullptr;
                    rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, ringAlpha), &pRingBrush);
                    if (pRingBrush) {
                        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), ringRadius, ringRadius), pRingBrush, 2.5f * (1.0f - m_launchAnimProgress * 0.5f));
                        pRingBrush->Release();
                    }
                }

                if (item->pBitmap) {
                    rt->DrawBitmap(
                        item->pBitmap,
                        D2D1::RectF(iconX, iconY, iconX + drawSize, iconY + drawSize),
                        itemAlpha,
                        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
                    );
                } else {
                    D2D1_ROUNDED_RECT fallbackRect = D2D1::RoundedRect(
                        D2D1::RectF(iconX, iconY, iconX + drawSize, iconY + drawSize),
                        12.0f,
                        12.0f
                    );
                    rt->FillRoundedRectangle(fallbackRect, m_pBrushBorder);
                }

                // Draw app name centered below icon (fixed position so text does not jump on hover)
                if (m_pItemFormat && m_pBrushItemText) {
                    D2D1_RECT_F textRect = D2D1::RectF(
                        cellX + 6.0f,
                        rowTop + 12.0f + m_iconSize + 8.0f,
                        cellX + m_cellWidth - 6.0f,
                        rowBottom - 4.0f
                    );
                    rt->DrawTextW(
                        item->name.c_str(),
                        static_cast<UINT32>(item->name.length()),
                        m_pItemFormat,
                        textRect,
                        m_pBrushItemText
                    );
                }

                // 删除交互已改为：长按图标拖动到底部垃圾桶松手移除（不再在悬停时显示小红叉）。
            }
        }
    }

    rt->PopAxisAlignedClip();

    // 4. Draw Scrollbar on right edge if needed
    int totalRows = (static_cast<int>(m_filteredApps.size()) + m_columns - 1) / m_columns;
    float totalContentHeight = totalRows * m_cellHeight;
    float viewHeight = m_listBottom - m_listTop;
    if (totalContentHeight > viewHeight) {
        float trackHeight = viewHeight;
        float thumbHeight = (viewHeight / totalContentHeight) * trackHeight;
        if (thumbHeight < 28.0f) thumbHeight = 28.0f;

        float thumbY = m_listTop + (m_scrollOffset / (totalContentHeight - viewHeight)) * (trackHeight - thumbHeight);
        float scrollX = m_winWidth - 12.0f;

        D2D1_ROUNDED_RECT thumbRect = D2D1::RoundedRect(
            D2D1::RectF(scrollX, thumbY, scrollX + 4.0f, thumbY + thumbHeight),
            2.0f,
            2.0f
        );
        rt->FillRoundedRectangle(thumbRect, m_pBrushScrollThumb);
    }

    // 5. Drag-to-trash drop zone (bottom center while dragging an icon)
    if (m_isDragging) {
        D2D1_RECT_F tr = GetTrashZoneRect();
        float radius = TRASH_ZONE_H * 0.5f;
        D2D1_ROUNDED_RECT trashPill = D2D1::RoundedRect(tr, radius, radius);

        ID2D1SolidColorBrush* bgBrush = m_isHoveringTrash ? m_pBrushDeleteBadgeHover : m_pBrushDeleteBadge;
        if (bgBrush) {
            rt->FillRoundedRectangle(trashPill, bgBrush);
        }
        if (m_pBrushWhite) {
            D2D1_COLOR_F origWhite = m_pBrushWhite->GetColor();
            m_pBrushWhite->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, m_isHoveringTrash ? 0.90f : 0.45f));
            rt->DrawRoundedRectangle(trashPill, m_pBrushWhite, m_isHoveringTrash ? 1.8f : 1.0f);
            m_pBrushWhite->SetColor(origWhite);

            // Vector trash can icon on the left side of the pill
            float cx = tr.left + 44.0f;
            float cy = (tr.top + tr.bottom) * 0.5f + 2.0f;
            float stroke = 1.7f;

            // Body (trapezoid via 3 edges + bottom)
            rt->DrawLine(D2D1::Point2F(cx - 8.0f, cy - 5.0f), D2D1::Point2F(cx - 6.5f, cy + 9.0f), m_pBrushWhite, stroke);
            rt->DrawLine(D2D1::Point2F(cx + 8.0f, cy - 5.0f), D2D1::Point2F(cx + 6.5f, cy + 9.0f), m_pBrushWhite, stroke);
            rt->DrawLine(D2D1::Point2F(cx - 6.5f, cy + 9.0f), D2D1::Point2F(cx + 6.5f, cy + 9.0f), m_pBrushWhite, stroke);
            // Vertical slats inside body
            rt->DrawLine(D2D1::Point2F(cx - 2.6f, cy - 2.0f), D2D1::Point2F(cx - 2.2f, cy + 6.0f), m_pBrushWhite, 1.3f);
            rt->DrawLine(D2D1::Point2F(cx + 2.6f, cy - 2.0f), D2D1::Point2F(cx + 2.2f, cy + 6.0f), m_pBrushWhite, 1.3f);

            // Lid (tilts open when hovering over the trash zone)
            D2D1_MATRIX_3X2_F oldXf;
            rt->GetTransform(&oldXf);
            if (m_isHoveringTrash) {
                rt->SetTransform(D2D1::Matrix3x2F::Rotation(-22.0f, D2D1::Point2F(cx - 9.0f, cy - 7.5f)) * oldXf);
            }
            rt->DrawLine(D2D1::Point2F(cx - 10.5f, cy - 7.5f), D2D1::Point2F(cx + 10.5f, cy - 7.5f), m_pBrushWhite, stroke);
            rt->DrawLine(D2D1::Point2F(cx - 3.5f, cy - 10.5f), D2D1::Point2F(cx + 3.5f, cy - 10.5f), m_pBrushWhite, stroke);
            rt->DrawLine(D2D1::Point2F(cx - 3.5f, cy - 10.5f), D2D1::Point2F(cx - 3.5f, cy - 7.5f), m_pBrushWhite, stroke);
            rt->DrawLine(D2D1::Point2F(cx + 3.5f, cy - 10.5f), D2D1::Point2F(cx + 3.5f, cy - 7.5f), m_pBrushWhite, stroke);
            rt->SetTransform(oldXf);
        }

        if (m_pAddBtnFormat && m_pBrushWhite) {
            const wchar_t* label = m_isHoveringTrash ? L"松开以移除图标" : L"拖到此处移除";
            rt->DrawTextW(
                label,
                static_cast<UINT32>(wcslen(label)),
                m_pAddBtnFormat,
                D2D1::RectF(tr.left + 64.0f, tr.top, tr.right - 16.0f, tr.bottom),
                m_pBrushWhite
            );
        }
    }

    // 6. Undo-delete toast: "已隐藏「xxx」    撤销"
    if (m_toastVisible && !m_isDragging) {
        float toastW = 360.0f;
        float toastH = 40.0f;
        float toastX = (m_winWidth - toastW) / 2.0f;
        float toastY = m_winHeight - toastH - 18.0f;
        m_toastRect = D2D1::RectF(toastX, toastY, toastX + toastW, toastY + toastH);
        D2D1_ROUNDED_RECT toast = D2D1::RoundedRect(m_toastRect, 20.0f, 20.0f);
        rt->FillRoundedRectangle(toast, m_pBrushSearchBg);
        rt->DrawRoundedRectangle(toast, m_pBrushSearchBorder, 1.0f);

        std::wstring msg = L"已隐藏「" + m_toastName + L"」";
        if (m_pSearchFormat) {
            rt->DrawTextW(
                msg.c_str(),
                static_cast<UINT32>(msg.size()),
                m_pSearchFormat,
                D2D1::RectF(toastX + 18.0f, toastY, toastX + toastW - 78.0f, toastY + toastH),
                m_pBrushItemText
            );
        }
        if (m_pAddBtnFormat) {
            rt->DrawTextW(
                L"撤销",
                2,
                m_pAddBtnFormat,
                D2D1::RectF(toastX + toastW - 72.0f, toastY, toastX + toastW - 14.0f, toastY + toastH),
                m_pBrushCaret
            );
        }
    }

    m_d2d.EndDraw();
}

LRESULT CALLBACK DrawerWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DrawerWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<DrawerWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<DrawerWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DrawerWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_APP_SCAN_DONE: {
        auto* scanned = reinterpret_cast<std::vector<std::unique_ptr<AppItem>>*>(lParam);
        m_scanInFlight = false;
        if (!scanned) return 0;
        const bool stale = (static_cast<int>(wParam) != m_scanGeneration);
        // Drop stale results or results that arrive mid-interaction (indices are
        // in use by drag / delete animations); the next open will rescan anyway.
        if (stale || m_deletingIndex >= 0 || m_isDragging || m_dragIndex >= 0) {
            delete scanned;
            return 0;
        }
        ReloadAppsInternal(std::move(*scanned), false);
        delete scanned;
        return 0;
    }

    case WM_KEYDOWN:
        OnKeyDown(wParam);
        return 0;

    case WM_CHAR:
        OnChar(static_cast<wchar_t>(wParam));
        return 0;

    case WM_MOUSEWHEEL:
        OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam));
        return 0;

    case WM_MOUSEMOVE:
        OnMouseMove(LOWORD(lParam), HIWORD(lParam));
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
        if (wParam == TIMER_CARET_ID && IsVisible()) {
            m_caretVisible = !m_caretVisible;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else if (wParam == TIMER_LONG_PRESS_ID) {
            KillTimer(m_hwnd, TIMER_LONG_PRESS_ID);
            if (m_dragIndex != -1 && !m_isDragging && m_dragIndex < static_cast<int>(m_filteredApps.size())) {
                m_isDragging = true;
                m_pressedIndex = -1;
                m_isHoveringTrash = IsOverTrashZone(m_dragCurrent.x, m_dragCurrent.y);
                if (m_onDragStart) {
                    POINT screenPt = m_dragCurrent;
                    ClientToScreen(m_hwnd, &screenPt);
                    auto* app = m_filteredApps[m_dragIndex];
                    m_onDragStart(app->name, app->targetPath, !app->iconPath.empty() ? app->iconPath : app->targetPath, screenPt.x, screenPt.y);
                }
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        } else if (wParam == TIMER_LAUNCH_ANIM_ID) {
            m_launchAnimProgress += 0.14f;
            if (m_launchAnimProgress >= 1.0f) {
                KillTimer(m_hwnd, TIMER_LAUNCH_ANIM_ID);
                m_launchingIndex = -1;
                m_launchAnimProgress = 0.0f;
                Show(false);
            } else {
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        } else if (wParam == TIMER_TOAST_ID) {
            KillTimer(m_hwnd, TIMER_TOAST_ID);
            m_toastVisible = false;
            m_toastName.clear();
            m_toastPath.clear();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else if (wParam == TIMER_DELETE_ANIM_ID) {
            m_deleteAnimProgress += 0.09f;
            if (m_deleteAnimProgress >= 1.0f) {
                KillTimer(m_hwnd, TIMER_DELETE_ANIM_ID);
                std::wstring name = m_deletingName;
                std::wstring path = m_deletingPath;
                m_deletingIndex = -1;
                m_deleteAnimProgress = 0.0f;
                m_deletingName.clear();
                m_deletingPath.clear();
                DeleteApp(name, path);
            } else {
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE && !m_isDragging) {
            if (m_autoCloseOnBlur) {
                Show(false);
            }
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
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

} // namespace Drawer
