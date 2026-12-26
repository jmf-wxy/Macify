#pragma once
#include "IWidget.h"
#include <functional>

namespace Widgets {

// 桌面便签组件：多行文本，双击编辑（弹出输入框），支持设为便签顶部标题色。
class NotesWidget : public IWidget {
public:
    NotesWidget(float x = 40.0f, float y = 700.0f, float width = 240.0f, float height = 180.0f);
    ~NotesWidget() override;

    std::wstring GetId() const override { return L"widget_notes"; }
    std::wstring GetName() const override { return L"桌面便签组件"; }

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

    void SetText(const std::wstring& text) { m_text = text; }
    const std::wstring& GetText() const { return m_text; }
    void SetOnChanged(std::function<void(const std::wstring&)> cb) { m_onChanged = cb; }

private:
    void OpenEdit();

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    std::wstring m_text;
    std::function<void(const std::wstring&)> m_onChanged;
    bool m_hover;
    float m_notifyTimer;

    D2D1_COLOR_F m_bg, m_border, m_accent;
    ID2D1SolidColorBrush* m_pBg;
    ID2D1SolidColorBrush* m_pBorder;
    ID2D1SolidColorBrush* m_pAccent;
    ID2D1SolidColorBrush* m_pText;
    ID2D1SolidColorBrush* m_pHint;
    IDWriteTextFormat* m_pTitleFmt;
    IDWriteTextFormat* m_pBodyFmt;
};

} // namespace Widgets
