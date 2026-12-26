#include "NotesWidget.h"
#include "../core/InputBox.h"
#include <algorithm>

namespace Widgets {

NotesWidget::NotesWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(240.0f), m_baseHeight(180.0f), m_minWidth(160.0f), m_minHeight(100.0f)
    , m_enabled(true), m_hover(false), m_notifyTimer(0.0f)
    , m_bg(D2D1::ColorF(0.99f, 0.93f, 0.62f, 0.92f))
    , m_border(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.35f))
    , m_accent(D2D1::ColorF(0.75f, 0.55f, 0.12f, 1.0f))
    , m_pBg(nullptr), m_pBorder(nullptr), m_pAccent(nullptr), m_pText(nullptr), m_pHint(nullptr)
    , m_pTitleFmt(nullptr), m_pBodyFmt(nullptr) {
}

NotesWidget::~NotesWidget() {
    if (m_pBodyFmt) m_pBodyFmt->Release();
    if (m_pTitleFmt) m_pTitleFmt->Release();
    if (m_pHint) m_pHint->Release();
    if (m_pText) m_pText->Release();
    if (m_pAccent) m_pAccent->Release();
    if (m_pBorder) m_pBorder->Release();
    if (m_pBg) m_pBg->Release();
}

void NotesWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    // 便签保持暖黄色纸张质感，但边框/强调色跟随主题
    m_border = border; m_accent = accent;
    if (m_pBorder) m_pBorder->SetColor(border);
    if (m_pAccent) m_pAccent->SetColor(D2D1::ColorF(0.75f, 0.55f, 0.12f, 1.0f));
}

void NotesWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(m_bg, &m_pBg);
        pRT->CreateSolidColorBrush(m_border, &m_pBorder);
        pRT->CreateSolidColorBrush(m_accent, &m_pAccent);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.22f, 0.18f, 0.08f, 0.95f), &m_pText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.45f, 0.38f, 0.18f, 0.65f), &m_pHint);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-CN", &m_pTitleFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-CN", &m_pBodyFmt);
        if (m_pBodyFmt) {
            m_pBodyFmt->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        }
    }
    ApplyTheme(m_bg, m_border, m_accent);
}

void NotesWidget::OpenEdit() {
    std::wstring cur = m_text;
    if (Core::ShowInputBox(nullptr, L"编辑桌面便签", L"输入便签内容（用 | 分隔多行）：", cur)) {
        // 将 | 转换为换行
        std::wstring normalized;
        for (wchar_t c : cur) normalized += (c == L'|') ? L'\n' : c;
        m_text = normalized;
        if (m_onChanged) m_onChanged(m_text);
    }
}

bool NotesWidget::OnUpdate(float deltaTime) {
    if (m_notifyTimer > 0.0f) m_notifyTimer -= deltaTime;
    return false;
}

void NotesWidget::OnMouseEvent(const MouseEvent& evt) {
    if (evt.type == MouseEvent::Type::Move) {
        m_hover = (evt.x >= 0 && evt.x <= (int)m_width && evt.y >= 0 && evt.y <= (int)m_height);
    } else if (evt.type == MouseEvent::Type::Leave) {
        m_hover = false;
    } else if (evt.type == MouseEvent::Type::LeftUp) {
        // 单击即编辑（便签交互简单直接）
        OpenEdit();
    }
}

void NotesWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!pRT || !m_pBg) return;
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height), 10.0f, 10.0f);
    pRT->FillRoundedRectangle(card, m_pBg);
    pRT->DrawRoundedRectangle(card, m_pBorder, 1.0f);

    // 顶部胶条
    pRT->FillRectangle(D2D1::RectF(m_x + m_width / 2.0f - 26.0f, m_y, m_x + m_width / 2.0f + 26.0f, m_y + 10.0f), m_pAccent);

    pRT->DrawTextW(L"便签", 2, m_pTitleFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 12.0f, m_x + m_width - 14.0f, m_y + 32.0f), m_pAccent);

    if (m_text.empty()) {
        pRT->DrawTextW(L"双击编辑...", 7, m_pBodyFmt,
            D2D1::RectF(m_x + 14.0f, m_y + 40.0f, m_x + m_width - 14.0f, m_y + m_height - 10.0f), m_pHint);
    } else {
        pRT->DrawTextW(m_text.c_str(), static_cast<UINT32>(m_text.length()), m_pBodyFmt,
            D2D1::RectF(m_x + 14.0f, m_y + 38.0f, m_x + m_width - 14.0f, m_y + m_height - 10.0f), m_pText);
    }
}

} // namespace Widgets
