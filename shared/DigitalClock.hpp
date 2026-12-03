#pragma once

#include <string_view>
#include "Rig.hpp"

namespace digital_clock {

inline float widthFor(std::string_view text) {
    using namespace kurorig;
    float width = 2 * TimerClockPadding - TimerClockDigitGap;
    for (const char c : text) width += (c == ':' ? TimerClockColonWidth : TimerClockDigitWidth) + TimerClockDigitGap;
    return width;
}

struct Bounds {
    float x, y, width, height;

    bool contains(float px, float py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

inline Bounds alarmBounds(bool flipped, float rotationDeg) {
    float x, y;
    kurorig::timerClockCenter(flipped, rotationDeg, x, y);
    const float width = widthFor("00:00");
    const float height = kurorig::TimerClockHeight;
    return {x - width / 2, y - height / 2, width, height};
}

template <typename Draw>
void draw(std::string_view text, bool alarm, Draw rectangle) {
    using namespace kurorig;
    const float digit = TimerClockDigitWidth, colon = TimerClockColonWidth, gap = TimerClockDigitGap;
    const float height = TimerClockDigitHeight, stroke = TimerClockSegmentWidth;
    const float width = widthFor(text);
    constexpr float border = TimerClockBorder;
    constexpr float radius = TimerClockRadius;
    rectangle(-width / 2, -TimerClockHeight / 2, width, TimerClockHeight, radius, alarm ? 0xFC776B : 0xC78276);
    rectangle(-width / 2 + border, -TimerClockHeight / 2 + border,
              width - 2 * border, TimerClockHeight - 2 * border, radius - border, 0x272331);

    const unsigned ink = alarm ? 0xFFAA96 : 0xFFF0D9;
    const float top = -height / 2, half = height / 2;
    const float right = digit - stroke, middle = digit - 2 * stroke;
    const float side = half - stroke;
    const float segments[][4] = {
        {stroke, top, middle, stroke}, {right, top + stroke / 2, stroke, side},
        {right, stroke / 2, stroke, side}, {stroke, half - stroke, middle, stroke},
        {0, stroke / 2, stroke, side}, {0, top + stroke / 2, stroke, side},
        {stroke, -stroke / 2, middle, stroke}
    };
    float x = -width / 2 + TimerClockPadding;
    for (char c : text) {
        if (c == ':') {
            rectangle(x, -3, colon, colon, colon / 2, ink);
            rectangle(x, 1.2f, colon, colon, colon / 2, ink);
            x += colon + gap;
        } else {
            const unsigned mask = TimerClockDigitMasks[c - '0'];
            for (unsigned i = 0; i < 7; ++i) {
                if (!(mask & (1u << i))) continue;
                const auto& s = segments[i];
                rectangle(x + s[0], s[1], s[2], s[3], stroke / 2, ink);
            }
            x += digit + gap;
        }
    }
}

} // namespace digital_clock
