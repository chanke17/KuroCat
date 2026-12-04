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

inline float alarmShakeProgress(double elapsed) {
    using namespace kurorig;
    if (elapsed < 0) return 1;
    return static_cast<float>(std::fmod(elapsed, TimerClockAlarmShakeInterval)) / TimerClockAlarmShakeDuration;
}

inline bool alarmShakeActive(double elapsed) {
    return alarmShakeProgress(elapsed) < 1;
}

inline kurorig::Vec2 alarmShake(double elapsed, float carry) {
    using namespace kurorig;
    const float progress = alarmShakeProgress(elapsed);
    if (progress >= 1) return {};
    constexpr float pi = 3.14159265f;
    const float strength = std::sin(progress * pi) * (1 - 0.75f * carry);
    const float swing = std::sin(progress * 6 * pi);
    return {TimerClockAlarmShakeX * strength * swing, -TimerClockAlarmShakeY * strength * std::abs(swing)};
}

struct Placement {
    float x, y, scale, carry;

    float upper() const { return std::max(7.0f, kurorig::TimerClockHandleHeight * carry); }

    float labelY(float bodyHeight, float labelHeight, bool above) const {
        using namespace kurorig;
        return above ? -bodyHeight / 2 - upper() - TimerClockAlarmLabelGap - labelHeight
                     : bodyHeight / 2 + 5 + TimerClockAlarmLabelGap;
    }

    Bounds bounds(float bodyWidth, float bodyHeight, float labelWidth = 0,
                  float labelHeight = kurorig::TimerClockAlarmLabelHeight, bool labelAbove = false, bool shaking = false) const {
        const float xPadding = shaking ? kurorig::TimerClockAlarmShakeX : 0;
        const float yPadding = shaking ? kurorig::TimerClockAlarmShakeY : 0;
        const float w = std::max(bodyWidth + 2 * xPadding, labelWidth);
        float top = -bodyHeight / 2 - upper();
        float bottom = bodyHeight / 2 + 5;
        if (labelWidth > 0) {
            if (labelAbove) top = labelY(bodyHeight, labelHeight, true);
            else bottom = labelY(bodyHeight, labelHeight, false) + labelHeight;
        }
        return {x - w * scale / 2, y + (top - yPadding) * scale, w * scale, (bottom - top + yPadding) * scale};
    }

};

inline Placement placement(bool flipped, float rotationDeg, float lift, Grip mouth, float bodyHeight, float rise = 0) {
    using namespace kurorig;
    float x, y;
    const float angle = rotationDeg * (3.14159265f / 180.0f);
    timerClockCenter(flipped, rotationDeg, x, y, rise);
    if (!mouth) return {x, y, 1, 0};
    const float u = std::clamp((lift - TimerClockCarryTop) / (TimerClockCarryFull - TimerClockCarryTop), 0.0f, 1.0f);
    const float blend = u * u * (3 - 2 * u);
    const float cx = CanvasWidth / 2, cy = CanvasHeight / 2;
    const float sign = flipped ? -1.0f : 1.0f;
    const float dx = (mouth->x - cx) * sign, dy = mouth->y - cy;
    const float fit = 1.0f - std::abs(std::sin(angle)) * 0.14f;
    const float gripX = cx + fit * (dx * std::cos(angle) - dy * std::sin(angle));
    const float gripY = cy + fit * (dx * std::sin(angle) + dy * std::cos(angle));
    const float targetY = gripY + (bodyHeight / 2 + TimerClockHandleHeight - 1) * TimerClockCarryScale;
    return {x + (gripX - x) * blend, y + (targetY - y) * blend, 1 + (TimerClockCarryScale - 1) * blend, blend};
}

inline bool overlapsKeyboard(const Placement& place, const Bounds& item, bool flipped, float rotationDeg) {
    using namespace kurorig;
    const float angle = rotationDeg * (3.14159265f / 180.0f);
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const float fit = 1 - std::abs(sine) * 0.14f;
    const float sign = flipped ? -1.0f : 1.0f;
    const float cx = CanvasWidth / 2, cy = CanvasHeight / 2;
    float left = CanvasWidth, right = 0, top = CanvasHeight, bottom = 0;
    for (float x : {item.x, item.x + item.width}) {
        for (float y : {item.y, item.y + item.height}) {
            const float dx = place.x + x * place.scale - cx, dy = place.y + y * place.scale - cy;
            const float localX = cx + sign * (dx * cosine + dy * sine) / fit;
            const float localY = cy + (dy * cosine - dx * sine) / fit;
            left = std::min(left, localX);
            right = std::max(right, localX);
            top = std::min(top, localY);
            bottom = std::max(bottom, localY);
        }
    }
    return right > TimerClockBreakKeyboardLeft && left < TimerClockBreakKeyboardRight
        && bottom > TimerClockBreakKeyboardTop && top < TimerClockBreakKeyboardBottom;
}

inline bool breakLabelAbove(const Placement& place, float bodyHeight, float labelWidth, bool flipped, float rotationDeg) {
    const float labelHeight = kurorig::TimerClockBreakBadgeHeight;
    return overlapsKeyboard(place, {-labelWidth / 2, place.labelY(bodyHeight, labelHeight, false),
                                    labelWidth, labelHeight}, flipped, rotationDeg);
}

inline Bounds breakFishBounds(float bodyHeight, bool flipped) {
    using namespace kurorig;
    const float reach = TimerClockTreatWidth * 0.85f;
    const float left = TimerClockBreakFishStart - reach;
    const float right = TimerClockBreakFishStart + 3 * TimerClockBreakFishGap + reach;
    return {flipped ? -right : left, bodyHeight / 2 + TimerClockBreakFishBaseGap - TimerClockTreatHeight / 2,
            right - left, TimerClockTreatHeight + 3};
}

inline Placement breakItemsPlacement(const Placement& clock, bool flipped, float rotationDeg, float lift,
                                     Grip mouth, float bodyHeight) {
    using namespace kurorig;
    const auto fish = breakFishBounds(bodyHeight, flipped);
    if (clock.x + fish.x * clock.scale >= 0 && clock.x + (fish.x + fish.width) * clock.scale <= CanvasWidth
        && clock.y + fish.y * clock.scale >= 0 && clock.y + (fish.y + fish.height) * clock.scale <= CanvasHeight
        && !overlapsKeyboard(clock, fish, flipped, rotationDeg)) return clock;
    const float angle = rotationDeg * (3.14159265f / 180.0f);
    const float rise = TimerClockBreakItemsRise + std::abs(std::sin(angle)) * TimerClockBreakItemsRotationClearance;
    return placement(flipped, rotationDeg, lift, mouth, bodyHeight, rise);
}

template <typename Line, typename Ellipse>
void drawBreakItems(float height, bool flipped, Line line, Ellipse ellipse) {
    using namespace kurorig;
    const float shelf = height / 2;
    const auto baked = SkinColor::hex(0xCC854B);
    const auto crust = SkinColor::hex(0x764529);
    const auto cream = SkinColor::hex(0xFFF1CE);

    const auto fish = [&](float x, float y, float side) {
        const float w = TimerClockTreatWidth, h = TimerClockTreatHeight;
        line(x - side * w * 0.28f, y, x - side * w * 0.68f, y - h * 0.32f, h * 0.32f, crust);
        line(x - side * w * 0.28f, y, x - side * w * 0.68f, y + h * 0.32f, h * 0.32f, crust);
        ellipse(x - w / 2, y - h / 2, w, h, crust);
        ellipse(x - w / 2 + 0.55f, y - h / 2 + 0.55f, w - 1.1f, h - 1.1f, baked);
        ellipse(x + side * w * 0.19f - 0.6f, y - 0.9f, 1.2f, 1.2f, cream);
    };
    const float outward = flipped ? -1.0f : 1.0f;
    for (int i = 0; i < 4; ++i) {
        const float x = outward * (TimerClockBreakFishStart + i * TimerClockBreakFishGap);
        const float y = shelf + TimerClockBreakFishBaseGap + (i % 2) * 3;
        fish(x, y, (i % 2 == 0 ? 1 : -1) * outward);
    }
}

struct ClockPalette {
    SkinColor base, face, accent;
};

inline ClockPalette palette(const KeyboardSkinSpec& skin, bool paused) {
    if (paused) return {SkinColor::hex(0x626262), SkinColor::hex(0x303030), SkinColor::hex(0xBEBEBE)};
    return {skin.base, skin.mouseBody, skin.accent};
}

template <typename Rect, typename Ellipse>
void drawCase(float width, float height, bool analogue, float carry, const ClockPalette& colors, Rect rectangle, Ellipse ellipse) {
    const float edge = width / 2, half = height / 2;
    if (carry > 0.1f) {
        const float handle = kurorig::TimerClockHandleHeight * carry;
        rectangle(-4.5f, -half - handle, 9, 2.3f, 1.15f, colors.accent);
        rectangle(-4.5f, -half - handle + 1, 2, handle, 1, colors.accent);
        rectangle(2.5f, -half - handle + 1, 2, handle, 1, colors.accent);
    }
    for (float side : {-1.0f, 1.0f}) {
        rectangle(side * edge * 0.56f - 3, half - 3, 6, analogue ? 8.0f : 6.0f, 2,
                  analogue ? colors.accent : colors.base);
        if (analogue) {
            rectangle(side * edge * 0.51f - 1, -half - 4, 2, 6, 1, colors.accent);
            ellipse(side * edge * 0.51f - 4, -half - 7, 8, 5, colors.accent);
        }
    }
    if (analogue) {
        ellipse(-edge, -half, width, height, colors.accent);
        ellipse(-edge + 2, -half + 2, width - 4, height - 4, colors.base);
        ellipse(-edge + 4, -half + 4, width - 8, height - 8, colors.face);
    } else {
        const float radius = kurorig::TimerClockRadius + 2;
        rectangle(-width * 0.19f, -half - 3, width * 0.38f, 4, 1.5f, colors.accent);
        rectangle(-edge, -half, width, height, radius, colors.base);
        rectangle(-edge + 1.7f, -half + 1.7f, width - 3.4f, height - 3.4f, radius - 1, colors.accent);
        rectangle(-edge + 2.7f, -half + 2.7f, width - 5.4f, height - 5.4f, radius - 2, colors.face);
    }
}

template <typename Line, typename Ellipse>
void drawAnalogue(int seconds, const ClockPalette& colors, Line line, Ellipse ellipse) {
    const auto accent = colors.accent;
    const double target = colors.face.luminance() >= 0.52 ? 0 : 1;
    const double shadeToward = std::abs(accent.luminance() - target) < 0.15 ? 1 - target : target;
    const auto shade = [&](double t) {
        return SkinColor::rgba(accent.r + (shadeToward - accent.r) * t,
                               accent.g + (shadeToward - accent.g) * t,
                               accent.b + (shadeToward - accent.b) * t);
    };
    constexpr float pi = 3.14159265f;
    const auto direction = [=](float turns) {
        const float angle = turns * 2 * pi;
        return kurorig::Vec2{std::sin(angle), -std::cos(angle)};
    };
    const float radius = kurorig::TimerClockAnalogueSize / 2 - 5;
    for (int i = 0; i < 12; ++i) {
        const auto d = direction(i / 12.0f);
        const float inner = radius - (i % 3 == 0 ? 3.2f : 1.8f);
        line(d.x * inner, d.y * inner, d.x * radius, d.y * radius, i % 3 == 0 ? 1.25f : 0.85f, accent);
    }
    const auto hand = [&](float turns, float length, float width, SkinColor color) {
        const auto d = direction(turns);
        line(0, 0, d.x * length, d.y * length, width, color);
    };
    hand((seconds % 60) / 60.0f, radius * 0.89f, 0.9f, shade(0.30));
    hand((seconds % 3600) / 3600.0f, radius * 0.75f, 1.3f, accent);
    hand((seconds % 43200) / 43200.0f, radius * 0.52f, 2.0f, shade(0.60));
    ellipse(-1.5f, -1.5f, 3, 3, accent);
}

template <typename Draw>
void drawDigits(std::string_view text, float width, const ClockPalette& colors, Draw rectangle) {
    using namespace kurorig;
    const auto ink = colors.accent;
    const auto paper = colors.face;
    const auto unlit = SkinColor::rgba(paper.r + (ink.r - paper.r) * 0.13,
                                       paper.g + (ink.g - paper.g) * 0.13,
                                       paper.b + (ink.b - paper.b) * 0.13);
    const float digit = TimerClockDigitWidth, colon = TimerClockColonWidth, gap = TimerClockDigitGap;
    const float height = TimerClockDigitHeight, stroke = TimerClockSegmentWidth;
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
                const auto& s = segments[i];
                rectangle(x + s[0], s[1], s[2], s[3], stroke / 2, mask & (1u << i) ? ink : unlit);
            }
            x += digit + gap;
        }
    }
}

} // namespace timer_clock
