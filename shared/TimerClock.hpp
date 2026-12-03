#pragma once

#include <optional>
#include <string_view>
#include "KeyboardSkinSpec.hpp"
#include "Rig.hpp"

namespace timer_clock {

inline float widthFor(std::string_view text) {
    using namespace kurorig;
    float width = 2 * TimerClockPadding - TimerClockDigitGap;
    for (const char c : text) width += (c == ':' ? TimerClockColonWidth : TimerClockDigitWidth) + TimerClockDigitGap;
    return width;
}

struct Bounds {
    float x, y, width, height;

    bool operator==(const Bounds& other) const {
        return x == other.x && y == other.y && width == other.width && height == other.height;
    }

    bool operator!=(const Bounds& other) const { return !(*this == other); }

    bool contains(float px, float py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

using Grip = std::optional<kurorig::Vec2>;

struct Placement {
    float x, y, scale, carry;

    Bounds bounds(float bodyWidth, float bodyHeight, float labelWidth = 0) const {
        using namespace kurorig;
        const float w = std::max(bodyWidth, labelWidth);
        const float top = std::max(7.0f, TimerClockHandleHeight * carry);
        const float h = bodyHeight + top + 5 + (labelWidth > 0 ? TimerClockAlarmLabelGap + TimerClockAlarmLabelHeight : 0);
        return {x - w * scale / 2, y - (bodyHeight / 2 + top) * scale, w * scale, h * scale};
    }
};

inline Placement placement(bool flipped, float rotationDeg, float lift, Grip mouth, float bodyHeight) {
    using namespace kurorig;
    float x, y;
    timerClockCenter(flipped, rotationDeg, x, y);
    if (!mouth) return {x, y, 1, 0};
    const float u = std::clamp((lift - TimerClockCarryTop) / (TimerClockCarryFull - TimerClockCarryTop), 0.0f, 1.0f);
    const float blend = u * u * (3 - 2 * u);
    const float cx = CanvasWidth / 2, cy = CanvasHeight / 2;
    const float sign = flipped ? -1.0f : 1.0f;
    const float dx = (mouth->x - cx) * sign, dy = mouth->y - cy;
    const float angle = rotationDeg * (3.14159265f / 180.0f);
    const float fit = 1.0f - std::abs(std::sin(angle)) * 0.14f;
    const float gripX = cx + fit * (dx * std::cos(angle) - dy * std::sin(angle));
    const float gripY = cy + fit * (dx * std::sin(angle) + dy * std::cos(angle));
    const float targetY = gripY + (bodyHeight / 2 + TimerClockHandleHeight - 1) * TimerClockCarryScale;
    return {x + (gripX - x) * blend, y + (targetY - y) * blend, 1 + (TimerClockCarryScale - 1) * blend, blend};
}

struct Palette {
    SkinColor shell, screen, ink, dial, marks, trim;
};

inline Palette palette(const KeyboardSkinSpec& key, bool alarm) {
    const auto mix = [](SkinColor a, SkinColor b, double t) {
        return SkinColor::rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t);
    };
    const auto screen = mix(key.base, SkinColor::hex(0x111216), 0.72);
    const auto dial = mix(key.key, key.deck, 0.16);
    const auto marks = SkinColor::hex(dial.luminance() > 0.48 ? 0x242423 : 0xF7F3E5);
    return {key.key, screen, key.accent.luminance() > 0.36 ? key.accent : mix(key.accent, SkinColor::hex(0xFFF8EA), 0.62),
            dial, marks, alarm ? mix(key.accent, marks, 0.32) : key.accent};
}

template <typename Line, typename Ellipse>
void drawTreats(float width, float height, Line line, Ellipse ellipse) {
    using namespace kurorig;
    const auto baked = SkinColor::hex(0xB76A37);
    const auto edge = SkinColor::hex(0x794522);
    const auto highlight = SkinColor::hex(0xE8AC68);
    const auto fish = [&](float x, float y, float scale, float side) {
        const float w = TimerClockTreatWidth * scale, h = TimerClockTreatHeight * scale;
        line(x - side * w * 0.28f, y, x - side * w * 0.68f, y - h * 0.32f, h * 0.32f, edge);
        line(x - side * w * 0.28f, y, x - side * w * 0.68f, y + h * 0.32f, h * 0.32f, edge);
        ellipse(x - w / 2, y - h / 2, w, h, edge);
        ellipse(x - w / 2 + 0.55f, y - h / 2 + 0.55f, w - 1.1f, h - 1.1f, baked);
        ellipse(x + side * w * 0.19f - 0.6f, y - 0.9f, 1.2f, 1.2f, highlight);
    };
    fish(-width / 2 - TimerClockTreatSpacing, height / 2 - 2, 0.90f, 1);
    fish(width / 2 + TimerClockTreatSpacing, height / 2 + 1, 1.05f, -1);
    fish(width / 2 + TimerClockTreatSpacing * 1.5f, height / 2 - 9, 0.72f, -1);
}

template <typename Rect, typename Ellipse>
void drawCase(float width, float height, bool analogue, float carry, const Palette& colors, Rect rectangle, Ellipse ellipse) {
    const float edge = width / 2, half = height / 2;
    if (carry > 0.1f) {
        const float handle = kurorig::TimerClockHandleHeight * carry;
        rectangle(-4.5f, -half - handle, 9, 2.3f, 1.15f, colors.trim);
        rectangle(-4.5f, -half - handle + 1, 2, handle, 1, colors.trim);
        rectangle(2.5f, -half - handle + 1, 2, handle, 1, colors.trim);
    }
    for (float side : {-1.0f, 1.0f}) {
        rectangle(side * edge * 0.56f - 3, half - 3, 6, 8, 2, colors.trim);
        rectangle(side * edge * 0.51f - 1, -half - 4, 2, 6, 1, colors.trim);
        ellipse(side * edge * 0.51f - 4, -half - 7, 8, 5, colors.trim);
    }
    if (analogue) {
        ellipse(-edge, -half, width, height, colors.trim);
        ellipse(-edge + 2, -half + 2, width - 4, height - 4, colors.shell);
        ellipse(-edge + 4, -half + 4, width - 8, height - 8, colors.dial);
    } else {
        const float radius = kurorig::TimerClockRadius + 1;
        rectangle(-edge, -half, width, height, radius, colors.trim);
        rectangle(-edge + 1, -half + 1, width - 2, height - 2, radius - 1, colors.shell);
        rectangle(-edge + 3, -half + 3, width - 6, height - 6, radius - 2, colors.screen);
    }
}

template <typename Line, typename Ellipse>
void drawAnalogue(int seconds, const Palette& colors, Line line, Ellipse ellipse) {
    constexpr float pi = 3.14159265f;
    const auto direction = [=](float turns) {
        const float angle = turns * 2 * pi;
        return kurorig::Vec2{std::sin(angle), -std::cos(angle)};
    };
    const float radius = kurorig::TimerClockAnalogueSize / 2 - 5;
    for (int i = 0; i < 12; ++i) {
        const auto d = direction(i / 12.0f);
        const float inner = radius - (i % 3 == 0 ? 3.2f : 1.8f);
        line(d.x * inner, d.y * inner, d.x * radius, d.y * radius, i % 3 == 0 ? 1.25f : 0.85f, colors.marks);
    }
    const auto hand = [&](float turns, float length, float width, SkinColor color) {
        const auto d = direction(turns);
        line(0, 0, d.x * length, d.y * length, width, color);
    };
    hand((seconds % 43200) / 43200.0f, radius * 0.52f, 2.0f, colors.marks);
    hand((seconds % 3600) / 3600.0f, radius * 0.75f, 1.3f, colors.marks);
    hand((seconds % 60) / 60.0f, radius * 0.89f, 0.9f, colors.trim);
    ellipse(-1.5f, -1.5f, 3, 3, colors.trim);
}

template <typename Draw>
void drawDigits(std::string_view text, SkinColor ink, Draw rectangle) {
    using namespace kurorig;
    const float digit = TimerClockDigitWidth, colon = TimerClockColonWidth, gap = TimerClockDigitGap;
    const float height = TimerClockDigitHeight, stroke = TimerClockSegmentWidth;
    const float width = widthFor(text);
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

} // namespace timer_clock
