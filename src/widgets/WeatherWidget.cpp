#include "WeatherWidget.h"
#include <winhttp.h>
#include <algorithm>
#include <cwchar>
#include <cstring>
#include <sstream>

#pragma comment(lib, "winhttp.lib")

namespace Widgets {

namespace {
struct CityCoord { const wchar_t* name; double lat; double lon; };
// 常见城市经纬度（用于 Open-Meteo 免密钥查询）
static const CityCoord kCities[] = {
    { L"北京", 39.9042, 116.4074 }, { L"上海", 31.2304, 121.4737 },
    { L"广州", 23.1291, 113.2644 }, { L"深圳", 22.5431, 114.0579 },
    { L"杭州", 30.2741, 120.1551 }, { L"成都", 30.5728, 104.0668 },
    { L"南京", 32.0603, 118.7969 }, { L"武汉", 30.5928, 114.3055 },
    { L"西安", 34.3416, 108.9398 }, { L"重庆", 29.5630, 106.5516 },
    { L"天津", 39.3434, 117.3616 }, { L"苏州", 31.2989, 120.5853 },
    { L"长沙", 28.2282, 112.9388 }, { L"郑州", 34.7466, 113.6254 },
    { L"青岛", 36.0671, 120.3826 }, { L"厦门", 24.4798, 118.0894 },
    { L"福州", 26.0745, 119.2965 }, { L"济南", 36.6512, 117.1201 },
    { L"合肥", 31.8206, 117.2272 }, { L"昆明", 25.0389, 102.7183 },
    { L"大连", 38.9140, 121.6147 }, { L"沈阳", 41.8057, 123.4315 },
    { L"哈尔滨", 45.8038, 126.5349 }, { L"长春", 43.8171, 125.3235 },
    { L"香港", 22.3193, 114.1694 }, { L"台北", 25.0330, 121.5654 },
};

bool FindCoord(const std::wstring& city, double& lat, double& lon) {
    for (const auto& c : kCities) {
        if (city.find(c.name) != std::wstring::npos || c.name == city) {
            lat = c.lat; lon = c.lon; return true;
        }
    }
    // 支持直接经纬度 "lat,lon"
    double a, b;
    if (swscanf(city.c_str(), L"%lf,%lf", &a, &b) == 2) {
        lat = a; lon = b; return true;
    }
    return false;
}

std::string WToUtf8(const std::wstring& ws) {
    int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(len > 0 ? len - 1 : 0, '\0');
    if (len > 1) WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, &s[0], len, nullptr, nullptr);
    return s;
}

std::wstring Utf8ToW(const std::string& s) {
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring ws(len > 0 ? len - 1 : 0, L'\0');
    if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], len);
    return ws;
}

// 从 JSON 文本里提取某个数值字段（简单可靠，避免引入 JSON 库）
bool ExtractNumber(const std::string& json, const std::string& key, float& out) {
    std::string pat = "\"" + key + "\":";
    size_t p = json.find(pat);
    if (p == std::string::npos) return false;
    p += pat.size();
    while (p < json.size() && (json[p] == ' ' || json[p] == '\t')) ++p;
    size_t e = p;
    if (e < json.size() && json[e] == '-') ++e;
    while (e < json.size() && ((json[e] >= '0' && json[e] <= '9') || json[e] == '.')) ++e;
    if (e == p) return false;
    try { out = std::stof(json.substr(p, e - p)); return true; }
    catch (...) { return false; }
}

const wchar_t* WeatherDesc(int code) {
    if (code == 0) return L"晴朗";
    if (code == 1 || code == 2) return L"少云";
    if (code == 3) return L"阴天";
    if (code == 45 || code == 48) return L"有雾";
    if (code >= 51 && code <= 57) return L"毛毛雨";
    if (code >= 61 && code <= 67) return L"降雨";
    if (code >= 71 && code <= 77) return L"降雪";
    if (code >= 80 && code <= 82) return L"阵雨";
    if (code >= 85 && code <= 86) return L"阵雪";
    if (code >= 95) return L"雷阵雨";
    return L"未知";
}

const wchar_t* WeatherIcon(int code) {
    if (code == 0) return L"☀";
    if (code == 1 || code == 2) return L"🌤";
    if (code == 3) return L"☁";
    if (code == 45 || code == 48) return L"🌫";
    if (code >= 51 && code <= 67) return L"🌧";
    if (code >= 71 && code <= 86) return L"❄";
    if (code >= 95) return L"⛈";
    return L"🌡";
}
} // namespace

WeatherWidget::WeatherWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(220.0f), m_baseHeight(150.0f)
    , m_minWidth(180.0f), m_minHeight(110.0f)
    , m_enabled(true), m_timerAccumulator(9999.0f), m_forceRefresh(true)
    , m_city(L"北京")
    , m_pBrushBg(nullptr), m_pBrushBorder(nullptr), m_pBrushText(nullptr)
    , m_pBrushSubText(nullptr), m_pBrushAccent(nullptr)
    , m_pHeaderFormat(nullptr), m_pTempFormat(nullptr), m_pInfoFormat(nullptr) {
    if (m_width <= 0) m_width = m_baseWidth;
    if (m_height <= 0) m_height = m_baseHeight;
}

WeatherWidget::~WeatherWidget() {
    if (m_pInfoFormat) m_pInfoFormat->Release();
    if (m_pTempFormat) m_pTempFormat->Release();
    if (m_pHeaderFormat) m_pHeaderFormat->Release();
    if (m_pBrushAccent) m_pBrushAccent->Release();
    if (m_pBrushSubText) m_pBrushSubText->Release();
    if (m_pBrushText) m_pBrushText->Release();
    if (m_pBrushBorder) m_pBrushBorder->Release();
    if (m_pBrushBg) m_pBrushBg->Release();
}

void WeatherWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    if (m_pBrushBg) m_pBrushBg->SetColor(bg);
    if (m_pBrushBorder) m_pBrushBorder->SetColor(border);
    if (m_pBrushAccent) m_pBrushAccent->SetColor(accent);
}

void WeatherWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.74f), &m_pBrushBg);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f), &m_pBrushBorder);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.96f, 0.99f, 0.96f), &m_pBrushText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pBrushSubText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.30f, 0.72f, 1.0f, 0.96f), &m_pBrushAccent);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI Emoji", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"zh-CN", &m_pHeaderFormat);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 30.0f, L"zh-CN", &m_pTempFormat);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pInfoFormat);
    }
    FetchWeather();
    m_timerAccumulator = 0.0f;
}

void WeatherWidget::FetchWeather() {
    m_forceRefresh = false;
    double lat = 39.9042, lon = 116.4074;
    if (!FindCoord(m_city, lat, lon)) {
        // 未知城市：用默认坐标但仍展示用户输入的城市名
    }

    std::ostringstream path;
    path << "/v1/forecast?latitude=" << lat << "&longitude=" << lon
         << "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
         << "&timezone=auto";

    HINTERNET hSession = WinHttpOpen(L"MacifyWidget/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return;
    WinHttpSetTimeouts(hSession, 4000, 4000, 5000, 5000);
    HINTERNET hConnect = WinHttpConnect(hSession, L"api.open-meteo.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return; }
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", Utf8ToW(path.str()).c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return; }

    std::string body;
    if (WinHttpSendRequest(hRequest, nullptr, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        if (WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD avail = 0;
            char buf[4096];
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                DWORD read = 0;
                DWORD toRead = (avail < sizeof(buf)) ? avail : (DWORD)sizeof(buf);
                if (WinHttpReadData(hRequest, buf, toRead, &read) && read > 0) {
                    body.append(buf, read);
                } else break;
            }
        }
    }
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (body.empty()) return;
    float temp = 0, hum = 0, code = 0, wind = 0;
    if (!ExtractNumber(body, "temperature_2m", temp)) return;
    ExtractNumber(body, "relative_humidity_2m", hum);
    ExtractNumber(body, "weather_code", code);
    ExtractNumber(body, "wind_speed_10m", wind);

    m_data.temperature = temp;
    m_data.humidity = (int)hum;
    m_data.weatherCode = (int)code;
    m_data.windSpeed = wind;
    m_data.city = m_city;
    m_data.valid = true;

    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t tbuf[16];
    swprintf_s(tbuf, L"%02d:%02d", st.wHour, st.wMinute);
    m_data.updatedTime = tbuf;
}

bool WeatherWidget::OnUpdate(float deltaTime) {
    if (m_forceRefresh) {
        FetchWeather();
        m_timerAccumulator = 0.0f;
        return true;
    }
    m_timerAccumulator += deltaTime;
    if (m_timerAccumulator >= 600.0f) { // 10 分钟刷新
        m_timerAccumulator = 0.0f;
        FetchWeather();
        return true;
    }
    return false;
}

void WeatherWidget::OnRender(ID2D1RenderTarget* pRT) {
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

    if (m_pHeaderFormat && m_pBrushSubText) {
        std::wstring head = std::wstring(WeatherIcon(m_data.weatherCode)) + L"  " + (m_data.city.empty() ? m_city : m_data.city);
        pRT->DrawTextW(head.c_str(), (UINT32)head.length(), m_pHeaderFormat,
            D2D1::RectF(m_x + 12, m_y + 9, m_x + vw - 12, m_y + 28), m_pBrushSubText);
    }

    if (m_data.valid) {
        wchar_t tempBuf[24];
        swprintf_s(tempBuf, L"%.0f°C", m_data.temperature);
        if (m_pTempFormat && m_pBrushText)
            pRT->DrawTextW(tempBuf, (UINT32)wcslen(tempBuf), m_pTempFormat,
                D2D1::RectF(m_x + 12, m_y + 34, m_x + vw - 12, m_y + 84), m_pBrushText);
        std::wstring info = std::wstring(WeatherDesc(m_data.weatherCode))
            + L"  ·  湿度 " + std::to_wstring(m_data.humidity) + L"%  ·  风 " + std::to_wstring((int)m_data.windSpeed) + L"km/h";
        if (m_pInfoFormat && m_pBrushSubText)
            pRT->DrawTextW(info.c_str(), (UINT32)info.length(), m_pInfoFormat,
                D2D1::RectF(m_x + 14, m_y + 88, m_x + vw - 12, m_y + 110), m_pBrushSubText);
        if (m_pInfoFormat && m_pBrushAccent && !m_data.updatedTime.empty()) {
            std::wstring upd = L"更新于 " + m_data.updatedTime;
            pRT->DrawTextW(upd.c_str(), (UINT32)upd.length(), m_pInfoFormat,
                D2D1::RectF(m_x + 14, m_y + 112, m_x + vw - 12, m_y + 132), m_pBrushAccent);
        }
    } else {
        const wchar_t* hint = L"正在获取天气…";
        if (m_pInfoFormat && m_pBrushSubText)
            pRT->DrawTextW(hint, (UINT32)wcslen(hint), m_pInfoFormat,
                D2D1::RectF(m_x + 14, m_y + 60, m_x + vw - 12, m_y + 90), m_pBrushSubText);
    }
    pRT->SetTransform(oldTrans);
}

void WeatherWidget::OnMouseEvent(const MouseEvent& evt) {
    if (evt.type == MouseEvent::Type::LeftUp) {
        m_forceRefresh = true;
    }
}

} // namespace Widgets
