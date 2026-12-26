#include "AlmanacWidget.h"
#include <cwchar>
#include <algorithm>

namespace Widgets {

// 农历数据表 1900-2100，每年一个 16 位整数编码闰月与大小月
// 位 16-13: 闰月月份; 位 12-7: 闰月天数(29/30); 位 6-0: 春节日期偏移参考
static const unsigned int s_lunarInfo[] = {
    0x04bd8,0x04ae0,0x0a570,0x054d5,0x0d260,0x0d950,0x16554,0x056a0,0x09ad0,0x055d2,//1900-1909
    0x04ae0,0x0a5b6,0x0a4d0,0x0d250,0x1d255,0x0b540,0x0d6a0,0x0ada2,0x095b0,0x14977,//1910-1919
    0x04970,0x0a4b0,0x0b4b5,0x06a50,0x06d40,0x1ab54,0x02b60,0x09570,0x052f2,0x04970,//1920-1929
    0x06566,0x0d4a0,0x0ea50,0x06e95,0x05ad0,0x02b60,0x186e3,0x092e0,0x1c8d7,0x0c950,//1930-1939
    0x0d4a0,0x1d8a6,0x0b550,0x056a0,0x1a5b4,0x025d0,0x092d0,0x0d2b2,0x0a950,0x0b557,//1940-1949
    0x06ca0,0x0b550,0x15355,0x04da0,0x0a5b0,0x14573,0x052b0,0x0a9a8,0x0e950,0x06aa0,//1950-1959
    0x0aea6,0x0ab50,0x04b60,0x0aae4,0x0a570,0x05260,0x0f263,0x0d950,0x05b57,0x056a0,//1960-1969
    0x096d0,0x04dd5,0x04ad0,0x0a4d0,0x0d4d4,0x0d250,0x0d558,0x0b540,0x0b6a0,0x195a6,//1970-1979
    0x095b0,0x049b0,0x0a974,0x0a4b0,0x0b27a,0x06a50,0x06d40,0x0af46,0x0ab60,0x09570,//1980-1989
    0x04af5,0x04970,0x064b0,0x074a3,0x0ea50,0x06b58,0x055c0,0x0ab60,0x096d5,0x092e0,//1990-1999
    0x0c960,0x0d954,0x0d4a0,0x0da50,0x07552,0x056a0,0x0abb7,0x025d0,0x092d0,0x0cab5,//2000-2009
    0x0a950,0x0b4a0,0x0baa4,0x0ad50,0x055d9,0x04ba0,0x0a5b0,0x15176,0x052b0,0x0a930,//2010-2019
    0x07954,0x06aa0,0x0ad50,0x05b52,0x04b60,0x0a6e6,0x0a4e0,0x0d260,0x0ea65,0x0d530,//2020-2029
    0x05aa0,0x076a3,0x096d0,0x04afb,0x04ad0,0x0a4d0,0x1d0b6,0x0d250,0x0d520,0x0dd45,//2030-2039
    0x0b5a0,0x056d0,0x055b2,0x049b0,0x0a577,0x0a4b0,0x0aa50,0x1b255,0x06d20,0x0ada0,//2040-2049
    0x14b63,0x09370,0x049f8,0x04970,0x064b0,0x168a6,0x0ea50,0x06aa0,0x1a6c4,0x0aae0,//2050-2059
    0x092e0,0x0d2e3,0x0c960,0x0d557,0x0d4a0,0x0da50,0x05d55,0x056a0,0x0a6d0,0x055d4,//2060-2069
    0x052d0,0x0a9b8,0x0a950,0x0b4a0,0x0b6a6,0x0ad50,0x055a0,0x0aba4,0x0a5b0,0x052b0,//2070-2079
    0x0b273,0x06930,0x07337,0x06aa0,0x0ad50,0x14b55,0x04b60,0x0a570,0x054e4,0x0d160,//2080-2089
    0x0e968,0x0d520,0x0daa0,0x16aa6,0x056d0,0x04ae0,0x0a9d4,0x0a2d0,0x0d150,0x0f252,//2090-2099
    0x0d520 //2100
};

static int LeapMonth(unsigned int y) { return s_lunarInfo[y - 1900] & 0xf; }
static int LeapDays(unsigned int y) {
    if (LeapMonth(y)) return (s_lunarInfo[y - 1900] & 0x10000) ? 30 : 29;
    return 0;
}
static int MonthDays(unsigned int y, int m) { return (s_lunarInfo[y - 1900] & (0x10000 >> m)) ? 30 : 29; }
static int YearDays(unsigned int y) {
    int sum = 348;
    for (unsigned int i = 0x8000; i > 0x8; i >>= 1) sum += (s_lunarInfo[y - 1900] & i) ? 1 : 0;
    return sum + LeapDays(y);
}
// 公历 y-m-d 距离 1900-01-31 的天数
static int DaysFrom1900(int y, int m, int d) {
    // 用 days from civil 算法
    auto daysFromCivil = [](int yy, int mm, int dd) -> long long {
        yy -= mm <= 2;
        const long long era = (yy >= 0 ? yy : yy - 399) / 400;
        const unsigned yoe = static_cast<unsigned>(yy - era * 400);
        const unsigned doy = (153 * (mm + (mm > 2 ? -3 : 9)) + 2) / 5 + dd - 1;
        const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + static_cast<long long>(doe) - 719468;
    };
    return static_cast<int>(daysFromCivil(y, m, d) - daysFromCivil(1900, 1, 31));
}

static const wchar_t* s_gan[] = { L"甲",L"乙",L"丙",L"丁",L"戊",L"己",L"庚",L"辛",L"壬",L"癸" };
static const wchar_t* s_zhi[] = { L"子",L"丑",L"寅",L"卯",L"辰",L"巳",L"午",L"未",L"申",L"酉",L"戌",L"亥" };
static const wchar_t* s_zodiac[] = { L"鼠",L"牛",L"虎",L"兔",L"龙",L"蛇",L"马",L"羊",L"猴",L"鸡",L"狗",L"猪" };
static const wchar_t* s_numCn[] = { L"零",L"一",L"二",L"三",L"四",L"五",L"六",L"七",L"八",L"九",L"十" };
static const wchar_t* s_monthCn[] = { L"正",L"二",L"三",L"四",L"五",L"六",L"七",L"八",L"九",L"十",L"冬",L"腊" };

static std::wstring DayCn(int d) {
    if (d <= 10) return s_numCn[d];
    if (d < 20) return std::wstring(L"十") + s_numCn[d - 10];
    if (d == 20) return L"二十";
    if (d < 30) return std::wstring(L"二十") + s_numCn[d - 20];
    if (d == 30) return L"三十";
    return std::wstring(L"三十") + s_numCn[d - 30];
}

// 24 节气近似（按月首附近的天数，1月小寒5日/大寒20日 ...）
static const int s_jieqiDay[24] = { 5,20,4,19,5,20,6,21,7,22,8,22,7,22,8,23,9,23,8,23,7,22,7,21 };
static const wchar_t* s_jieqiName[24] = {
    L"小寒",L"大寒",L"立春",L"雨水",L"惊蛰",L"春分",L"清明",L"谷雨",L"立夏",L"小满",L"芒种",L"夏至",
    L"小暑",L"大暑",L"立秋",L"处暑",L"白露",L"秋分",L"寒露",L"霜降",L"立冬",L"小雪",L"大雪",L"冬至"
};

LunarDate AlmanacWidget::SolarToLunar(int year, int month, int day) {
    LunarDate out;
    if (year < 1900 || year > 2100) { out.year = year; out.month = month; out.day = day; return out; }

    int offset = DaysFrom1900(year, month, day);
    int y = 1900;
    int temp = 0;
    while (y < 2101 && offset >= 0) {
        temp = YearDays(y);
        if (offset < temp) break;
        offset -= temp;
        y++;
    }
    if (y > 2100) { out.year = year; out.month = month; out.day = day; return out; }

    int leap = LeapMonth(y);
    bool isLeap = false;
    int m = 1;
    for (; m < 13 && offset >= 0; ++m) {
        if (leap > 0 && m == leap + 1 && !isLeap) {
            --m; isLeap = true; temp = LeapDays(y);
        } else {
            temp = MonthDays(y, m);
        }
        if (isLeap && m == leap + 1) isLeap = false;
        if (offset < temp) break;
        offset -= temp;
    }
    if (offset < 0) { offset += temp; --m; }

    out.year = y;
    out.month = m;
    out.day = offset + 1;
    out.leap = isLeap;

    // 干支纪年（以立春为界简化：以农历年为准）
    int gy = (y - 4) % 60; if (gy < 0) gy += 60;
    out.ganZhiYear = std::wstring(s_gan[gy % 10]) + s_zhi[gy % 12];
    out.zodiac = s_zodiac[(y - 4) % 12 >= 0 ? (y - 4) % 12 : ((y - 4) % 12 + 12)];

    // 节气（简单按公历月固定日近似）
    for (int i = 0; i < 24; ++i) {
        if (day == s_jieqiDay[i]) {
            // 用节气对应月份近似匹配（前两个属于1月，依次）
            int jm = i / 2 + 1;
            if (jm == month) { out.solarTerm = s_jieqiName[i]; break; }
        }
    }

    // 宜忌：用稳定的伪随机（基于日期）从常见词条中挑选，保证每日固定
    static const wchar_t* yiPool[] = { L"祭祀",L"祈福",L"出行",L"嫁娶",L"开市",L"动土",L"安床",L"读书",L"会友",L"修饰",L"栽种",L"纳财" };
    static const wchar_t* jiPool[] = { L"诉讼",L"安葬",L"破土",L"搬移",L"开仓",L"针灸",L"乘船",L"签约",L"争吵",L"远行" };
    unsigned int seed = static_cast<unsigned int>(year * 10000 + month * 100 + day);
    seed = seed * 2654435761u;
    int a = (seed >> 8) % 12, b = (seed >> 16) % 12, c = (seed >> 24) % 10;
    if (b == a) b = (b + 1) % 12;
    out.yi = std::wstring(yiPool[a]) + L" · " + yiPool[b];
    out.ji = std::wstring(jiPool[c]) + L" · " + jiPool[(c + 3) % 10];
    return out;
}

AlmanacWidget::AlmanacWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(240.0f), m_baseHeight(170.0f), m_minWidth(200.0f), m_minHeight(150.0f)
    , m_enabled(true), m_tickAcc(0.0f), m_lastDay(-1)
    , m_bg(D2D1::ColorF(0.08f, 0.09f, 0.12f, 0.72f))
    , m_border(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f))
    , m_accent(D2D1::ColorF(0.85f, 0.35f, 0.35f, 1.0f))
    , m_pBg(nullptr), m_pBorder(nullptr), m_pAccent(nullptr), m_pText(nullptr)
    , m_pSub(nullptr), m_pRed(nullptr), m_pTitleFmt(nullptr), m_pBigFmt(nullptr)
    , m_pInfoFmt(nullptr), m_pSmallFmt(nullptr) {
}

AlmanacWidget::~AlmanacWidget() {
    if (m_pSmallFmt) m_pSmallFmt->Release();
    if (m_pInfoFmt) m_pInfoFmt->Release();
    if (m_pBigFmt) m_pBigFmt->Release();
    if (m_pTitleFmt) m_pTitleFmt->Release();
    if (m_pRed) m_pRed->Release();
    if (m_pSub) m_pSub->Release();
    if (m_pText) m_pText->Release();
    if (m_pAccent) m_pAccent->Release();
    if (m_pBorder) m_pBorder->Release();
    if (m_pBg) m_pBg->Release();
}

void AlmanacWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_bg = bg; m_border = border; m_accent = accent;
    if (m_pBg) m_pBg->SetColor(bg);
    if (m_pBorder) m_pBorder->SetColor(border);
}

void AlmanacWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(m_bg, &m_pBg);
        pRT->CreateSolidColorBrush(m_border, &m_pBorder);
        pRT->CreateSolidColorBrush(m_accent, &m_pAccent);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 0.99f, 0.96f), &m_pText);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.62f, 0.66f, 0.74f, 0.85f), &m_pSub);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.30f, 0.28f, 1.0f), &m_pRed);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-CN", &m_pTitleFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 30.0f, L"zh-CN", &m_pBigFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pInfoFmt);
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 10.0f, L"zh-CN", &m_pSmallFmt);
        if (m_pBigFmt) m_pBigFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    Refresh();
}

void AlmanacWidget::Refresh() {
    SYSTEMTIME st; GetLocalTime(&st);
    m_lunar = SolarToLunar(st.wYear, st.wMonth, st.wDay);
    m_lastDay = st.wDay;
}

bool AlmanacWidget::OnUpdate(float deltaTime) {
    if (!m_enabled) return false;
    m_tickAcc += deltaTime;
    if (m_tickAcc >= 60.0f) {
        m_tickAcc = 0.0f;
        SYSTEMTIME st; GetLocalTime(&st);
        if (st.wDay != m_lastDay) { Refresh(); return true; }
    }
    return false;
}

void AlmanacWidget::OnMouseEvent(const MouseEvent&) {}

void AlmanacWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!pRT || !m_pBg) return;
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height), 16.0f, 16.0f);
    pRT->FillRoundedRectangle(card, m_pBg);
    pRT->DrawRoundedRectangle(card, m_pBorder, 1.0f);

    pRT->DrawTextW(L"今日黄历", 4, m_pTitleFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 10.0f, m_x + m_width - 14.0f, m_y + 30.0f), m_pAccent);

    std::wstring lunarDay = std::wstring(m_lunar.leap ? L"闰" : L"") + s_monthCn[m_lunar.month - 1] + L"月" + DayCn(m_lunar.day);
    pRT->DrawTextW(lunarDay.c_str(), static_cast<UINT32>(lunarDay.length()), m_pBigFmt,
        D2D1::RectF(m_x, m_y + 30.0f, m_x + m_width, m_y + 72.0f), m_pText);

    std::wstring info = m_lunar.ganZhiYear + L"年 · " + m_lunar.zodiac + L" · " +
        (m_lunar.solarTerm.empty() ? std::wstring(L"农历") : m_lunar.solarTerm);
    pRT->DrawTextW(info.c_str(), static_cast<UINT32>(info.length()), m_pInfoFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 72.0f, m_x + m_width - 14.0f, m_y + 92.0f), m_pSub);

    std::wstring yi = L"宜  " + m_lunar.yi;
    std::wstring ji = L"忌  " + m_lunar.ji;
    pRT->DrawTextW(yi.c_str(), static_cast<UINT32>(yi.length()), m_pSmallFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 100.0f, m_x + m_width - 14.0f, m_y + 122.0f), m_pText);
    pRT->DrawTextW(ji.c_str(), static_cast<UINT32>(ji.length()), m_pSmallFmt,
        D2D1::RectF(m_x + 14.0f, m_y + 124.0f, m_x + m_width - 14.0f, m_y + 146.0f), m_pRed);
}

} // namespace Widgets
