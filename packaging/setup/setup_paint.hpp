#pragma once

#include "style.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace setup {

struct Rect {
    int x, y, w, h;
};

constexpr COLORREF nativeColor(unsigned rgb) {
    return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

struct Theme {
    static constexpr COLORREF surface = nativeColor(colors::surface);
    static constexpr COLORREF field = nativeColor(colors::field);
    static constexpr COLORREF text = nativeColor(colors::text);
    static constexpr COLORREF muted = nativeColor(colors::muted);
    static constexpr COLORREF violet = nativeColor(colors::violet);
    static constexpr COLORREF outline = nativeColor(colors::outline);
    static constexpr COLORREF success = nativeColor(colors::success);
};

#define STUDIO_GLYPH(name, asset, codepoint) inline constexpr wchar_t icon##name = static_cast<wchar_t>(codepoint);
#include "../../src/editor/studio_glyphs.inc"
#undef STUDIO_GLYPH

class Artwork {
public:
    Artwork(const std::wstring& directory);
    ULONG_PTR token{};
    std::unique_ptr<Gdiplus::Image> logo;
    std::unique_ptr<Gdiplus::Image> symbols;
    ~Artwork();
    Artwork(const Artwork&) = delete;
    Artwork& operator=(const Artwork&) = delete;

private:
    friend class Canvas;
    mutable int badgeWidth_{}, badgeHeight_{};
    mutable std::vector<std::uint32_t> badgePixels_;
};

class Canvas {
public:
    Canvas(HWND window, HDC destination, const Artwork& artwork, float scale, int x = 0, int y = 0);
    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void surface(COLORREF color);
    void panel(Rect box, float radius, COLORREF top, COLORREF bottom, COLORREF outline);
    void text(Rect box, std::wstring_view value, int size, COLORREF color = Theme::text,
              bool bold = false, UINT format = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    void glyph(Rect box, wchar_t value, int size, COLORREF color = Theme::violet, bool mirror = false);
    void aurora(Rect box, Rect logoBox, bool wide);
    void systemIcon(HWND window, Rect box);
    void progress(Rect box, int percent);
    void readyBadge(Rect box);
    void badge(Rect box, std::wstring_view value);
    void button(Rect box, std::wstring_view value, bool primary, bool active, bool hovered, bool down, bool focused);
    void checkbox(Rect box, bool checked, bool enabled, bool focused, bool hovered);
    static COLORREF mix(COLORREF from, COLORREF to, int percent);
private:
    RECT pixel(Rect box) const;
    Gdiplus::RectF logical(Rect box) const;
    void drawCheck(Rect box, int size, COLORREF ink, float weight);
    void ribbon(Rect box, COLORREF start, COLORREF end, int opacity, bool reverse, float lift, float spread);

    const Artwork& artwork_;
    HDC destination_, dc_;
    HBITMAP bitmap_, oldBitmap_;
    RECT bounds_{};
    float scale_;
    int x_, y_;
    std::unique_ptr<Gdiplus::Graphics> graphics_;
};

}

