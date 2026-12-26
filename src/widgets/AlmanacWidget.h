#pragma once
#include "IWidget.h"

namespace Widgets {

struct LunarDate {
    int year = 2026;
    int month = 1;
    int day = 1;
    bool leap = false;
    std::wstring ganZhiYear; // 干支纪年，如 丙午
    std::wstring zodiac;     // 生肖，如 马
    std::wstring solarTerm;  // 节气（若当日为节气）
    std::wstring yi;         // 宜
    std::wstring ji;         // 忌
};

class AlmanacWidget : public IWidget {
public:
    AlmanacWidget(float x = 40.0f, float y = 700.0f, float width = 240.0f, float height = 170.0f);
    ~AlmanacWidget() override;

    std::wstring GetId() const override { return L"widget_almanac"; }
    std::wstring GetName() const override { return L"黄历组件"; }

    void OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) override;
    bool OnUpdate(float deltaTime) override;
    void OnRender(ID2D1RenderTarget* pRT) override;
    void OnMouseEvent(const MouseEvent& evt) override;

    D2D1_RECT_F GetBounds() const override { return D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height); }
    void SetPosition(float x, float y) override { m_x = x; m_y = y; }
    void SetSize(float width, float height) override { m_width = width; m_height = height; }
    D2D1_SIZE_F GetSize() const override { return D2D1::SizeF(m_width, m_height); }
    D2D1_SIZE_F GetBaseSize() const override { return D2D1::SizeF(m_baseWidth, m_baseHeight); }
    D2D1_SIZE_F GetMinSize() const override { return D2D1::SizeF(m_minWidth, m_minHeight); }

    bool IsEnabled() const override { return m_enabled; }
    void SetEnabled(bool enable) override { m_enabled = enable; }
    void ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) override;

    // 公历转农历（静态工具，供灵动岛等复用）
    static LunarDate SolarToLunar(int year, int month, int day);

private:
    void Refresh();

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    float m_tickAcc;
    int m_lastDay;
    LunarDate m_lunar;

    D2D1_COLOR_F m_bg, m_border, m_accent;
    ID2D1SolidColorBrush* m_pBg;
    ID2D1SolidColorBrush* m_pBorder;
    ID2D1SolidColorBrush* m_pAccent;
    ID2D1SolidColorBrush* m_pText;
    ID2D1SolidColorBrush* m_pSub;
    ID2D1SolidColorBrush* m_pRed;
    IDWriteTextFormat* m_pTitleFmt;
    IDWriteTextFormat* m_pBigFmt;
    IDWriteTextFormat* m_pInfoFmt;
    IDWriteTextFormat* m_pSmallFmt;
};

} // namespace Widgets
