#include "ui_common.h"
#include "util.h"
#include "version.h"

namespace zw {

static Gdiplus::Color rgb(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Gdiplus::Color(a, r, g, b); }

Theme getTheme() {
    Theme th;
    wchar_t buf[8]{};
    DWORD size = sizeof(buf), type = 0;
    HKEY h = nullptr;
    DWORD light = 1;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_QUERY_VALUE, &h) == ERROR_SUCCESS) {
        if (RegQueryValueExW(h, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS) {
            light = *reinterpret_cast<DWORD*>(buf);
        }
        RegCloseKey(h);
    }
    th.dark = (light == 0);
    if (!th.dark) {
        th.bg = rgb(243, 243, 243);
        th.card = rgb(255, 255, 255);
        th.cardHover = rgb(249, 249, 249);
        th.border = rgb(226, 226, 226);
        th.divider = rgb(236, 236, 236);
        th.text = rgb(26, 26, 26);
        th.subtext = rgb(96, 96, 96);
        th.accent = rgb(0, 103, 192);
        th.accentHover = rgb(0, 90, 170);
        th.accentSoft = rgb(231, 243, 252);
        th.onAccent = rgb(255, 255, 255);
        th.accentMark = rgb(255, 255, 255);
        th.controlOff = rgb(196, 196, 196);
        th.danger = rgb(196, 43, 28);
    } else {
        th.bg = rgb(32, 32, 32);
        th.card = rgb(43, 43, 43);
        th.cardHover = rgb(49, 49, 49);
        th.border = rgb(61, 61, 61);
        th.divider = rgb(54, 54, 54);
        th.text = rgb(243, 243, 243);
        th.subtext = rgb(174, 174, 174);
        th.accent = rgb(96, 205, 255);
        th.accentHover = rgb(128, 218, 255);
        th.accentSoft = rgb(29, 56, 72);
        th.onAccent = rgb(10, 20, 28);
        th.accentMark = rgb(16, 24, 32);
        th.controlOff = rgb(92, 92, 92);
        th.danger = rgb(255, 110, 92);
    }
    return th;
}

float systemDpiScale() {
    static float scale = []() {
        float s = 1.0f;
        HMODULE user = GetModuleHandleW(L"user32.dll");
        if (user) {
            using Fn = UINT(WINAPI*)();
            auto fn = reinterpret_cast<Fn>(GetProcAddress(user, "GetDpiForSystem"));
            if (fn) {
                UINT dpi = fn();
                if (dpi >= 96 && dpi <= 480) s = static_cast<float>(dpi) / 96.0f;
            }
        }
        if (s == 1.0f) {
            HDC dc = GetDC(nullptr);
            if (dc) {
                int dpi = GetDeviceCaps(dc, LOGPIXELSX);
                ReleaseDC(nullptr, dc);
                if (dpi >= 96 && dpi <= 480) s = static_cast<float>(dpi) / 96.0f;
            }
        }
        return s;
    }();
    return scale;
}

static void makeRoundPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    float d = radius * 2.0f;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    path.Reset();
    if (d <= 0.01f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color) {
    Gdiplus::SolidBrush brush(color);
    fillRoundRectBrush(g, r, radius, brush);
}

void fillRoundRectBrush(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Brush& brush) {
    Gdiplus::GraphicsPath path;
    makeRoundPath(path, r, radius);
    g.FillPath(&brush, &path);
}

void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color, float width) {
    Gdiplus::GraphicsPath path;
    makeRoundPath(path, r, radius);
    Gdiplus::Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

void drawText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::Font& font, const Gdiplus::RectF& rect,
              const Gdiplus::Color& color, INT align, INT lineAlign, bool ellipsis) {
    Gdiplus::SolidBrush brush(color);
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(static_cast<Gdiplus::StringAlignment>(align));
    fmt.SetLineAlignment(static_cast<Gdiplus::StringAlignment>(lineAlign));
    fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    fmt.SetTrimming(ellipsis ? Gdiplus::StringTrimmingEllipsisCharacter : Gdiplus::StringTrimmingNone);
    g.DrawString(text.c_str(), -1, &font, rect, &fmt, &brush);
}

void drawWrappedText(Gdiplus::Graphics& g, const std::wstring& text, const Gdiplus::Font& font, const Gdiplus::RectF& rect,
                     const Gdiplus::Color& color, INT lineAlign) {
    Gdiplus::SolidBrush brush(color);
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(Gdiplus::StringAlignmentNear);
    fmt.SetLineAlignment(static_cast<Gdiplus::StringAlignment>(lineAlign));
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    fmt.SetFormatFlags(0);
    g.DrawString(text.c_str(), -1, &font, rect, &fmt, &brush);
}

void drawToggle(Gdiplus::Graphics& g, const Gdiplus::RectF& r, bool on, const Theme& th) {
    fillRoundRect(g, r, r.Height / 2.0f, on ? th.accent : th.controlOff);
    float pad = 3.0f;
    float kr = (r.Height - pad * 2.0f) / 2.0f;
    float kx = on ? (r.X + r.Width - pad - kr * 2.0f) : (r.X + pad);
    Gdiplus::SolidBrush knob(th.onAccent);
    if (!on) knob.SetColor(Gdiplus::Color(255, 255, 255, 255));
    g.FillEllipse(&knob, kx, r.Y + pad, kr * 2.0f, kr * 2.0f);
}

void drawRadio(Gdiplus::Graphics& g, const Gdiplus::RectF& r, bool selected, const Theme& th) {
    Gdiplus::Pen pen(selected ? th.accent : Gdiplus::Color(255, 130, 130, 130), 1.6f);
    g.DrawEllipse(&pen, r.X, r.Y, r.Width, r.Height);
    if (selected) {
        Gdiplus::SolidBrush brush(th.accent);
        g.FillEllipse(&brush, r.X, r.Y, r.Width, r.Height);
        Gdiplus::SolidBrush dot(th.accentMark);
        float inset = r.Width * 0.32f;
        g.FillEllipse(&dot, r.X + inset, r.Y + inset, r.Width - inset * 2.0f, r.Height - inset * 2.0f);
    }
}

void drawAlphaRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& c) {
    Gdiplus::SolidBrush b(c);
    g.FillRectangle(&b, r);
}

bool hitRect(const Gdiplus::RectF& r, float x, float y) {
    return x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height;
}

std::wstring formatBytes(uint64_t bytes) {
    if (bytes >= 1024ull * 1024ull) return format(L"%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    if (bytes >= 1024ull) return format(L"%.0f KB", static_cast<double>(bytes) / 1024.0);
    return format(L"%llu B", static_cast<unsigned long long>(bytes));
}

std::wstring currentVersionLabel() {
    return std::wstring(L"v") + ZW_VERSION;
}

} // namespace zw
