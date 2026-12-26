#include "MomentsWidget.h"
#include <windows.h>
#include <wincodec.h>
#include <algorithm>

namespace Widgets {

MomentsWidget::MomentsWidget(float x, float y, float width, float height)
    : m_x(x), m_y(y), m_width(width), m_height(height)
    , m_baseWidth(280.0f), m_baseHeight(180.0f), m_minWidth(160.0f), m_minHeight(110.0f)
    , m_enabled(true), m_interval(8.0f), m_timer(0.0f), m_dirty(true)
    , m_index(0), m_pBitmap(nullptr)
    , m_accent(D2D1::ColorF(0.31f, 0.52f, 1.0f, 1.0f))
    , m_pBg(nullptr), m_pBorder(nullptr), m_pText(nullptr), m_pFmt(nullptr) {
}

MomentsWidget::~MomentsWidget() {
    if (m_pBitmap) { m_pBitmap->Release(); m_pBitmap = nullptr; }
    if (m_pFmt) m_pFmt->Release();
    if (m_pText) m_pText->Release();
    if (m_pBorder) m_pBorder->Release();
    if (m_pBg) m_pBg->Release();
}

void MomentsWidget::ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F border, D2D1_COLOR_F accent) {
    m_accent = accent;
    if (m_pBorder) m_pBorder->SetColor(border);
    if (m_pBg) m_pBg->SetColor(bg);
}

void MomentsWidget::OnInit(ID2D1RenderTarget* pRT, IDWriteFactory* pDWrite) {
    if (pRT) {
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.06f, 0.07f, 0.10f, 0.80f), &m_pBg);
        pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.20f), &m_pBorder);
        pRT->CreateSolidColorBrush(D2D1::ColorF(0.92f, 0.94f, 0.98f, 0.92f), &m_pText);
    }
    if (pDWrite) {
        pDWrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"zh-CN", &m_pFmt);
        if (m_pFmt) m_pFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    ScanFolder();
}

void MomentsWidget::ScanFolder() {
    m_files.clear();
    m_index = 0;
    if (m_folder.empty()) return;
    std::wstring pattern = m_folder;
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern += L'\\';
    pattern += L"*.*";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = fd.cFileName;
        std::wstring lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
        if (lower.size() > 4 &&
            (lower.find(L".jpg") != std::wstring::npos || lower.find(L".jpeg") != std::wstring::npos ||
             lower.find(L".png") != std::wstring::npos || lower.find(L".bmp") != std::wstring::npos ||
             lower.find(L".webp") != std::wstring::npos)) {
            std::wstring full = m_folder;
            if (!full.empty() && full.back() != L'\\' && full.back() != L'/') full += L'\\';
            m_files.push_back(full + name);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    std::sort(m_files.begin(), m_files.end());
    m_dirty = false;
    m_timer = 0.0f;
}

void MomentsWidget::LoadCurrent(ID2D1RenderTarget* pRT) {
    if (m_pBitmap) { m_pBitmap->Release(); m_pBitmap = nullptr; }
    if (m_files.empty() || !pRT) return;

    IWICImagingFactory* pWIC = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&pWIC)))) return;
    IWICBitmapDecoder* pDecoder = nullptr;
    if (SUCCEEDED(pWIC->CreateDecoderFromFilename(m_files[m_index].c_str(), nullptr, GENERIC_READ,
                                                    WICDecodeMetadataCacheOnLoad, &pDecoder))) {
        IWICBitmapFrameDecode* pFrame = nullptr;
        if (SUCCEEDED(pDecoder->GetFrame(0, &pFrame))) {
            IWICFormatConverter* pConv = nullptr;
            if (SUCCEEDED(pWIC->CreateFormatConverter(&pConv))) {
                if (SUCCEEDED(pConv->Initialize(pFrame, GUID_WICPixelFormat32bppPBGRA,
                                                WICBitmapDitherTypeNone, nullptr, 0.0,
                                                WICBitmapPaletteTypeCustom))) {
                    pRT->CreateBitmapFromWicBitmap(pConv, nullptr, &m_pBitmap);
                }
                pConv->Release();
            }
            pFrame->Release();
        }
        pDecoder->Release();
    }
    pWIC->Release();
}

bool MomentsWidget::OnUpdate(float deltaTime) {
    if (!m_enabled) return false;
    if (m_dirty) { ScanFolder(); if (!m_files.empty()) return true; }
    if (m_files.empty()) return false;
    m_timer += deltaTime;
    if (m_timer >= m_interval) {
        m_timer = 0.0f;
        m_index = (m_index + 1) % m_files.size();
        if (m_pBitmap) { m_pBitmap->Release(); m_pBitmap = nullptr; } // 下一帧 Render 重新解码
        return true;
    }
    return false;
}

void MomentsWidget::OnMouseEvent(const MouseEvent&) {}

void MomentsWidget::OnRender(ID2D1RenderTarget* pRT) {
    if (!pRT) return;
    D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(m_x, m_y, m_x + m_width, m_y + m_height), 12.0f, 12.0f);
    if (m_pBg) pRT->FillRoundedRectangle(card, m_pBg);
    if (m_pBorder) pRT->DrawRoundedRectangle(card, m_pBorder, 1.0f);

    if (m_files.empty()) {
        if (m_pFmt) pRT->DrawTextW(L"时光 · 请在设置中选择照片文件夹", 18, m_pFmt,
            D2D1::RectF(m_x, m_y + m_height / 2.0f - 12.0f, m_x + m_width, m_y + m_height / 2.0f + 12.0f), m_pText);
        return;
    }

    if (!m_pBitmap) LoadCurrent(pRT);
    if (m_pBitmap) {
        D2D1_SIZE_F sz = m_pBitmap->GetSize();
        float scale = std::min((m_width - 8.0f) / sz.width, (m_height - 8.0f) / sz.height);
        float w = sz.width * scale, h = sz.height * scale;
        D2D1_RECT_F dst = D2D1::RectF(m_x + (m_width - w) / 2.0f, m_y + (m_height - h) / 2.0f,
                                      m_x + (m_width - w) / 2.0f + w, m_y + (m_height - h) / 2.0f + h);
        pRT->DrawBitmap(m_pBitmap, dst);
    }
}

} // namespace Widgets
