#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wtypes.h>
#include <gdiplus.h>
#include <cstdint>
#include <string>

namespace zw {

struct Theme {
    bool dark = false;
    Gdiplus::Color bg;
    Gdiplus::Color card;
    Gdiplus::Color cardHover;
    Gdiplus::Color border;
    Gdiplus::Color divider;
    Gdiplus::Color text;
    Gdiplus::Color subtext;
    Gdiplus::Color accent;
    Gdiplus::Color accentHover;
    Gdiplus::Color accentSoft;
    Gdiplus::Color onAccent;
    Gdiplus::Color accentMark;
    Gdiplus::Color controlOff;
    Gdiplus::Color danger;
};

Theme getTheme();
float systemDpiScale();
void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color);
void fillRoundRectBrush(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Brush& brush);
void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color, float width = 1.0f);
void drawText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::Font& font, const Gdiplus::RectF& rect,
              const Gdiplus::Color& color, INT align = Gdiplus::StringAlignmentNear, INT lineAlign = Gdiplus::StringAlignmentCenter,
              bool ellipsis = true);
void drawWrappedText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::Font& font, const Gdiplus::RectF& rect,
                     const Gdiplus::Color& color, INT lineAlign = Gdiplus::StringAlignmentNear);
void drawToggle(Gdiplus::Graphics& g, const Gdiplus::RectF& r, bool on, const Theme& th);
void drawRadio(Gdiplus::Graphics& g, const Gdiplus::RectF& r, bool selected, const Theme& th);
void drawAlphaRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& c);
bool hitRect(const Gdiplus::RectF& r, float x, float y);
std::wstring formatBytes(uint64_t bytes);
std::wstring currentVersionLabel();

} // namespace zw
