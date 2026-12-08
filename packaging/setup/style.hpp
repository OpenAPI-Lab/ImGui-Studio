#pragma once

namespace setup {

inline constexpr int width = 496;
inline constexpr int height = 478;
inline constexpr int captionHeight = 38;
inline constexpr int pageHeight = 372;
inline constexpr int footerY = 416;

enum class Page { Welcome, License, Components, Location, Progress, Finish };

namespace readyBadge {
inline constexpr int size = 36;
inline constexpr int left = 194;
inline constexpr int top = 25;
}

namespace checkMark {
// Tabler Outline "check" (MIT), translated to the center of its visible bounds.
struct Point { float x, y; };
inline constexpr Point points[] = {{-7.5f, 0.f}, {-2.5f, 5.f}, {7.5f, -5.f}};
inline constexpr float viewport = 24.f;
inline constexpr float stroke = 2.f;
inline constexpr float checkboxStroke = 3.f;
}

namespace colors {
inline constexpr unsigned surface = 0x0d111f;
inline constexpr unsigned field = 0x13192b;
inline constexpr unsigned text = 0xf7f7ff;
inline constexpr unsigned muted = 0xcecfe8;
inline constexpr unsigned violet = 0xb1a3ff;
inline constexpr unsigned outline = 0x48527e;
inline constexpr unsigned success = 0x62df5d;
inline constexpr unsigned button = 0x19223c;
inline constexpr unsigned primary = 0x703ff4;
}

}
