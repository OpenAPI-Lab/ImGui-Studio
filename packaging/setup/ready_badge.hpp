#pragma once

#include "style.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace setup::readyBadge {

namespace detail {

inline bool onCheckSegment(double x, double y, checkMark::Point start, checkMark::Point end) {
    constexpr double scale = 22.0 / checkMark::viewport;
    constexpr double radius = checkMark::stroke * scale / 2;
    const auto dx = (end.x - start.x) * scale;
    const auto dy = (end.y - start.y) * scale;
    x -= start.x * scale;
    y -= start.y * scale;
    const auto t = std::clamp((x * dx + y * dy) / (dx * dx + dy * dy), 0.0, 1.0);
    x -= t * dx;
    y -= t * dy;
    return x * x + y * y <= radius * radius;
}

inline bool covers(double x, double y) {
    constexpr double outer = 17.5;
    constexpr double inner = 15.5;
    const auto distance = x * x + y * y;
    return (distance >= inner * inner && distance <= outer * outer) ||
           onCheckSegment(x, y, checkMark::points[0], checkMark::points[1]) ||
           onCheckSegment(x, y, checkMark::points[1], checkMark::points[2]);
}

} // namespace detail

// Both installers present these opaque ARGB pixels at framebuffer resolution.
// The finish badge sits on the shared Studio surface on every platform.
inline std::vector<std::uint32_t> rasterize(int pixelWidth, int pixelHeight) {
    constexpr int samples = 8;
    constexpr int totalSamples = samples * samples;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(pixelWidth) * pixelHeight);
    for (int row = 0; row < pixelHeight; ++row) {
        for (int column = 0; column < pixelWidth; ++column) {
            unsigned coverage = 0;
            for (int sy = 0; sy < samples; ++sy) {
                const auto y = (row + (sy + .5) / samples) * size / pixelHeight - size / 2.0;
                for (int sx = 0; sx < samples; ++sx) {
                    const auto x = (column + (sx + .5) / samples) * size / pixelWidth - size / 2.0;
                    coverage += detail::covers(x, y);
                }
            }
            const auto blend = [coverage](unsigned shift) {
                const auto base = (colors::surface >> shift) & 255;
                const auto ink = (colors::success >> shift) & 255;
                return ((base * (totalSamples - coverage) + ink * coverage + totalSamples / 2) / totalSamples) << shift;
            };
            pixels[static_cast<std::size_t>(row) * pixelWidth + column] = 0xff000000u | blend(16) | blend(8) | blend(0);
        }
    }
    return pixels;
}

} // namespace setup::readyBadge
