#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <vector>
#include "../core/D2DContext.h"
#include "../widgets/CountdownWidget.h"
#include "../widgets/WeatherWidget.h"

namespace Island {

// 灵动岛：屏幕顶部居中的胶囊窗口。收起态显示时间，悬停/点击展开显示媒体控制、天气与倒数日。
class DynamicIslandWindow {
public:
    DynamicIslandWindow();
    ~DynamicIslandWindow();

    bool Create();
    void Show(bool show = true);
    void Close();
    bool IsVisible() const;
    HWND GetHwnd() const { return m_hwnd; }

    void ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F cardBg, D2D1_COLOR_F border, D2D1_COLOR_F accent);
    void SetEnabled(bool enable);
    bool IsEnabled() const { return m_enabled; }

    // 外部注入数据源
    void SetCountdownSource(const Widgets::CountdownWidget* w) { m_countdown = w; }
    void SetWeatherSource(const Widgets::WeatherWidget* w) { m_weather = w; }

    // 位置：顶部偏移(px) 与宽度，0=自动居中
    void SetPlacement(int topOffset, float collapsedW, float expandedW);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void Render();
    void OnTimer();
    void OnMouseMove(int x, int y);
    void OnLButtonDown(int x, int y);
    void UpdateLayout();        // 根据目标展开度计算窗口尺寸与位置
    void UpdateWindowRegion();  // 圆角点击区域（毛玻璃仅在创建时设置一次，不随动画更新）
    void StartAnim(float target); // 启动一次时间驱动的展开/收起动画
    int  HitTestButton(int x, int y) const; // 展开态按钮命中: 0 prev 1 playpause 2 next

private:
    HWND m_hwnd;
    Core::D2DContext m_d2d;
    bool m_enabled;

    // 布局
    int m_topOffset;
    float m_collapsedW;
    float m_expandedW;
    float m_collapsedH;
    float m_expandedH;
    float m_winW;
    float m_winH;
    int m_screenW;
    int m_lastWinW;     // 上次实际应用的整数尺寸（避免重复 Resize/SetWindowPos）
    int m_lastWinH;

    // 动画：0=收起 1=展开（时间驱动，帧率无关）
    float m_expandProgress;
    float m_targetExpand;
    float m_animFrom;       // 本次动画起始进度
    float m_animStart;      // 本次动画起始时刻(ms)
    float m_animDuration;   // 本次动画时长(ms)
    bool m_hovered;
    int m_hoverBtn;

    // 数据源
    const Widgets::CountdownWidget* m_countdown;
    const Widgets::WeatherWidget* m_weather;

    // 显示文本缓存
    std::wstring m_timeText;
    std::wstring m_dateText;
    std::wstring m_mediaText;
    std::wstring m_weatherText;
    std::wstring m_countdownText;

    // 主题色
    D2D1_COLOR_F m_bgColor;
    D2D1_COLOR_F m_cardColor;
    D2D1_COLOR_F m_borderColor;
    D2D1_COLOR_F m_accentColor;

    // D2D 资源
    ID2D1SolidColorBrush* m_pBrushBg;
    ID2D1SolidColorBrush* m_pBrushBorder;
    ID2D1SolidColorBrush* m_pBrushAccent;
    ID2D1SolidColorBrush* m_pBrushText;
    ID2D1SolidColorBrush* m_pBrushSubText;
    ID2D1SolidColorBrush* m_pBrushWhite;
    ID2D1SolidColorBrush* m_pBrushBtnHover;
    ID2D1SolidColorBrush* m_pBrushLive;

    IDWriteTextFormat* m_pFormatTime;
    IDWriteTextFormat* m_pFormatDate;
    IDWriteTextFormat* m_pFormatTitle;
    IDWriteTextFormat* m_pFormatIcon;
};

} // namespace Island
