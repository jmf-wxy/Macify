#pragma once
#include "IWidget.h"
#include <vector>
#include <string>

namespace Widgets {

// 时光组件：从指定文件夹读取图片并在桌面上轮播显示。
// 内存中仅保留当前一张解码位图，切换时释放旧图，保持低内存占用。
class MomentsWidget : public IWidget {
public:
    MomentsWidget(float x = 40.0f, float y = 700.0f, float width = 280.0f, float height = 180.0f);
    ~MomentsWidget() override;

    std::wstring GetId() const override { return L"widget_moments"; }
    std::wstring GetName() const override { return L"时光组件"; }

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

    void SetFolder(const std::wstring& folder) { m_folder = folder; m_dirty = true; }
    std::wstring GetFolder() const { return m_folder; }
    void SetInterval(float sec) { m_interval = sec; }
    float GetInterval() const { return m_interval; }

private:
    void ScanFolder();
    void LoadCurrent(ID2D1RenderTarget* pRT);

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    std::wstring m_folder;
    float m_interval;
    float m_timer;
    bool m_dirty;
    std::vector<std::wstring> m_files;
    size_t m_index;
    ID2D1Bitmap* m_pBitmap;

    D2D1_COLOR_F m_accent;
    ID2D1SolidColorBrush* m_pBg;
    ID2D1SolidColorBrush* m_pBorder;
    ID2D1SolidColorBrush* m_pText;
    IDWriteTextFormat* m_pFmt;
};

} // namespace Widgets
