// UxBehavior.hpp — Shared v1.10.0 UX & Game-Mode policy helpers (Windows / Linux / C++17 tests).
// Sources/CatPhysics.swift mirrors these exact constants and state-machine rules for macOS.
// Zero external dependencies, C++17 header-only.
#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

namespace kuro_ux {

// Hold-mouse behavior (#93 & Discussion #129):
//   0 = Auto (hold mouse while recently moved/clicked; exact pre-v1.10 behavior)
//   1 = Always (keep paw on mouse whenever idle/not typing a left-side key)
//   2 = Never (never reach for the mouse)
enum class MouseHoldMode : int {
    Auto = 0,
    Always = 1,
    Never = 2
};

inline MouseHoldMode clampMouseHoldMode(int raw) {
    if (raw == 1) return MouseHoldMode::Always;
    if (raw == 2) return MouseHoldMode::Never;
    return MouseHoldMode::Auto;
}

// Auto-sleep idle delay tiers (Discussion #129):
//   0 = Default (45s sleep start, 42s yawn; 100% matches existing CatPhysics)
//   1 = Long (180s / 3 min)
//   2 = VeryLong (300s / 5 min)
//   3 = Never (never auto-sleep or yawn from idleness)
enum class SleepDelayMode : int {
    Default = 0,
    Long = 1,
    VeryLong = 2,
    Never = 3
};

inline SleepDelayMode clampSleepDelayMode(int raw) {
    if (raw >= 0 && raw <= 3) return static_cast<SleepDelayMode>(raw);
    return SleepDelayMode::Default;
}

inline bool sleepDelayEnabled(SleepDelayMode mode) {
    return mode != SleepDelayMode::Never;
}

inline double sleepStartSeconds(SleepDelayMode mode) {
    switch (mode) {
        case SleepDelayMode::Default:  return 45.0;
        case SleepDelayMode::Long:     return 180.0;
        case SleepDelayMode::VeryLong: return 300.0;
        case SleepDelayMode::Never:    return 0.0;
    }
    return 45.0;
}

inline double yawnStartSeconds(SleepDelayMode mode) {
    switch (mode) {
        case SleepDelayMode::Default:  return 42.0;
        case SleepDelayMode::Long:     return 177.0;
        case SleepDelayMode::VeryLong: return 297.0;
        case SleepDelayMode::Never:    return 0.0;
    }
    return 42.0;
}

// Floating keycap / mouse / gamepad badge scale percentage (#191 / #122).
constexpr int kKeyBadgeScaleMinPct = 75;
constexpr int kKeyBadgeScaleMaxPct = 200;
constexpr int kKeyBadgeScaleDefaultPct = 100;

inline int clampKeyBadgeScalePct(int pct) {
    return std::clamp(pct, kKeyBadgeScaleMinPct, kKeyBadgeScaleMaxPct);
}

inline float keyBadgeScaleFactor(int pct) {
    return static_cast<float>(clampKeyBadgeScalePct(pct)) / 100.0f;
}

struct BadgePoint {
    float x = 0.0f;
    float y = 0.0f;
};

// Keep scaled badges inside the logical 360x320 canvas so 150%-200% badges never clip off-edge.
inline BadgePoint clampBadgeCenter(float x, float y, float halfW, float halfH,
                                   float canvasW = 360.0f, float canvasH = 320.0f) {
    const float marginX = std::min(halfW + 3.0f, canvasW * 0.48f);
    const float marginY = std::min(halfH + 4.0f, canvasH * 0.48f);
    return {
        std::clamp(x, marginX, canvasW - marginX),
        std::clamp(y, marginY, canvasH - marginY)
    };
}

// Runtime effective behavior resolved from user persisted settings + temporary Game Mode overlay
// + live media/fullscreen signals. NEVER mutates persisted settings.
struct EffectiveBehavior {
    MouseHoldMode mouseHoldMode = MouseHoldMode::Auto;
    bool lockGazeCenter = false;
    bool suppressPurr = false;
};

inline EffectiveBehavior resolveEffectiveBehavior(
    MouseHoldMode userMouseHold,
    bool userLockGazeCenter,
    bool gameModeActive,
    bool autoMutePurrOnMediaOrGame,
    bool isMediaPlaying,
    bool isFullscreenApp)
{
    EffectiveBehavior out;
    out.mouseHoldMode = gameModeActive
        ? MouseHoldMode::Always
        : clampMouseHoldMode(static_cast<int>(userMouseHold));
    out.lockGazeCenter = gameModeActive ? true : userLockGazeCenter;
    out.suppressPurr = gameModeActive || (autoMutePurrOnMediaOrGame && (isMediaPlaying || isFullscreenApp));
    return out;
}

struct MouseHoldActivity {
    bool recent = false;
    bool activelyUsed = false;
};

inline MouseHoldActivity resolveMouseHoldActivity(MouseHoldMode mode,
                                                  bool rawMouseRecent,
                                                  bool rawMouseActivelyUsed) {
    switch (mode) {
        case MouseHoldMode::Always: return { true, true };
        case MouseHoldMode::Never:  return { false, false };
        case MouseHoldMode::Auto:
        default:                    return { rawMouseRecent, rawMouseActivelyUsed };
    }
}

// In Always mode the viewer-left paw stays on the mouse: every key goes to the right paw
// (or hind foot/tail) instead of stealing the mouse paw (#202).
inline bool mousePawLocked(MouseHoldMode mode) {
    return mode == MouseHoldMode::Always;
}

// Custom "Lock Eyes" target (#202). Canonical units: -1..1, +X = viewer right, +Y = screen down.
// All three physics engines use +Y down for lookTargetY / headPitch.
constexpr float kLockGazeLimit = 1.0f;

inline float clampLockGazeAxis(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, -kLockGazeLimit, kLockGazeLimit);
}

// Cat-view pointer (#92): the mini mouse is rotated 180° to face the cat, so the user asked for
// an option to move it in the cat's own up/down/left/right sense (opposite to the cursor).
inline float pointerDirectionSign(bool catViewPointer) {
    return catViewPointer ? -1.0f : 1.0f;
}

// Ensure background media / fullscreen detection stays active when purr auto-mute needs it,
// even if the user disabled visual headphones or fullscreen auto-hide.
inline bool shouldPollMusic(bool autoHeadphonesOnMusic, int purrMode, bool autoMutePurrOnMediaOrGame) {
    return autoHeadphonesOnMusic || (purrMode != 0 && autoMutePurrOnMediaOrGame);
}

inline bool shouldPollFullscreen(bool autoHideFullscreen, bool obsHideDesktop,
                                 int purrMode, bool autoMutePurrOnMediaOrGame) {
    return (autoHideFullscreen && !obsHideDesktop) || (purrMode != 0 && autoMutePurrOnMediaOrGame);
}

}  // namespace kuro_ux
