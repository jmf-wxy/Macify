#include "MusicWidget.h"
#include "../core/MediaController.h"
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace Widgets {

MusicWidget::MusicWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(260.0f), m_baseHeight(120.0f)
    , m_minWidth(210.0f), m_minHeight(96.0f)
    , m_enabled(true), m_timerAccumulator(1.0f), m_hoverBtn(-1), m_pulse(0.0f)
    , m_title(L"未在播放")
    , m_pBrushBg(nullptr), m_pBrushBorder(nullptr), m_pBrushText(nullptr)
    , m_pBrushSubText(nullptr), m_pBrushAccent(nullptr), m_pBrushBtnHover(nullptr)
    , m_pHeaderFormat(nullptr), m_pTitleFormat(nullptr), m_pIconFormat(nullptr) {
    if (m_width <= 0) m_width = m_baseWidth;
    if (m_height <= 0) m_height = m_baseHeight;
}

MusicWidget::~MusicWidget() {
    if (m_pIconFormat) m_pIconFormat->Release();
    if (m_pTitleFormat) m_pTitleFormat->Release();
    if (m_pHeaderFormat) m_pHeaderFormat->Release();
    if (m_pBrushBtnHover) m_pBrushBtnHover->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushSubText) m_pBrushSubText->Release();
    if (m_pBrushText) m_pBrushText->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

void MusicWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(accent);
}

void MusicWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.76f), &m_pBrushBg);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f), &m_pBrushBorder);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.97f, 0.97f, 0.99f, 0.97f), &m_pBrushText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pBrushSubText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.00f, 0.50f, 1.0f, 0.96f), &m_pBrushAccent);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f), &m_pBrushBtnHover);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI Emoji", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pHeaderFormat);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-CN", &m_pTitleFormat);
        pDWrite->CreateTextFormat(L"Segoe UI Symbol", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"zh-CN", &m_pIconFormat);
        if (m_pIconFormat) {
            m_pIconFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_pIconFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}

bool MusicWidget::OnUpdate(float deltaTime) {
    m_pulse += deltaTime;
    m_timerAccumulator += deltaTime;
    if (m_timerAccumulator >= 1.0f) {
        m_timerAccumulator = 0.0f;
        std::wstring t = Core::MediaController::Instance().GetNowPlayingTitle();
        if (!t.empty() && t != m_title) {
            m_title = t;
            return true;
        } else if (t.empty() && m_title != L"未在播放") {
            m_title = L"未在播放";
            return true;
        }
    }
    return false;
}

void MusicWidget::HitTest(int x, int y, int& btn) const {
    btn = -1;
    // 按钮区域按虚拟坐标（base 260x120），排序：上一首、播放/暂停、下一首，位于底部中间
    float scaleX = m_baseWidth > 0 ? m_width / m_baseWidth : 1.0f;
    float scaleY = m_baseHeight > 0 ? m_height / m_baseHeight : 1.0f;
    float scale = (std::min)(scaleX, scaleY);
    if (scale <= 0.01f) scale = 1.0f;
    float lx = (x - m_x) / scale;
    float ly = (y - m_y) / scale;
    const float centers[3] = { 92.0f, 130.0f, 168.0f };
    float cy = 92.0f;
    if (ly >= cy - 18.0f && ly <= cy + 18.0f) {
        for (int i = 0; i < 3; ++i) {
            if (lx >= centers[i] - 17.0f && lx <= centers[i] + 17.0f) { btn = i; return; }
        }
    }
}

void MusicWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!m_enabled || !pRT) return;
    D2D1_MATRIX_3X2_F oldTrans;
    pRT->GetTransform(&oldTrans);
    float scaleX = m_baseWidth > 0 ? m_width / m_baseWidth : 1.0f;
    float scaleY = m_baseHeight > 0 ? m_height / m_baseHeight : 1.0f;
    float scale = (std::min)(scaleX, scaleY);
    if (scale <= 0.01f) scale = 1.0f;
    pRT->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(m_x, m_y)) * oldTrans);
    float vw = m_width / scale, vh = m_height / scale;

    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(D2D1::RectF(m_x, m_y, m_x + vw, m_y + vh), 16.0f, 16.0f);
    if (m_pBrushBg) pRT->FillRoundedRectangle(card, m_pBrushBg);
    if (m_pBrushBorder) pRT->DrawRoundedRectangle(card, m_pBrushBorder, 1.2f);

    // Header with equalizer bars
    if (m_pHeaderFormat && m_pBrushSubText) {
        const wchar_t* head = L"🎵  系统媒体";
        pRT->DrawTextW(head, (UINT32)wcslen(head), m_pHeaderFormat,
            D2D1::RectF(m_x + 12, m_y + 7, m_x + vw - 12, m_y + 24), m_pBrushSubText);
    }

    // Title (single line, ellipsized by D2D)
    if (m_pTitleFormat && m_pBrushText) {
        pRT->DrawTextW(m_title.c_str(), (UINT32)m_title.length(), m_pTitleFormat,
            D2D1::RectF(m_x + 12, m_y + 28, m_x + vw - 12, m_y + 54), m_pBrushText);
    }

    // Control buttons
    const float centers[3] = { 92.0f, 130.0f, 168.0f };
    const wchar_t* icons[3] = { L"⏮", L"⏯", L"⏭" };
    float cy = 92.0f;
    for (int i = 0; i < 3; ++i) {
        D2D1_RECT_F r = D2D1::RectF(m_x + centers[i] - 17, m_y + cy - 17, m_x + centers[i] + 17, m_y + cy + 17);
        D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 17.0f, 17.0f);
        ID2D1SolidColorBrush* brush = (i == 1) ? m_pBrushAccent :
            ((m_hoverBtn == i) ? m_pBrushBtnHover : nullptr);
        if (brush) pRT->FillRoundedRectangle(rr, brush);
        if (m_pIconFormat) {
            ID2D1SolidColorBrush* fg = (i == 1) ? m_pBrushText : m_pBrushSubText;
            pRT->DrawTextW(icons[i], (UINT32)wcslen(icons[i]), m_pIconFormat, r, fg);
        }
    }
    pRT->SetTransform(oldTrans);
}

void MusicWidget::OnMouseEvent(const MouseEvent& evt) {
    if (evt.type == MouseEvent::Type::Move) {
        int btn = -1; HitTest(evt.x, evt.y, btn);
        if (btn != m_hoverBtn) m_hoverBtn = btn;
    } else if (evt.type == MouseEvent::Type::Leave) {
        m_hoverBtn = -1;
    } else if (evt.type == MouseEvent::Type::LeftUp) {
        int btn = -1; HitTest(evt.x, evt.y, btn);
        if (btn == 0) Core::MediaController::Instance().Prev();
        else if (btn == 1) Core::MediaController::Instance().PlayPause();
        else if (btn == 2) Core::MediaController::Instance().Next();
    }
}

} // namespace Widgets
