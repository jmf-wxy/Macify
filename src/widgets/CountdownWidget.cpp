#include "CountdownWidget.h"
#include <algorithm>
#include <cwchar>
#include <cmath>
#include <cstdlib>

namespace Widgets {

namespace {
// 计算两个 SYSTEMTIME（仅日期）之间相差的天数（b - a），使用 UTC 序列化避免 DST 影响
long long DateDiffDays(const SYSTEMTIME& a, const SYSTEMTIME& b) {
    SYSTEMTIME sa = a; sa.wHour = 0; sa.wMinute = 0; sa.wSecond = 0; sa.wMilliseconds = 0;
    SYSTEMTIME sb = b; sb.wHour = 0; sb.wMinute = 0; sb.wSecond = 0; sb.wMilliseconds = 0;
    FILETIME fa = {}, fb = {};
    SystemTimeToFileTime(&sa, &fa);
    SystemTimeToFileTime(&sb, &fb);
    ULARGE_INTEGER ua, ub;
    ua.LowPart = fa.dwLowDateTime; ua.HighPart = fa.dwHighDateTime;
    ub.LowPart = fb.dwLowDateTime; ub.HighPart = fb.dwHighDateTime;
    return static_cast<long long>((ub.QuadPart - ua.QuadPart) / 864000000000ULL);
}
} // namespace

CountdownWidget::CountdownWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(220.0f), m_baseHeight(150.0f)
    , m_minWidth(180.0f), m_minHeight(110.0f)
    , m_enabled(true), m_timerAccumulator(60.0f), m_scroll(0)
    , m_pBrushBg(nullptr), m_pBrushBorder(nullptr), m_pBrushText(nullptr)
    , m_pBrushSubText(nullptr), m_pBrushAccent(nullptr), m_pBrushPast(nullptr)
    , m_pHeaderFormat(nullptr), m_pTitleFormat(nullptr), m_pDaysFormat(nullptr) {
    if (m_width <= 0) m_width = m_baseWidth;
    if (m_height <= 0) m_height = m_baseHeight;
}

CountdownWidget::~CountdownWidget() {
    if (m_pDaysFormat) m_pDaysFormat->Release();
    if (m_pTitleFormat) m_pTitleFormat->Release();
    if (m_pHeaderFormat) m_pHeaderFormat->Release();
    if (m_pBrushPast) m_pBrushPast->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushSubText) m_pBrushSubText->Release();
    if (m_pBrushText) m_pBrushText->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

int CountdownWidget::DaysUntil(const std::wstring& date, int& outSign) {
    outSign = 0;
    if (date.size() < 10) return 0;
    int yy, mm, dd;
    if (swscanf(date.c_str(), L"%d-%d-%d", &yy, &mm, &dd) != 3) return 0;
    SYSTEMTIME today = {}; GetLocalTime(&today);
    SYSTEMTIME target = {}; target.wYear = (WORD)yy; target.wMonth = (WORD)mm; target.wDay = (WORD)dd;
    long long diff = DateDiffDays(today, target);
    outSign = (diff < 0) ? -1 : (diff > 0 ? 1 : 0);
    return static_cast<int>(std::llabs(diff));
}

void CountdownWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(accent);
}

void CountdownWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.74f), &m_pBrushBg);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f), &m_pBrushBorder);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.96f, 0.99f, 0.96f), &m_pBrushText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pBrushSubText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.00f, 0.50f, 1.0f, 0.96f), &m_pBrushAccent);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.98f, 0.55f, 0.40f, 0.90f), &m_pBrushPast);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"zh-CN", &m_pHeaderFormat);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"zh-CN", &m_pTitleFormat);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20.0f, L"zh-CN", &m_pDaysFormat);
        if (m_pDaysFormat) m_pDaysFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    ComputeRows();
}

void CountdownWidget::ComputeRows() {
    m_rowTitle.clear(); m_rowDays.clear(); m_rowSign.clear();
    struct Item { std::wstring title; int days; int sign; };
    std::vector<Item> sorted;
    for (const auto& it : m_items) {
        if (it.title.empty()) continue;
        int sign = 0; int days = DaysUntil(it.date, sign);
        sorted.push_back({ it.title, days, sign });
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const Item& a, const Item& b) {
        if (a.sign != b.sign) return a.sign > b.sign; // 未来优先
        return a.days < b.days;
    });
    for (const auto& it : sorted) {
        wchar_t buf[32];
        if (it.sign == 0) swprintf_s(buf, L"就是今天");
        else if (it.sign > 0) swprintf_s(buf, L"%d 天", it.days);
        else swprintf_s(buf, L"已过 %d 天", it.days);
        m_rowTitle.push_back(it.title);
        m_rowDays.push_back(buf);
        m_rowSign.push_back(it.sign);
    }
    if (m_scroll < 0) m_scroll = 0;
    if (m_scroll >= (int)m_rowTitle.size()) m_scroll = 0;
}

std::vector<CountdownEvent> CountdownWidget::GetIslandEvents() const {
    std::vector<CountdownEvent> out;
    for (const auto& it : m_items) if (it.showOnIsland && !it.title.empty()) out.push_back(it);
    return out;
}

bool CountdownWidget::OnUpdate(float deltaTime) {
    m_timerAccumulator += deltaTime;
    if (m_timerAccumulator >= 60.0f) {
        m_timerAccumulator = 0.0f;
        ComputeRows();
        return true;
    }
    return false;
}

void CountdownWidget::OnRender(ID2D1RenderTarget* pRT) {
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

    const wchar_t* header = L"⏳ 倒数日 · 纪念日";
    if (m_pHeaderFormat && m_pBrushText)
        pRT->DrawTextW(header, (UINT32)wcslen(header), m_pHeaderFormat,
            D2D1::RectF(m_x + 12, m_y + 8, m_x + vw - 12, m_y + 28), m_pBrushText);

    if (m_rowTitle.empty()) {
        const wchar_t* empty = L"暂无事件 · 右键菜单添加";
        if (m_pTitleFormat && m_pBrushSubText)
            pRT->DrawTextW(empty, (UINT32)wcslen(empty), m_pTitleFormat,
                D2D1::RectF(m_x + 12, m_y + 50, m_x + vw - 12, m_y + 74), m_pBrushSubText);
        pRT->SetTransform(oldTrans);
        return;
    }

    const int maxRows = 3;
    float rowTop = m_y + 34.0f;
    float rowH = (vh - 44.0f) / maxRows;
    int count = (int)m_rowTitle.size();
    for (int r = 0; r < maxRows && (m_scroll + r) < count; ++r) {
        int idx = m_scroll + r;
        float y0 = rowTop + r * rowH;
        if (m_pTitleFormat && m_pBrushText)
            pRT->DrawTextW(m_rowTitle[idx].c_str(), (UINT32)m_rowTitle[idx].length(), m_pTitleFormat,
                D2D1::RectF(m_x + 12, y0, m_x + vw - 78, y0 + rowH), m_pBrushText);
        ID2D1SolidColorBrush* b = (m_rowSign[idx] >= 0) ? m_pBrushAccent : m_pBrushPast;
        if (m_pDaysFormat && b)
            pRT->DrawTextW(m_rowDays[idx].c_str(), (UINT32)m_rowDays[idx].length(), m_pDaysFormat,
                D2D1::RectF(m_x + vw - 112, y0, m_x + vw - 12, y0 + rowH), b);
    }
    pRT->SetTransform(oldTrans);
}

void CountdownWidget::OnMouseEvent(const MouseEvent& evt) {
    if (evt.type == MouseEvent::Type::LeftUp) {
        if (!m_rowTitle.empty()) {
            m_scroll = (m_scroll + 1) % (int)m_rowTitle.size();
        }
    } else if (evt.type == MouseEvent::Type::RightClick) {
        // 右键循环切换滚动位置，交由主程序的编辑通道处理更完整；此处仅提示
    }
}

} // namespace Widgets
