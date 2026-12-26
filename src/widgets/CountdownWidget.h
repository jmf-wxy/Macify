#pragma once
#include "IWidget.h"
#include <vector>
#include <functional>

namespace Widgets {

// 一个倒数日/纪念日事件。date 格式 YYYY-MM-DD。
struct CountdownEvent {
    std::wstring title;
    std::wstring date;
    bool showOnIsland = false; // 是否在灵动岛轮播显示
};

class CountdownWidget : public IWidget {
public:
    CountdownWidget(float x = 40.0f, float y = 700.0f, float width = 220.0f, float height = 150.0f);
    ~CountdownWidget() override;

    std::wstring GetId() const override { return L"widget_countdown"; }
    std::wstring GetName() const override { return L"倒数日小组件"; }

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

    void SetItems(const std::vector<CountdownEvent>& items) { m_items = items; m_scroll = 0; }
    const std::vector<CountdownEvent>& GetItems() const { return m_items; }
    void SetOnChanged(std::function<void(const std::vector<CountdownEvent>&)> cb) { m_onChanged = cb; }

    // 供灵动岛读取：返回按天数排序后的事件快照
    std::vector<CountdownEvent> GetIslandEvents() const;

    static int DaysUntil(const std::wstring& date, int& outSign); // 返回绝对天数，outSign: -1 已过, 0 今天, 1 未来

private:
    void ComputeRows();

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    float m_timerAccumulator;
    int m_scroll; // 当前展示的事件起始索引
    std::vector<CountdownEvent> m_items;
    std::vector<std::wstring> m_rowTitle;
    std::vector<std::wstring> m_rowDays;
    std::vector<int> m_rowSign;
    std::function<void(const std::vector<CountdownEvent>&)> m_onChanged;

    ID2D1SolidColorBrush* m_pBrushBg;
    ID2D1SolidColorBrush* m_pBrushBorder;
    ID2D1SolidColorBrush* m_pBrushText;
    ID2D1SolidColorBrush* m_pBrushSubText;
    ID2D1SolidColorBrush* m_pBrushAccent;
    ID2D1SolidColorBrush* m_pBrushPast;
    IDWriteTextFormat* m_pHeaderFormat;
    IDWriteTextFormat* m_pTitleFormat;
    IDWriteTextFormat* m_pDaysFormat;
};

} // namespace Widgets
