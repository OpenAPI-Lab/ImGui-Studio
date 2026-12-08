#include "setup_paint.hpp"
#include "ready_badge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace setup {
namespace {
using namespace Gdiplus;

Color color(COLORREF value, int alpha = 255) {
    return Color(static_cast<BYTE>(alpha), GetRValue(value), GetGValue(value), GetBValue(value));
}

constexpr std::array glyphs{
#define SETUP_SYMBOL(name) icon##name,
#include "setup_symbols.inc"
#undef SETUP_SYMBOL
};
constexpr int glyphTile = 64;

void rounded(GraphicsPath& path, const RectF& box, float radius) {
    const auto diameter = std::min({2 * radius, box.Width, box.Height});
    if (diameter <= 0) {
        path.AddRectangle(box);
        return;
    }
    path.AddArc(box.X, box.Y, diameter, diameter, 180, 90);
    path.AddArc(box.GetRight() - diameter, box.Y, diameter, diameter, 270, 90);
    path.AddArc(box.GetRight() - diameter, box.GetBottom() - diameter, diameter, diameter, 0, 90);
    path.AddArc(box.X, box.GetBottom() - diameter, diameter, diameter, 90, 90);
    path.CloseFigure();
}
}

Artwork::Artwork(const std::wstring& directory) {
    GdiplusStartupInput input;
    if (GdiplusStartup(&token, &input, nullptr) != Ok) return;
    logo = std::make_unique<Image>((directory + L"\\studio-setup-logo.png").c_str());
    symbols = std::make_unique<Image>((directory + L"\\setup-symbols.png").c_str());
}

Artwork::~Artwork() {
    symbols.reset();
    logo.reset();
    if (token) GdiplusShutdown(token);
}

Canvas::Canvas(HWND window, HDC destination, const Artwork& artwork, float scale, int x, int y)
    : artwork_(artwork), destination_(destination), dc_(CreateCompatibleDC(destination)),
      bitmap_(nullptr), oldBitmap_(nullptr), scale_(scale), x_(x), y_(y) {
    GetClientRect(window, &bounds_);
    bitmap_ = CreateCompatibleBitmap(destination_, std::max(1L, bounds_.right), std::max(1L, bounds_.bottom));
    oldBitmap_ = static_cast<HBITMAP>(SelectObject(dc_, bitmap_));
    graphics_ = std::make_unique<Graphics>(dc_);
    graphics_->SetSmoothingMode(SmoothingModeAntiAlias);
    graphics_->SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics_->SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
}

Canvas::~Canvas() {
    graphics_->Flush(FlushIntentionSync);
    graphics_.reset();
    BitBlt(destination_, 0, 0, bounds_.right, bounds_.bottom, dc_, 0, 0, SRCCOPY);
    SelectObject(dc_, oldBitmap_);
    DeleteObject(bitmap_);
    DeleteDC(dc_);
}

RECT Canvas::pixel(Rect box) const {
    const auto scale = [this](int value) { return static_cast<LONG>(std::lround(static_cast<float>(value) * scale_)); };
    return {x_ + scale(box.x), y_ + scale(box.y), x_ + scale(box.x + box.w), y_ + scale(box.y + box.h)};
}

RectF Canvas::logical(Rect box) const {
    const auto p = pixel(box);
    return {static_cast<float>(p.left), static_cast<float>(p.top),
            static_cast<float>(p.right - p.left), static_cast<float>(p.bottom - p.top)};
}

COLORREF Canvas::mix(COLORREF from, COLORREF to, int percent) {
    const auto blend = [=](int a, int b) { return static_cast<BYTE>((a * (100 - percent) + b * percent) / 100); };
    return RGB(blend(GetRValue(from), GetRValue(to)), blend(GetGValue(from), GetGValue(to)),
               blend(GetBValue(from), GetBValue(to)));
}

void Canvas::surface(COLORREF value) {
    graphics_->Clear(color(value));
}

void Canvas::panel(Rect box, float radius, COLORREF top, COLORREF bottom, COLORREF outline) {
    const auto rect = logical(box);
    if (rect.Width <= 0 || rect.Height <= 0) return;
    GraphicsPath path;
    rounded(path, rect, radius * scale_);
    LinearGradientBrush fill(rect, color(top), color(bottom), LinearGradientModeVertical);
    graphics_->FillPath(&fill, &path);
    if (outline != CLR_INVALID) {
        Pen line(color(outline), std::max(1.0f, scale_));
        graphics_->DrawPath(&line, &path);
    }
}

void Canvas::text(Rect box, std::wstring_view value, int size, COLORREF ink, bool bold, UINT format) {
    if (value.empty()) return;
    const auto target = graphics_->GetHDC();
    if (!target) return;
    const int pixels = static_cast<int>(std::lround(static_cast<float>(size) * scale_));
    const auto font = CreateFontW(-pixels, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, bold ? L"Studio Interface Text SemiBold" : L"Studio Interface Text");
    const auto previous = SelectObject(target, font);
    SetBkMode(target, TRANSPARENT);
    SetTextColor(target, ink);
    auto area = pixel(box);
    DrawTextW(target, value.data(), static_cast<int>(value.size()), &area, format);
    SelectObject(target, previous);
    DeleteObject(font);
    graphics_->ReleaseHDC(target);
}

void Canvas::drawCheck(Rect box, int size, COLORREF ink, float weight) {
    const auto bounds = logical(box);
    const auto scale = size * scale_ / checkMark::viewport;
    const auto centerX = bounds.X + bounds.Width / 2;
    const auto centerY = bounds.Y + bounds.Height / 2;
    std::array<PointF, std::size(checkMark::points)> points;
    std::transform(std::begin(checkMark::points), std::end(checkMark::points), points.begin(),
                   [=](auto point) { return PointF(centerX + point.x * scale, centerY + point.y * scale); });
    Pen pen(color(ink), weight * scale);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    graphics_->DrawLines(&pen, points.data(), static_cast<INT>(points.size()));
}

void Canvas::glyph(Rect box, wchar_t value, int size, COLORREF ink, bool mirror) {
    if (value == iconCheck) {
        drawCheck(box, size, ink, checkMark::stroke);
        return;
    }
    if (!artwork_.symbols || artwork_.symbols->GetWidth() != glyphs.size() * glyphTile) return;
    const auto selected = std::find(glyphs.begin(), glyphs.end(), value);
    if (selected == glyphs.end()) return;
    const auto zoom = static_cast<float>(size) * scale_ * (64.0f / 55.0f);
    const auto bounds = logical(box);
    const RectF target(bounds.X + (bounds.Width - zoom) / 2, bounds.Y + (bounds.Height - zoom) / 2, zoom, zoom);
    const ColorMatrix colorize{{
        {GetRValue(ink) / 255.0f, 0, 0, 0, 0}, {0, GetGValue(ink) / 255.0f, 0, 0, 0},
        {0, 0, GetBValue(ink) / 255.0f, 0, 0}, {0, 0, 0, 1, 0}, {0, 0, 0, 0, 1}}};
    ImageAttributes attributes;
    attributes.SetColorMatrix(&colorize);
    const auto saved = graphics_->Save();
    if (mirror) {
        graphics_->TranslateTransform(2 * bounds.X + bounds.Width, 0);
        graphics_->ScaleTransform(-1, 1);
    }
    graphics_->DrawImage(artwork_.symbols.get(), target, static_cast<REAL>((selected - glyphs.begin()) * glyphTile),
                         0, glyphTile, glyphTile, UnitPixel, &attributes);
    graphics_->Restore(saved);
}

void Canvas::ribbon(Rect box, COLORREF start, COLORREF end, int opacity, bool reverse, float lift, float spread) {
    const auto rect = logical(box);
    const auto point = [&](float x, float y) -> PointF {
        return {rect.X + x * rect.Width, rect.Y + (y + lift) * rect.Height};
    };
    GraphicsPath curve;
    GraphicsPath light;
    if (reverse) {
        curve.AddBezier(point(-.16f, .9f), point(.16f, .21f), point(.39f, .79f), point(1.07f, .18f));
        curve.AddBezier(point(1.07f, .18f), point(.46f, .98f + spread), point(.15f, .40f), point(-.16f, .9f));
        light.AddBezier(point(-.16f, .9f), point(.16f, .21f), point(.39f, .79f), point(1.07f, .18f));
    } else {
        curve.AddBezier(point(-.1f, .38f), point(.27f, .37f), point(.43f, .99f), point(1.07f, .18f));
        curve.AddBezier(point(1.07f, .18f), point(.55f, 1.07f + spread), point(.35f, .44f), point(-.1f, .38f));
        light.AddBezier(point(-.1f, .38f), point(.27f, .37f), point(.43f, .99f), point(1.07f, .18f));
    }
    LinearGradientBrush brush(rect, color(start, opacity / 3), color(end, opacity), LinearGradientModeHorizontal);
    graphics_->FillPath(&brush, &curve);
    const float bloom[]{20, 12, 6, 2.1f};
    for (const auto thickness : bloom) {
        LinearGradientBrush sheen(rect, color(start, opacity / 10), color(end, opacity / (thickness > 4 ? 12 : 2)),
                                  LinearGradientModeHorizontal);
        Pen glow(&sheen, thickness * scale_);
        graphics_->DrawPath(&glow, &light);
    }
}

void Canvas::aurora(Rect box, Rect logoBox, bool wide) {
    const auto region = logical(box);
    const auto saved = graphics_->Save();
    graphics_->SetClip(region);
    panel(box, 0, RGB(13, 17, 34), RGB(10, 14, 28), CLR_INVALID);
    if (wide) {
        Rect wave{box.x, box.y + 37, box.w, box.h - 33};
        ribbon(wave, RGB(32, 50, 225), RGB(139, 40, 253), 122, false, .05f, .08f);
        ribbon(wave, RGB(39, 60, 245), RGB(196, 88, 255), 106, true, -.03f, .01f);
        ribbon(wave, RGB(68, 48, 213), RGB(144, 57, 255), 63, true, .07f, .06f);
    } else {
        ribbon({box.x - 60, box.y + 5, box.w + 70, 147},
               RGB(61, 37, 157), RGB(150, 47, 244), 85, true, -.05f, .04f);
        Rect wave{box.x - 2, box.y + box.h - 164, box.w + 8, 140};
        ribbon(wave, RGB(53, 51, 244), RGB(172, 64, 255), 118, false, .02f, .07f);
        ribbon(wave, RGB(46, 61, 239), RGB(179, 74, 253), 124, true, .16f, -.04f);
        ribbon(wave, RGB(105, 61, 243), RGB(188, 90, 255), 80, false, .08f, .01f);
    }
    if (artwork_.logo && artwork_.logo->GetLastStatus() == Ok && artwork_.logo->GetHeight() > 0) {
        const auto target = logical(logoBox);
        const float imageWidth = static_cast<float>(artwork_.logo->GetWidth());
        const float imageHeight = static_cast<float>(artwork_.logo->GetHeight());
        const auto scale = std::min(target.Width / imageWidth, target.Height / imageHeight);
        RectF fitted(target.X + (target.Width - imageWidth * scale) / 2, target.Y + (target.Height - imageHeight * scale) / 2,
                     imageWidth * scale, imageHeight * scale);
        graphics_->DrawImage(artwork_.logo.get(), fitted);
    }
    graphics_->Restore(saved);
}

void Canvas::systemIcon(HWND window, Rect box) {
    auto icon = reinterpret_cast<HICON>(SendMessageW(window, WM_GETICON, ICON_SMALL, 0));
    if (!icon) icon = reinterpret_cast<HICON>(GetClassLongPtrW(window, GCLP_HICON));
    if (!icon) return;
    graphics_->Flush(FlushIntentionSync);
    const auto position = pixel(box);
    DrawIconEx(dc_, position.left, position.top, icon, position.right - position.left,
               position.bottom - position.top, 0, nullptr, DI_NORMAL);
}

void Canvas::progress(Rect box, int percent) {
    panel(box, 8, RGB(24, 29, 53), RGB(21, 25, 43), Theme::outline);
    if (percent > 0) {
        auto fill = box;
        fill.w = std::max(3, box.w * percent / 100);
        panel(fill, 8, RGB(170, 102, 255), RGB(129, 57, 244), CLR_INVALID);
    }
}

void Canvas::readyBadge(Rect box) {
    const auto bounds = pixel(box);
    const int pixelWidth = bounds.right - bounds.left;
    const int pixelHeight = bounds.bottom - bounds.top;
    if (pixelWidth <= 0 || pixelHeight <= 0) return;
    if (pixelWidth != artwork_.badgeWidth_ || pixelHeight != artwork_.badgeHeight_) {
        artwork_.badgePixels_ = readyBadge::rasterize(pixelWidth, pixelHeight);
        artwork_.badgeWidth_ = pixelWidth;
        artwork_.badgeHeight_ = pixelHeight;
    }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), pixelWidth, -pixelHeight, 1, 32, BI_RGB};
    graphics_->Flush(FlushIntentionSync);
    SetDIBitsToDevice(dc_, bounds.left, bounds.top, pixelWidth, pixelHeight, 0, 0, 0, pixelHeight,
                      artwork_.badgePixels_.data(), &info, DIB_RGB_COLORS);
}

void Canvas::badge(Rect box, std::wstring_view value) {
    panel(box, 16, RGB(71, 39, 124), RGB(61, 31, 107), CLR_INVALID);
    text(box, value, 15, Theme::text, true, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void Canvas::button(Rect box, std::wstring_view value, bool primary, bool active, bool hovered, bool down, bool focused) {
    const COLORREF base = primary ? RGB(112, 63, 244) : RGB(25, 34, 60);
    const COLORREF top = active ? mix(base, RGB(255, 255, 255), hovered ? 15 : 4) : RGB(25, 28, 44);
    const COLORREF bottom = active ? mix(base, RGB(5, 7, 12), down ? 26 : 5) : RGB(20, 23, 38);
    const COLORREF border = focused && active ? RGB(198, 186, 255) : primary && active ? RGB(135, 92, 253) : Theme::outline;
    panel({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, 10, top, bottom, border);
    text(box, value, 14, active ? Theme::text : RGB(129, 133, 153), primary,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void Canvas::checkbox(Rect box, bool checked, bool enabled, bool focused, bool hovered) {
    const COLORREF violet = hovered ? RGB(154, 96, 255) : RGB(118, 67, 247);
    const auto base = checked && enabled ? violet : Theme::field;
    const auto border = focused ? RGB(207, 196, 255) : checked && enabled ? mix(violet, Theme::text, 19) : Theme::outline;
    panel(box, 4, mix(base, Theme::text, 9), base, border);
    if (checked) drawCheck(box, 17, enabled ? Theme::text : Theme::muted, checkMark::checkboxStroke);
}

}

