#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include "D2DContext.h"

namespace Core {

class OnboardingWindow {
public:
    OnboardingWindow();
    ~OnboardingWindow();

    bool Create();
    void Show(bool resetToFirstStep = true);
    void Close();
    bool IsVisible() const;
    HWND GetHwnd() const { return m_hwnd; }

    void ApplyTheme(D2D1_COLOR_F bg, D2D1_COLOR_F cardBg, D2D1_COLOR_F border, D2D1_COLOR_F accent);
    void SetOnFinish(std::function<void()> cb) { m_onFinish = std::move(cb); }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void Render();
    void DrawIllustration(ID2D1RenderTarget* rt, const D2D1_RECT_F& area, int step);
    void OnLButtonDown(int x, int y);
    void OnLButtonUp(int x, int y);
    void OnMouseMove(int x, int y);
    void OnKeyDown(WPARAM vk);

    void FinishOnboarding();

private:
    HWND m_hwnd;
    D2DContext m_d2d;
    std::function<void()> m_onFinish;

    float m_winWidth;
    float m_winHeight;
    int m_currentStep;
    static constexpr int TOTAL_STEPS = 5;

    // Interactive rects & hover states
    D2D1_RECT_F m_btnCloseRect;
    D2D1_RECT_F m_btnSkipRect;
    D2D1_RECT_F m_btnPrevRect;
    D2D1_RECT_F m_btnNextRect;
    int m_hoveredBtn; // -1: none, 0: close, 1: skip, 2: prev, 3: next
    int m_hoveredDot;

    // Dragging window by header
    bool m_isDragging;
    POINT m_dragStartScreen;
    POINT m_winStartPos;

    // Theme colors
    D2D1_COLOR_F m_bgColor;
    D2D1_COLOR_F m_cardColor;
    D2D1_COLOR_F m_borderColor;
    D2D1_COLOR_F m_accentColor;

    // D2D resources
    ID2D1SolidColorBrush* m_pBrushBg;
    ID2D1SolidColorBrush* m_pBrushCard;
    ID2D1SolidColorBrush* m_pBrushBorder;
    ID2D1SolidColorBrush* m_pBrushAccent;
    ID2D1SolidColorBrush* m_pBrushTextPrimary;
    ID2D1SolidColorBrush* m_pBrushTextSecondary;
    ID2D1SolidColorBrush* m_pBrushBtnSecondary;
    ID2D1SolidColorBrush* m_pBrushBtnHover;
    ID2D1SolidColorBrush* m_pBrushWhite;

    IDWriteTextFormat* m_pFormatBadge;
    IDWriteTextFormat* m_pFormatTitle;
    IDWriteTextFormat* m_pFormatDesc;
    IDWriteTextFormat* m_pFormatTip;
    IDWriteTextFormat* m_pFormatButton;
};

} // namespace Core
