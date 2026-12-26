#include "PomodoroWidget.h"
#include <algorithm>
#include <cwchar>

namespace Widgets {

PomodoroWidget::PomodoroWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(240.0f), m_baseHeight(200.0f), m_minWidth(180.0f), m_minHeight(160.0f)
    , m_enabled(true), m_tickAcc(0.0f)
    , m_mouseX(-1), m_mouseY(-1), m_hoverBtn(-1)
    , m_bg(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.72f))
    , m_border(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f))
    , m_accent(D2D1::ColorF(1.0f, 0.32f, 0.30f, 1.0f))
    , m_pBg(nullptr), m_pBorder(nullptr), m_pAccent(nullptr), m_pText(nullptr)
    , m_pSub(nullptr), m_pTrack(nullptr), m_pHover(nullptr)
    , m_pTitleFmt(nullptr), m_pTimeFmt(nullptr), m_pTabFmt(nullptr), m_pSubFmt(nullptr) {
}

PomodoroWidget::~PomodoroWidget() {
    if (m_pSubFmt) m_pSubFmt->Release();
    if (m_pTabFmt) m_pTabFmt->Release();
    if (m_pTimeFmt) m_pTimeFmt->Release();
    if (m_pTitleFmt) m_pTitleFmt->Release();
    if (m_pHover) m_pHover->Release();
    if (m_pTrack) m_pTrack->Release();
    if (m_pSub) m_pSub->Release();
    if (m_pText) m_pText->Release();
    if (m_pAccent) m_pAccent->Release();
    if (m_pBorder) m_pBorder->Release();
    if (m_pBg) m_pBg->Release();
}

int PomodoroWidget::ModeSeconds(int mode) {
    if (mode == 1) return 5 * 60;   // 短休息
    if (mode == 2) return 15 * 60;  // 长休息
    return 25 * 60;                 // 专注
}

void PomodoroWidget::ResetToMode(int mode) {
    m_state.mode = mode;
    m_state.remainSec = ModeSeconds(mode);
    m_state.running = false;
    NotifyChanged();
}

void PomodoroWidget::NotifyChanged() {
    if (m_onChanged) m_onChanged(m_state);
}

void PomodoroWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_bg = bg; m_border = border; m_accent = accent;
    if (m_pBg) m_pBg->SetColor(bg);
    if (m_pBorder) m_pBorder->SetColor(border);
    if (m_pAccent) m_pAccent->SetColor(accent);
    // 专注红 / 休息绿
    if (m_pAccent) {
        if (m_state.mode == 0) m_pAccent->SetColor(D2D1::ColorF(1.0f, 0.32f, 0.30f, 1.0f));
        else m_pAccent->SetColor(D2D1::ColorF(0.19f, 0.82f, 0.35f, 1.0f));
    }
}

void PomodoroWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(m_bg, &m_pBg);
        pRT->CreateSolidColorBrush(m_border, &m_pBorder);
        pRT->CreateSolidColorBrush(m_accent, &m_pAccent);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 0.99f, 0.96f), &m_pText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pSub);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.10f), &m_pTrack);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f), &m_pHover);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-CN", &m_pTitleFmt);
        pDWrite->CreateTextFormat(L"Segoe UI Light", nullptr, DWRITE_FONT_WEIGHT_LIGHT, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 32.0f, L"zh-CN", &m_pTimeFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pTabFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 10.0f, L"zh-CN", &m_pSubFmt);
        if (m_pTimeFmt) m_pTimeFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        if (m_pTabFmt) m_pTabFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        if (m_pSubFmt) m_pSubFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    ApplyTheme(m_bg, m_border, m_accent);
}

bool PomodoroWidget::OnUpdate(float deltaTime) {
    if (!m_enabled || !m_state.running) return false;
    m_tickAcc += deltaTime;
    if (m_tickAcc >= 1.0f) {
        int ticks = static_cast<int>(m_tickAcc);
        m_tickAcc -= ticks;
        m_state.remainSec -= ticks;
        if (m_state.remainSec <= 0) {
            // 完成一个阶段：专注->休息，休息->专注
            if (m_state.mode == 0) {
                m_state.completed++;
                ResetToMode(m_state.completed % 4 == 0 ? 2 : 1);
            } else {
                ResetToMode(0);
            }
            MessageBeep(MB_ICONASTERISK);
        }
        NotifyChanged();
        return true;
    }
    return false;
}

void PomodoroWidget::HitTest(int x, int y) {
    m_hoverBtn = -1;
    float cx = m_x + m_width / 2.0f;
    // 中心圆按钮
    float cy = m_y + 100.0f;
    if ((x - cx) * (x - cx) + (y - cy) * (y - cy) < 26 * 26) { m_hoverBtn = 0; return; }
    // 模式标签
    float tabY = m_y + 12.0f;
    if (y >= tabY && y <= tabY + 24.0f) {
        float tw = (m_width - 16.0f) / 3.0f;
        for (int i = 0; i < 3; ++i) {
            float tx = m_x + 8.0f + i * tw;
            if (x >= tx && x <= tx + tw) { m_hoverBtn = 2 + i; return; }
        }
    }
    // 重置按钮（右下）
    if (x >= m_x + m_width - 40.0f && x <= m_x + m_width - 8.0f &&
        y >= m_y + m_height - 28.0f && y <= m_y + m_height - 6.0f) { m_hoverBtn = 1; return; }
}

void PomodoroWidget::OnMouseEvent(const MouseEvent& evt) {
    if (evt.type == MouseEvent::Type::Move) {
        m_mouseX = evt.x; m_mouseY = evt.y; HitTest(evt.x, evt.y);
    } else if (evt.type == MouseEvent::Type::Leave) {
        m_mouseX = m_mouseY = -1; m_hoverBtn = -1;
    } else if (evt.type == MouseEvent::Type::LeftUp) {
        HitTest(evt.x, evt.y);
        if (m_hoverBtn == 0) {
            m_state.running = !m_state.running;
            m_tickAcc = 0.0f;
            NotifyChanged();
        } else if (m_hoverBtn == 1) {
            ResetToMode(m_state.mode);
        } else if (m_hoverBtn >= 2 && m_hoverBtn <= 4) {
            ResetToMode(m_hoverBtn - 2);
        }
    }
}

void PomodoroWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!pRT || !m_pBg) return;

    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height), 16.0f, 16.0f);
    pRT->FillRoundedRectangle(card, m_pBg);
    pRT->DrawRoundedRectangle(card, m_pBorder, 1.0f);

    // 标题
    const wchar_t* modeName[] = { L"专注", L"短休息", L"长休息" };
    pRT->DrawTextW(L"番茄钟", 3, m_pSubFmt,
        D2D1::RectF(m_x, m_y + 40.0f, m_x + m_width, m_y + 58.0f), m_pSub);

    // 模式标签
    float tw = (m_width - 16.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        float tx = m_x + 8.0f + i * tw;
        D2D1_RECT_F tr = D2D1::RectF(tx, m_y + 12.0f, tx + tw, m_y + 36.0f);
        if (m_state.mode == i) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(tr, 8.0f, 8.0f);
            pRT->FillRoundedRectangle(rr, m_pAccent);
        } else if (m_hoverBtn == 2 + i) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(tr, 8.0f, 8.0f);
            pRT->FillRoundedRectangle(rr, m_pHover);
        }
        pRT->DrawTextW(modeName[i], static_cast<UINT32>(wcslen(modeName[i])), m_pTabFmt, tr,
            (m_state.mode == i) ? m_pText : m_pSub);
    }

    // 时间
    int t = std::max(0, m_state.remainSec);
    wchar_t buf[16];
    swprintf_s(buf, L"%02d:%02d", t / 60, t % 60);
    pRT->DrawTextW(buf, static_cast<UINT32>(wcslen(buf)), m_pTimeFmt,
        D2D1::RectF(m_x, m_y + 62.0f, m_x + m_width, m_y + 104.0f), m_pText);

    // 中心圆按钮（播放/暂停）
    float cx = m_x + m_width / 2.0f, cy = m_y + 128.0f;
    pRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 22.0f, 22.0f), m_pAccent);
    if (m_hoverBtn == 0) pRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 22.0f, 22.0f), m_pHover);
    // 播放三角 / 暂停双竖条
    if (m_state.running) {
        pRT->FillRectangle(D2D1::RectF(cx - 6, cy - 8, cx - 2, cy + 8), m_pText);
        pRT->FillRectangle(D2D1::RectF(cx + 2, cy - 8, cx + 6, cy + 8), m_pText);
    } else {
        // D2D 无直接多边形填充，用逐行细矩形近似三角形（播放键）
        for (int yy = -8; yy <= 8; ++yy) {
            float half = 9.0f * (1.0f - (yy + 9) / 18.0f);
            pRT->FillRectangle(D2D1::RectF(cx - 4, cy + yy, cx - 4 + half, cy + yy + 1.0f), m_pText);
        }
    }

    // 已完成轮次 + 重置按钮
    wchar_t done[24];
    swprintf_s(done, L"已完成 %d 轮", m_state.completed);
    pRT->DrawTextW(done, static_cast<UINT32>(wcslen(done)), m_pSubFmt,
        D2D1::RectF(m_x + 8.0f, m_y + m_height - 28.0f, m_x + m_width - 48.0f, m_y + m_height - 6.0f), m_pSub);
    D2D1_RECT_F rst = D2D1::RectF(m_x + m_width - 40.0f, m_y + m_height - 28.0f, m_x + m_width - 8.0f, m_y + m_height - 6.0f);
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(rst, 8.0f, 8.0f);
    pRT->FillRoundedRectangle(rr, (m_hoverBtn == 1) ? m_pHover : m_pTrack);
    pRT->DrawTextW(L"↺", 1, m_pTabFmt, rst, m_pSub);
}

} // namespace Widgets
