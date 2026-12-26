#pragma once
#include "IWidget.h"
#include <functional>

namespace Widgets {

// 番茄钟状态（可持久化）
struct PomodoroState {
    int mode = 0;          // 0 专注, 1 短休息, 2 长休息
    int remainSec = 25 * 60;
    int completed = 0;     // 已完成的专注轮次
    bool running = false;
};

class PomodoroWidget : public IWidget {
public:
    PomodoroWidget(float x = 40.0f, float y = 700.0f, float width = 240.0f, float height = 200.0f);
    ~PomodoroWidget() override;

    std::wstring GetId() const override { return L"widget_pomodoro"; }
    std::wstring GetName() const override { return L"番茄钟组件"; }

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

    void SetState(const PomodoroState& s) { m_state = s; }
    const PomodoroState& GetState() const { return m_state; }
    void SetOnChanged(std::function<void(const PomodoroState&)> cb) { m_onChanged = cb; }

private:
    static int ModeSeconds(int mode);
    void NotifyChanged();
    void HitTest(int x, int y); // 更新 hover
    void ResetToMode(int mode);

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    float m_tickAcc;
    PomodoroState m_state;
    std::function<void(const PomodoroState&)> m_onChanged;

    int m_mouseX, m_mouseY;
    int m_hoverBtn; // 0 play/pause, 1 reset, 2 focus, 3 short, 4 long

    D2D1_COLOR_F m_bg, m_border, m_accent;
    ID2D1SolidColorBrush* m_pBg;
    ID2D1SolidColorBrush* m_pBorder;
    ID2D1SolidColorBrush* m_pAccent;
    ID2D1SolidColorBrush* m_pText;
    ID2D1SolidColorBrush* m_pSub;
    ID2D1SolidColorBrush* m_pTrack;
    ID2D1SolidColorBrush* m_pHover;
    IDWriteTextFormat* m_pTitleFmt;
    IDWriteTextFormat* m_pTimeFmt;
    IDWriteTextFormat* m_pTabFmt;
    IDWriteTextFormat* m_pSubFmt;
};

} // namespace Widgets
