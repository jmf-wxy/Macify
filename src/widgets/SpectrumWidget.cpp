#include "SpectrumWidget.h"
#include "../core/MediaController.h"
#include <cmath>
#include <algorithm>

namespace Widgets {

SpectrumWidget::SpectrumWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(260.0f), m_baseHeight(110.0f), m_minWidth(180.0f), m_minHeight(80.0f)
    , m_enabled(true), m_phase(0.0f), m_active(false), m_activeCheck(0.0f)
    , m_bg(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.72f))
    , m_border(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f))
    , m_accent(D2D1::ColorF(0.31f, 0.52f, 1.0f, 1.0f))
    , m_pBg(nullptr), m_pBorder(nullptr), m_pBarA(nullptr), m_pBarB(nullptr)
    , m_pText(nullptr), m_pFmt(nullptr) {
    for (int i = 0; i < BARS; ++i) { m_bars[i] = 0.0f; m_targets[i] = 0.0f; }
}

SpectrumWidget::~SpectrumWidget() {
    if (m_pFmt) m_pFmt->Release();
    if (m_pText) m_pText->Release();
    if (m_pBarB) m_pBarB->Release();
    if (m_pBarA) m_pBarA->Release();
    if (m_pBorder) m_pBorder->Release();
    if (m_pBg) m_pBg->Release();
}

void SpectrumWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_bg = bg; m_border = border; m_accent = accent;
    if (m_pBg) m_pBg->SetColor(bg);
    if (m_pBorder) m_pBorder->SetColor(border);
    if (m_pBarA) m_pBarA->SetColor(accent);
    // 渐变另一端：偏紫/粉
    if (m_pBarB) m_pBarB->SetColor(D2D1::ColorF(
        std::min(1.0f, accent.r + 0.35f), accent.g * 0.6f, std::min(1.0f, accent.b + 0.25f), 1.0f));
}

void SpectrumWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(m_bg, &m_pBg);
        pRT->CreateSolidColorBrush(m_border, &m_pBorder);
        pRT->CreateSolidColorBrush(m_accent, &m_pBarA);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.85f, 0.35f, 0.95f, 1.0f), &m_pBarB);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pText);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pFmt);
    }
    ApplyTheme(m_bg, m_border, m_accent);
}

bool SpectrumWidget::OnUpdate(float deltaTime) {
    if (!m_enabled) return false;
    m_phase += deltaTime;
    m_activeCheck += deltaTime;
    if (m_activeCheck >= 1.0f) {
        m_activeCheck = 0.0f;
        m_active = Core::MediaController::Instance().IsMediaAppForeground();
    }

    // 多频正弦合成目标高度
    for (int i = 0; i < BARS; ++i) {
        float f = static_cast<float>(i) / BARS;
        float base = m_active ? 0.55f : 0.06f;
        float v = std::sin(m_phase * (2.2f + f * 3.0f) + i * 0.7f) * 0.25f
                + std::sin(m_phase * (4.7f + f) + i * 1.3f) * 0.15f
                + std::sin(m_phase * 1.1f + i * 0.2f) * 0.12f;
        // 中间频段能量更高（钟形包络）
        float envelope = 0.55f + 0.45f * std::sin(f * 3.14159f);
        m_targets[i] = std::clamp(base + v * envelope + 0.15f, 0.04f, 1.0f);
        // 平滑
        m_bars[i] += (m_targets[i] - m_bars[i]) * std::clamp(deltaTime * 10.0f, 0.0f, 1.0f);
    }
    return true;
}

void SpectrumWidget::OnMouseEvent(const MouseEvent&) {}

void SpectrumWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!pRT || !m_pBg) return;
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height), 16.0f, 16.0f);
    pRT->FillRoundedRectangle(card, m_pBg);
    pRT->DrawRoundedRectangle(card, m_pBorder, 1.0f);

    pRT->DrawTextW(L"音频频谱", 4, m_pFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 8.0f, m_x + m_width - 14.0f, m_y + 26.0f), m_pText);

    float top = m_y + 30.0f;
    float bottom = m_y + m_height - 10.0f;
    float maxH = bottom - top;
    float pad = 12.0f;
    float areaW = m_width - pad * 2.0f;
    float slot = areaW / BARS;
    float barW = slot * 0.62f;

    for (int i = 0; i < BARS; ++i) {
        float h = std::max(2.0f, m_bars[i] * maxH);
        D2D1_RECT_F r = D2D1::RectF(
            m_x + pad + i * slot + (slot - barW) / 2.0f,
            bottom - h,
            m_x + pad + i * slot + (slot - barW) / 2.0f + barW,
            bottom);
        D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, std::min(barW / 2.0f, 3.0f), std::min(barW / 2.0f, 3.0f));
        pRT->FillRoundedRectangle(rr, i % 2 ? m_pBarB : m_pBarA);
    }
}

} // namespace Widgets
