#include "WidgetHostWindow.h"
#include "ClockWidget.h"
#include "DiskWidget.h"
#include "SysMonitorWidget.h"
#include "CalendarWidget.h"
#include "MemoWidget.h"
#include "MusicWidget.h"
#include "CountdownWidget.h"
#include "WeatherWidget.h"
#include "PomodoroWidget.h"
#include "AlmanacWidget.h"
#include "SpectrumWidget.h"
#include "NotesWidget.h"
#include "MomentsWidget.h"
#include "../core/Backdrop.h"
#include <algorithm>
#include <cmath>

namespace Widgets {

constexpr UINT_PTR TIMER_UPDATE_ID = 2001;
constexpr float RESIZE_GRIP_SIZE = 18.0f;

WidgetHostWindow::WidgetHostWindow()
    : m_hwnd(nullptr)
    , m_lockPosition(false)
    , m_dragMode(DragMode::None)
    , m_activeWidget(nullptr)
    , m_dragStartMouse({})
    , m_dragStartWidgetX(0.0f)
    , m_dragStartWidgetY(0.0f)
    , m_dragStartWidgetW(0.0f)
    , m_dragStartWidgetH(0.0f)
    , m_pBrushGrip(nullptr) {
}

WidgetHostWindow::~WidgetHostWindow() {
    if (m_hwnd) {
        KillTimer(m_hwnd, TIMER_UPDATE_ID);
    }
    if (m_pBrushGrip) {
        m_pBrushGrip->Release();
    }
}

bool WidgetHostWindow::Create() {
    const wchar_t CLASS_NAME[] = L"MinimalDesktopWidgetHost";

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WidgetHostWindow::WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    // Cover the full desktop area so widgets can be freely moved and resized anywhere on screen
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        CLASS_NAME,
        L"DesktopWidgetsHost",
        WS_POPUP,
        0,
        0,
        screenWidth,
        screenHeight,
        nullptr,
        nullptr,
        GetModuleHandle(nullptr),
        this
    );

    if (!m_hwnd) return false;

    // Enable complete transparency and remove any borders
    Core::RemoveWindowBorder(m_hwnd);

    // Place at bottom of Z-order (desktop level, below normal active windows)
    SetWindowPos(m_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    // Initialize Direct2D
    if (!m_d2d.Initialize(m_hwnd)) return false;

    auto rt = m_d2d.GetRenderTarget();
    if (rt) {
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.40f), &m_pBrushGrip);
    }

    // 1-second update timer for clock & widgets
    SetTimer(m_hwnd, TIMER_UPDATE_ID, 1000, nullptr);

    UpdateWindowRegion();

    return true;
}

void WidgetHostWindow::Show(bool show) {
    if (m_hwnd) {
        ShowWindow(m_hwnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
        SetWindowPos(m_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (show) {
            // Pull widgets that were saved on a monitor/resolution that no longer
            // exists back into the visible work area before showing them.
            ClampWidgetsToScreen();
            UpdateWindowRegion();
        }
        UpdateWindow(m_hwnd);
    }
}

void WidgetHostWindow::Suspend() {
    if (!m_hwnd) return;
    ShowWindow(m_hwnd, SW_HIDE);
    KillTimer(m_hwnd, TIMER_UPDATE_ID);
}

void WidgetHostWindow::Resume() {
    if (!m_hwnd) return;
    SetTimer(m_hwnd, TIMER_UPDATE_ID, 1000, nullptr);
    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(m_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    UpdateWindowRegion();
    Render();
}

void WidgetHostWindow::AddWidget(std::unique_ptr<IWidget> widget) {
    if (widget) {
        widget->OnInit(m_d2d.GetRenderTarget(), m_d2d.GetDWriteFactory());
        m_widgets.push_back(std::move(widget));
    }
}

IWidget* WidgetHostWindow::FindWidget(const std::wstring& id) {
    for (auto& w : m_widgets) {
        if (w->GetId() == id) return w.get();
    }
    return nullptr;
}

void WidgetHostWindow::ApplySettings(bool clockEnabled, bool is24Hour, bool showSeconds, bool showDate,
                                    bool diskEnabled, float diskInterval,
                                    bool sysMonEnabled, bool calendarEnabled, bool memoEnabled,
                                    bool musicEnabled, bool countdownEnabled, bool weatherEnabled,
                                    bool pomodoroEnabled, bool almanacEnabled, bool spectrumEnabled,
                                    bool notesEnabled, bool momentsEnabled,
                                    bool lockPosition) {
    m_lockPosition = lockPosition;

    for (auto& w : m_widgets) {
        std::wstring id = w->GetId();
        if (id == L"widget_clock") {
            w->SetEnabled(clockEnabled);
            if (auto clock = dynamic_cast<ClockWidget*>(w.get())) {
                clock->Set24Hour(is24Hour);
                clock->SetShowSeconds(showSeconds);
                clock->SetShowDate(showDate);
                clock->OnUpdate(1.0f);
            }
        } else if (id == L"widget_disk") {
            w->SetEnabled(diskEnabled);
            if (auto disk = dynamic_cast<DiskWidget*>(w.get())) {
                disk->SetRefreshInterval(diskInterval);
            }
        } else if (id == L"widget_sysmon") {
            w->SetEnabled(sysMonEnabled);
        } else if (id == L"widget_calendar") {
            w->SetEnabled(calendarEnabled);
        } else if (id == L"widget_memo") {
            w->SetEnabled(memoEnabled);
        } else if (id == L"widget_music") {
            w->SetEnabled(musicEnabled);
        } else if (id == L"widget_countdown") {
            w->SetEnabled(countdownEnabled);
        } else if (id == L"widget_weather") {
            w->SetEnabled(weatherEnabled);
        } else if (id == L"widget_pomodoro") {
            w->SetEnabled(pomodoroEnabled);
        } else if (id == L"widget_almanac") {
            w->SetEnabled(almanacEnabled);
        } else if (id == L"widget_spectrum") {
            w->SetEnabled(spectrumEnabled);
        } else if (id == L"widget_notes") {
            w->SetEnabled(notesEnabled);
        } else if (id == L"widget_moments") {
            w->SetEnabled(momentsEnabled);
        }
    }

    UpdateWindowRegion();

    if (m_hwnd) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void WidgetHostWindow::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    for (auto& w : m_widgets) {
        w->ApplyTheme(bg, border, accent);
    }
    if (m_hwnd) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void WidgetHostWindow::OnTimer() {
    bool needsRender = false;
    for (auto& w : m_widgets) {
        if (w->IsEnabled()) {
            if (w->OnUpdate(1.0f)) {
                needsRender = true;
            }
        }
    }
    if (needsRender) {
        Render();
    }
}

void WidgetHostWindow::Render() {
    auto rt = m_d2d.GetRenderTarget();
    if (!rt) return;

    m_d2d.BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0.0f));

    for (const auto& w : m_widgets) {
        if (!w->IsEnabled()) continue;

        w->OnRender(rt);

        // If widgets are not locked, draw subtle diagonal resize grip dots at the bottom-right corner
        if (!m_lockPosition && m_pBrushGrip) {
            D2D1_RECT_F b = w->GetBounds();
            float rx = b.right - 8.0f;
            float ry = b.bottom - 8.0f;

            // 3 subtle grip dots
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(rx, ry), 1.5f, 1.5f), m_pBrushGrip);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(rx - 5.0f, ry), 1.5f, 1.5f), m_pBrushGrip);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(rx, ry - 5.0f), 1.5f, 1.5f), m_pBrushGrip);
        }
    }

    m_d2d.EndDraw();
}

LRESULT CALLBACK WidgetHostWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WidgetHostWindow* pThis = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<WidgetHostWindow*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hwnd = hwnd;
    } else {
        pThis = reinterpret_cast<WidgetHostWindow*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT WidgetHostWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        // Do not activate the widget host window when clicked
        return MA_NOACTIVATE;

    case WM_WINDOWPOSCHANGING: {
        auto* pwp = reinterpret_cast<WINDOWPOS*>(lParam);
        if (pwp && !(pwp->flags & SWP_NOZORDER)) {
            // Keep widgets strictly at desktop background layer
            pwp->hwndInsertAfter = HWND_BOTTOM;
        }
        return 0;
    }

    case WM_ACTIVATE: {
        if (LOWORD(wParam) != WA_INACTIVE) {
            SetWindowPos(m_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return 0;
    }

    case WM_DISPLAYCHANGE: {
        // Resolution / monitor layout changed: keep every widget on screen.
        ClampWidgetsToScreen();
        return 0;
    }

    case WM_CAPTURECHANGED: {
        m_dragMode = DragMode::None;
        m_activeWidget = nullptr;
        UpdateWindowRegion();
        return 0;
    }

    case WM_TIMER:
        if (wParam == TIMER_UPDATE_ID) {
            OnTimer();
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(m_hwnd, &ps);
        Render();
        EndPaint(m_hwnd, &ps);
        return 0;
    }

    case WM_NCHITTEST: {
        short screenX = static_cast<short>(LOWORD(lParam));
        short screenY = static_cast<short>(HIWORD(lParam));
        POINT pt = { screenX, screenY };
        ScreenToClient(m_hwnd, &pt);

        for (const auto& w : m_widgets) {
            if (!w->IsEnabled()) continue;
            D2D1_RECT_F b = w->GetBounds();
            if (pt.x >= b.left && pt.x <= b.right && pt.y >= b.top && pt.y <= b.bottom) {
                return HTCLIENT;
            }
        }
        // Transparent outside all widgets: clicks pass straight through to desktop icons/wallpaper!
        return HTTRANSPARENT;
    }

    case WM_SETCURSOR: {
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(m_hwnd, &pt);

            if (m_dragMode == DragMode::Resize) {
                SetCursor(LoadCursor(nullptr, IDC_SIZENWSE));
                return TRUE;
            } else if (m_dragMode == DragMode::Move) {
                SetCursor(LoadCursor(nullptr, IDC_SIZEALL));
                return TRUE;
            }

            for (const auto& w : m_widgets) {
                if (!w->IsEnabled()) continue;
                D2D1_RECT_F b = w->GetBounds();
                if (pt.x >= b.left && pt.x <= b.right && pt.y >= b.top && pt.y <= b.bottom) {
                    bool inGrip = (pt.x >= b.right - RESIZE_GRIP_SIZE && pt.y >= b.bottom - RESIZE_GRIP_SIZE);
                    if (inGrip && !m_lockPosition) {
                        SetCursor(LoadCursor(nullptr, IDC_SIZENWSE));
                        return TRUE;
                    } else if (!m_lockPosition) {
                        SetCursor(LoadCursor(nullptr, IDC_SIZEALL));
                        return TRUE;
                    } else {
                        SetCursor(LoadCursor(nullptr, IDC_ARROW));
                        return TRUE;
                    }
                }
            }
        }
        break;
    }

    case WM_LBUTTONDOWN: {
        POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        // Check topmost matching widget
        for (auto it = m_widgets.rbegin(); it != m_widgets.rend(); ++it) {
            auto& w = *it;
            if (!w->IsEnabled()) continue;
            D2D1_RECT_F b = w->GetBounds();
            if (pt.x >= b.left && pt.x <= b.right && pt.y >= b.top && pt.y <= b.bottom) {
                m_activeWidget = w.get();
                m_dragStartMouse = pt;
                m_dragStartWidgetX = b.left;
                m_dragStartWidgetY = b.top;
                m_dragStartWidgetW = b.right - b.left;
                m_dragStartWidgetH = b.bottom - b.top;

                bool inGrip = (pt.x >= b.right - RESIZE_GRIP_SIZE && pt.y >= b.bottom - RESIZE_GRIP_SIZE);
                if (inGrip && !m_lockPosition) {
                    m_dragMode = DragMode::Resize;
                    SetCapture(m_hwnd);
                    SetWindowRgn(m_hwnd, nullptr, FALSE);
                } else if (!m_lockPosition) {
                    m_dragMode = DragMode::Move;
                    SetCapture(m_hwnd);
                    SetWindowRgn(m_hwnd, nullptr, FALSE);
                } else {
                    m_dragMode = DragMode::None;
                }
                return 0;
            }
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (m_dragMode == DragMode::Move && m_activeWidget) {
            float dx = static_cast<float>(pt.x - m_dragStartMouse.x);
            float dy = static_cast<float>(pt.y - m_dragStartMouse.y);
            float newX = m_dragStartWidgetX + dx;
            float newY = m_dragStartWidgetY + dy;
            D2D1_RECT_F b = m_activeWidget->GetBounds();
            float w = b.right - b.left;
            float h = b.bottom - b.top;

            ApplyMagneticSnapping(m_activeWidget, newX, newY, w, h);

            m_activeWidget->SetPosition(newX, newY);
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        } else if (m_dragMode == DragMode::Resize && m_activeWidget) {
            float dx = static_cast<float>(pt.x - m_dragStartMouse.x);
            float dy = static_cast<float>(pt.y - m_dragStartMouse.y);
            float newW = m_dragStartWidgetW + dx;
            float newH = m_dragStartWidgetH + dy;
            ApplyResizeSnapping(m_activeWidget, newW, newH);
            m_activeWidget->SetSize(newW, newH);
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        } else if (m_dragMode == DragMode::None) {
            for (const auto& w : m_widgets) {
                if (!w || !w->IsEnabled()) continue;
                D2D1_RECT_F b = w->GetBounds();
                if (pt.x >= b.left && pt.x <= b.right && pt.y >= b.top && pt.y <= b.bottom) {
                    MouseEvent evt;
                    evt.type = MouseEvent::Type::Move;
                    evt.x = pt.x;
                    evt.y = pt.y;
                    w->OnMouseEvent(evt);
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                }
            }
        }
        break;
    }

    case WM_LBUTTONUP: {
        POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (GetCapture() == m_hwnd) {
            ReleaseCapture();
        }
        bool wasDrag = (std::abs(pt.x - m_dragStartMouse.x) > 4 || std::abs(pt.y - m_dragStartMouse.y) > 4);
        if (m_dragMode == DragMode::Move && !wasDrag && m_activeWidget) {
            MouseEvent evt;
            evt.type = MouseEvent::Type::LeftUp;
            evt.x = pt.x;
            evt.y = pt.y;
            m_activeWidget->OnMouseEvent(evt);
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } else if (m_dragMode != DragMode::None) {
            if (m_onBoundsChanged && m_activeWidget) {
                D2D1_RECT_F b = m_activeWidget->GetBounds();
                m_onBoundsChanged(m_activeWidget->GetId(), b.left, b.top, b.right - b.left, b.bottom - b.top);
            }
        }
        m_dragMode = DragMode::None;
        m_activeWidget = nullptr;
        UpdateWindowRegion();
        SetWindowPos(m_hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    }

    case WM_RBUTTONUP: {
        POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        for (auto it = m_widgets.rbegin(); it != m_widgets.rend(); ++it) {
            auto& w = *it;
            if (!w || !w->IsEnabled()) continue;
            D2D1_RECT_F b = w->GetBounds();
            if (pt.x >= b.left && pt.x <= b.right && pt.y >= b.top && pt.y <= b.bottom) {
                MouseEvent evt;
                evt.type = MouseEvent::Type::RightClick;
                evt.x = pt.x;
                evt.y = pt.y;
                w->OnMouseEvent(evt);
                InvalidateRect(m_hwnd, nullptr, FALSE);
                return 0;
            }
        }
        break;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_DESTROY:
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

void WidgetHostWindow::ApplyMagneticSnapping(IWidget* activeWidget, float& x, float& y, float w, float h) {
    if (!activeWidget) return;

    constexpr float SNAP_GAP = 10.0f;
    constexpr float SNAP_DIST = 14.0f;

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    if (screenWidth <= 0) screenWidth = 1920;

    float bestDiffX = SNAP_DIST + 1.0f;
    float snapX = x;
    bool snappedX = false;

    float bestDiffY = SNAP_DIST + 1.0f;
    float snapY = y;
    bool snappedY = false;

    // 1. Screen edge snapping (top 25px & right 25px margins)
    float screenRightMargin = static_cast<float>(screenWidth) - w - 25.0f;
    if (std::abs(x - screenRightMargin) <= SNAP_DIST) {
        bestDiffX = std::abs(x - screenRightMargin);
        snapX = screenRightMargin;
        snappedX = true;
    }
    if (std::abs(y - 25.0f) <= SNAP_DIST) {
        bestDiffY = std::abs(y - 25.0f);
        snapY = 25.0f;
        snappedY = true;
    }

    // 2. Snap to other enabled widgets
    for (const auto& other : m_widgets) {
        if (!other || other.get() == activeWidget || !other->IsEnabled()) continue;

        D2D1_RECT_F ob = other->GetBounds();

        // Horizontal proximity
        bool xNear = (x + w >= ob.left - 40.0f && x <= ob.right + 40.0f);
        // Vertical proximity
        bool yNear = (y + h >= ob.top - 40.0f && y <= ob.bottom + 40.0f);

        // --- Y-axis Snapping ---
        if (xNear) {
            // A below B with 10px gap
            float targetYBelow = ob.bottom + SNAP_GAP;
            float diffBelow = std::abs(y - targetYBelow);
            if (diffBelow <= SNAP_DIST && diffBelow < bestDiffY) {
                bestDiffY = diffBelow;
                snapY = targetYBelow;
                snappedY = true;
            }

            // A above B with 10px gap
            float targetYAbove = ob.top - h - SNAP_GAP;
            float diffAbove = std::abs(y - targetYAbove);
            if (diffAbove <= SNAP_DIST && diffAbove < bestDiffY) {
                bestDiffY = diffAbove;
                snapY = targetYAbove;
                snappedY = true;
            }

            // Top-align with B
            float diffTop = std::abs(y - ob.top);
            if (diffTop <= SNAP_DIST && diffTop < bestDiffY) {
                bestDiffY = diffTop;
                snapY = ob.top;
                snappedY = true;
            }

            // Bottom-align with B
            float diffBottom = std::abs((y + h) - ob.bottom);
            if (diffBottom <= SNAP_DIST && diffBottom < bestDiffY) {
                bestDiffY = diffBottom;
                snapY = ob.bottom - h;
                snappedY = true;
            }
        }

        // --- X-axis Snapping ---
        if (yNear) {
            // A to the right of B with 10px gap
            float targetXRight = ob.right + SNAP_GAP;
            float diffRight = std::abs(x - targetXRight);
            if (diffRight <= SNAP_DIST && diffRight < bestDiffX) {
                bestDiffX = diffRight;
                snapX = targetXRight;
                snappedX = true;
            }

            // A to the left of B with 10px gap
            float targetXLeft = ob.left - w - SNAP_GAP;
            float diffLeft = std::abs(x - targetXLeft);
            if (diffLeft <= SNAP_DIST && diffLeft < bestDiffX) {
                bestDiffX = diffLeft;
                snapX = targetXLeft;
                snappedX = true;
            }

            // Left-align with B
            float diffLeftAlign = std::abs(x - ob.left);
            if (diffLeftAlign <= SNAP_DIST && diffLeftAlign < bestDiffX) {
                bestDiffX = diffLeftAlign;
                snapX = ob.left;
                snappedX = true;
            }

            // Right-align with B
            float diffRightAlign = std::abs((x + w) - ob.right);
            if (diffRightAlign <= SNAP_DIST && diffRightAlign < bestDiffX) {
                bestDiffX = diffRightAlign;
                snapX = ob.right - w;
                snappedX = true;
            }
        }
    }

    if (snappedX) x = snapX;
    if (snappedY) y = snapY;

    // Soft grid: axes that are not locked to a neighbour settle on an 8px grid,
    // so dragged widgets line up neatly instead of landing on odd coordinates.
    constexpr float MOVE_GRID = 8.0f;
    if (!snappedX) x = std::round(x / MOVE_GRID) * MOVE_GRID;
    if (!snappedY) y = std::round(y / MOVE_GRID) * MOVE_GRID;
}

void WidgetHostWindow::ClampWidgetsToScreen() {
    if (!m_hwnd) return;
    HMONITOR hMon = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    RECT wa = {};
    if (hMon && GetMonitorInfoW(hMon, &mi)) {
        wa = mi.rcWork;
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    }

    bool changedAny = false;
    for (auto& w : m_widgets) {
        if (!w || !w->IsEnabled()) continue;
        D2D1_RECT_F b = w->GetBounds();
        float ww = b.right - b.left;
        float wh = b.bottom - b.top;
        float minX = static_cast<float>(wa.left);
        float minY = static_cast<float>(wa.top);
        float maxX = static_cast<float>(wa.right) - ww;
        float maxY = static_cast<float>(wa.bottom) - wh;
        if (maxX < minX) maxX = minX;
        if (maxY < minY) maxY = minY;

        float nx = std::clamp(b.left, minX, maxX);
        float ny = std::clamp(b.top, minY, maxY);
        if (std::abs(nx - b.left) > 0.5f || std::abs(ny - b.top) > 0.5f) {
            w->SetPosition(nx, ny);
            if (m_onBoundsChanged) m_onBoundsChanged(w->GetId(), nx, ny, ww, wh);
            changedAny = true;
        }
    }
    if (changedAny) {
        UpdateWindowRegion();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void WidgetHostWindow::ApplyResizeSnapping(IWidget* activeWidget, float& w, float& h) {
    if (!activeWidget) return;

    constexpr float SNAP_DIST = 14.0f;

    D2D1_RECT_F ab = activeWidget->GetBounds();
    float curX = ab.left;
    float curY = ab.top;
    float minW = activeWidget->GetMinSize().width;
    float minH = activeWidget->GetMinSize().height;

    float bestDiffW = SNAP_DIST + 1.0f;
    float snapW = w;
    bool snappedW = false;

    float bestDiffH = SNAP_DIST + 1.0f;
    float snapH = h;
    bool snappedH = false;

    // 1. Snap to other enabled widgets (match width, match height, right align, bottom align)
    for (const auto& other : m_widgets) {
        if (!other || other.get() == activeWidget || !other->IsEnabled()) continue;

        D2D1_RECT_F ob = other->GetBounds();
        float otherW = ob.right - ob.left;
        float otherH = ob.bottom - ob.top;

        // a) Match width of other widget
        float diffW = std::abs(w - otherW);
        if (diffW <= SNAP_DIST && diffW < bestDiffW) {
            bestDiffW = diffW;
            snapW = otherW;
            snappedW = true;
        }

        // b) Align right edge with other widget
        float alignRightW = ob.right - curX;
        if (alignRightW >= minW) {
            float diffAlignR = std::abs((curX + w) - ob.right);
            if (diffAlignR <= SNAP_DIST && diffAlignR < bestDiffW) {
                bestDiffW = diffAlignR;
                snapW = alignRightW;
                snappedW = true;
            }
        }

        // c) Match height of other widget
        float diffH = std::abs(h - otherH);
        if (diffH <= SNAP_DIST && diffH < bestDiffH) {
            bestDiffH = diffH;
            snapH = otherH;
            snappedH = true;
        }

        // d) Align bottom edge with other widget
        float alignBottomH = ob.bottom - curY;
        if (alignBottomH >= minH) {
            float diffAlignB = std::abs((curY + h) - ob.bottom);
            if (diffAlignB <= SNAP_DIST && diffAlignB < bestDiffH) {
                bestDiffH = diffAlignB;
                snapH = alignBottomH;
                snappedH = true;
            }
        }

        // e) Snap bottom edge to widget below it (with 10px gap)
        if (ob.top > curY) {
            float gapBottomH = ob.top - curY - 10.0f;
            if (gapBottomH >= minH) {
                float diffGap = std::abs((curY + h) - (ob.top - 10.0f));
                if (diffGap <= SNAP_DIST && diffGap < bestDiffH) {
                    bestDiffH = diffGap;
                    snapH = gapBottomH;
                    snappedH = true;
                }
            }
        }
    }

    // 2. Snap to standard width presets (200, 220, 260, 300)
    const float presetWidths[] = { 200.0f, 220.0f, 260.0f, 300.0f };
    for (float presetW : presetWidths) {
        float diffPreset = std::abs(w - presetW);
        if (diffPreset <= SNAP_DIST && diffPreset < bestDiffW) {
            bestDiffW = diffPreset;
            snapW = presetW;
            snappedW = true;
        }
    }

    // 3. Snap right edge to screen margin (right - 25px)
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    if (screenW <= 0) screenW = 1920;
    float screenRightMargin = static_cast<float>(screenW) - 25.0f;
    float toScreenMarginW = screenRightMargin - curX;
    if (toScreenMarginW >= minW) {
        float diffMargin = std::abs((curX + w) - screenRightMargin);
        if (diffMargin <= SNAP_DIST && diffMargin < bestDiffW) {
            bestDiffW = diffMargin;
            snapW = toScreenMarginW;
            snappedW = true;
        }
    }

    if (snappedW) w = snapW;
    if (snappedH) h = snapH;

    constexpr float RESIZE_GRID = 8.0f;
    if (!snappedW) w = std::round(w / RESIZE_GRID) * RESIZE_GRID;
    if (!snappedH) h = std::round(h / RESIZE_GRID) * RESIZE_GRID;

    // Enforce proportional scaling when resizing
    float baseW = activeWidget->GetBaseSize().width;
    float baseH = activeWidget->GetBaseSize().height;
    if (baseW > 0.0f && baseH > 0.0f) {
        if (snappedW && !snappedH) {
            h = std::round(w * (baseH / baseW));
        } else if (snappedH && !snappedW) {
            w = std::round(h * (baseW / baseH));
        } else if (!snappedW && !snappedH) {
            h = std::round(w * (baseH / baseW));
        }
    }

    // Clamp to min size
    w = (std::max)(minW, w);
    h = (std::max)(minH, h);
}

void WidgetHostWindow::SyncWidgetBounds(float clockX, float clockY, float clockW, float clockH,
                                        float diskX, float diskY, float diskW, float diskH,
                                        float sysX, float sysY, float sysW, float sysH,
                                        float calX, float calY, float calW, float calH,
                                        float memoX, float memoY, float memoW, float memoH,
                                        float musicX, float musicY, float musicW, float musicH,
                                        float countdownX, float countdownY, float countdownW, float countdownH,
                                        float weatherX, float weatherY, float weatherW, float weatherH,
                                        float pomodoroX, float pomodoroY, float pomodoroW, float pomodoroH,
                                        float almanacX, float almanacY, float almanacW, float almanacH,
                                        float spectrumX, float spectrumY, float spectrumW, float spectrumH,
                                        float notesX, float notesY, float notesW, float notesH,
                                        float momentsX, float momentsY, float momentsW, float momentsH) {
    if (auto* w = FindWidget(L"widget_clock")) { w->SetPosition(clockX, clockY); w->SetSize(clockW, clockH); }
    if (auto* w = FindWidget(L"widget_disk")) { w->SetPosition(diskX, diskY); w->SetSize(diskW, diskH); }
    if (auto* w = FindWidget(L"widget_sysmon")) { w->SetPosition(sysX, sysY); w->SetSize(sysW, sysH); }
    if (auto* w = FindWidget(L"widget_calendar")) { w->SetPosition(calX, calY); w->SetSize(calW, calH); }
    if (auto* w = FindWidget(L"widget_memo")) { w->SetPosition(memoX, memoY); w->SetSize(memoW, memoH); }
    if (auto* w = FindWidget(L"widget_music")) { w->SetPosition(musicX, musicY); w->SetSize(musicW, musicH); }
    if (auto* w = FindWidget(L"widget_countdown")) { w->SetPosition(countdownX, countdownY); w->SetSize(countdownW, countdownH); }
    if (auto* w = FindWidget(L"widget_weather")) { w->SetPosition(weatherX, weatherY); w->SetSize(weatherW, weatherH); }
    if (auto* w = FindWidget(L"widget_pomodoro")) { w->SetPosition(pomodoroX, pomodoroY); w->SetSize(pomodoroW, pomodoroH); }
    if (auto* w = FindWidget(L"widget_almanac")) { w->SetPosition(almanacX, almanacY); w->SetSize(almanacW, almanacH); }
    if (auto* w = FindWidget(L"widget_spectrum")) { w->SetPosition(spectrumX, spectrumY); w->SetSize(spectrumW, spectrumH); }
    if (auto* w = FindWidget(L"widget_notes")) { w->SetPosition(notesX, notesY); w->SetSize(notesW, notesH); }
    if (auto* w = FindWidget(L"widget_moments")) { w->SetPosition(momentsX, momentsY); w->SetSize(momentsW, momentsH); }
    UpdateWindowRegion();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void WidgetHostWindow::UpdateWindowRegion() {
    if (!m_hwnd) return;

    HRGN totalRgn = CreateRectRgn(0, 0, 0, 0);
    HRGN blurRgn = CreateRectRgn(0, 0, 0, 0);
    for (const auto& w : m_widgets) {
        if (!w || !w->IsEnabled()) continue;
        D2D1_RECT_F b = w->GetBounds();
        int left = static_cast<int>(std::floor(b.left)) - 4;
        int top = static_cast<int>(std::floor(b.top)) - 4;
        int right = static_cast<int>(std::ceil(b.right)) + 4;
        int bottom = static_cast<int>(std::ceil(b.bottom)) + 4;
        HRGN wr = CreateRectRgn(left, top, right, bottom);
        if (wr) {
            CombineRgn(totalRgn, totalRgn, wr, RGN_OR);
            DeleteObject(wr);
        }
        // 毛玻璃模糊区域按每个小组件卡片的圆角轮廓(16px)合并，圆角外不溢出色块
        HRGN br = CreateRoundRectRgn(
            static_cast<int>(std::floor(b.left)),
            static_cast<int>(std::floor(b.top)),
            static_cast<int>(std::ceil(b.right)) + 1,
            static_cast<int>(std::ceil(b.bottom)) + 1,
            32, 32);
        if (br) {
            CombineRgn(blurRgn, blurRgn, br, RGN_OR);
            DeleteObject(br);
        }
    }

    SetWindowRgn(m_hwnd, totalRgn, TRUE);
    Core::ApplyBlurRegion(m_hwnd, blurRgn);
}

} // namespace Widgets
