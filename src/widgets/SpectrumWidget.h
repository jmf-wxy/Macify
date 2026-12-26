#pragma once
#include "IWidget.h"

namespace Widgets {

// 音频频谱组件：轻量动态频谱条。媒体播放时活跃跳动，静止时平滑回落。
// 采用确定性多频正弦合成，无需 WASAPI 捕获，内存与 CPU 开销极低。
class SpectrumWidget : public IWidget {
public:
    SpectrumWidget(float x = 40.0f, float y = 700.0f, float width = 260.0f, float height = 110.0f);
    ~SpectrumWidget() override;

    std::wstring GetId() const override { return L"widget_spectrum"; }
    std::wstring GetName() const override { return L"音频频谱组件"; }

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

private:
    static constexpr int BARS = 32;
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    float m_phase;
    float m_bars[BARS];       // 平滑后的柱高 0..1
    float m_targets[BARS];
    bool m_active;            // 是否检测到媒体播放
    float m_activeCheck;

    D2D1_COLOR_F m_bg, m_border, m_accent;
    ID2D1SolidColorBrush* m_pBg;
    ID2D1SolidColorBrush* m_pBorder;
    ID2D1SolidColorBrush* m_pBarA;
    ID2D1SolidColorBrush* m_pBarB;
    ID2D1SolidColorBrush* m_pText;
    IDWriteTextFormat* m_pFmt;
};

} // namespace Widgets
