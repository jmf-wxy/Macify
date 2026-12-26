#pragma once
#include "IWidget.h"
#include <string>

namespace Widgets {

// 天气数据（由后台线程刷新，UI 线程读取）
struct WeatherData {
    float temperature = 0.0f;   // 摄氏度
    int weatherCode = 0;        // WMO code
    float windSpeed = 0.0f;
    int humidity = 0;
    bool valid = false;
    std::wstring city;
    std::wstring updatedTime;
};

class WeatherWidget : public IWidget {
public:
    WeatherWidget(float x = 40.0f, float y = 700.0f, float width = 220.0f, float height = 150.0f);
    ~WeatherWidget() override;

    std::wstring GetId() const override { return L"widget_weather"; }
    std::wstring GetName() const override { return L"天气小组件"; }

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

    // 城市：中文名或英文名；内部用固定经纬度表 + Open-Meteo，无需 API Key
    void SetCity(const std::wstring& city) { m_city = city; m_forceRefresh = true; }
    std::wstring GetCity() const { return m_city; }
    void ForceRefresh() { m_forceRefresh = true; }
    const WeatherData& GetData() const { return m_data; }

private:
    void FetchWeather(); // 在调用线程同步拉取（低频，10 分钟一次）

private:
    float m_x, m_y, m_width, m_height;
    float m_baseWidth, m_baseHeight, m_minWidth, m_minHeight;
    bool m_enabled;
    float m_timerAccumulator;
    bool m_forceRefresh;
    std::wstring m_city;
    WeatherData m_data;

    ID2D1SolidColorBrush* m_pBrushBg;
    ID2D1SolidColorBrush* m_pBrushBorder;
    ID2D1SolidColorBrush* m_pBrushText;
    ID2D1SolidColorBrush* m_pBrushSubText;
    ID2D1SolidColorBrush* m_pBrushAccent;
    IDWriteTextFormat* m_pHeaderFormat;
    IDWriteTextFormat* m_pTempFormat;
    IDWriteTextFormat* m_pInfoFormat;
};

} // namespace Widgets
