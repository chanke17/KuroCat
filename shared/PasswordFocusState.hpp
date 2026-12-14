// Platform-independent AT-SPI / X11 active-window focus state machine for Linux PasswordFocus.
// Header-only, C++17, zero external deps (so macOS/Windows/Linux C++ unit tests can verify
// window-ID deduplication, late PropertyNotify handling, and in-flight GetRole requery safety).
#pragma once
#include <cstdint>
#include <string>

namespace kuro_focus {

enum class WindowChangeAction {
    Ignored = 0,     // Duplicate/late notification for the same active window, or initial baseline capture
    Cleared = 1,     // Genuine switch away from stale element -> cleared safely
    RequeryRole = 2  // Genuine switch arrived while an AT-SPI query is in-flight/just-focused -> re-issue GetRole
};

class PasswordFocusState {
public:
    static constexpr uint32_t PasswordTextRole = 40; // ATSPI_ROLE_PASSWORD_TEXT
    static constexpr uint64_t FocusRaceGraceMs = 150;

    bool isPassword() const { return password_; }
    bool suppressKeyVisuals() const { return pending_ || password_; }
    bool isPending() const { return pending_; }
    unsigned generation() const { return generation_; }
    const std::string& sender() const { return sender_; }
    const std::string& path() const { return path_; }
    uint64_t lastActiveWindow() const { return lastActiveWindow_; }
    bool hasActiveWindow() const { return hasActiveWindow_; }

    void clear() {
        ++generation_;
        sender_.clear();
        path_.clear();
        pending_ = false;
        password_ = false;
    }

    /// Captures the initial baseline active X11 window without disturbing existing AT-SPI state.
    void seedActiveWindow(uint64_t winId) {
        lastActiveWindow_ = winId;
        hasActiveWindow_ = true;
    }

    /// Records a newly focused AT-SPI accessible object and returns the generation token
    /// for its asynchronous GetRole call.
    unsigned onFocusGained(const std::string& sender, const std::string& path, uint64_t nowMs) {
        if (sender_ != sender || path_ != path) {
            password_ = false;
        }
        sender_ = sender;
        path_ = path;
        pending_ = true;
        lastFocusGainedMs_ = nowMs;
        return ++generation_;
    }

    void onFocusLost(const std::string& sender, const std::string& path) {
        if (sender_ == sender && path_ == path) clear();
    }

    void onWindowDeactivate(const std::string& sender) {
        if (sender_ == sender) clear();
    }

    void onOwnerVanished(const std::string& sender) {
        if (!sender_.empty() && sender_ == sender) clear();
    }

    /// Applies an asynchronous GetRole reply if its generation still matches.
    bool onRoleResult(unsigned replyGeneration, uint32_t role) {
        if (replyGeneration != generation_) return false;
        password_ = (role == PasswordTextRole);
        pending_ = false;
        return true;
    }

    /// Handles an X11 `_NET_ACTIVE_WINDOW` change notification, deduplicated by actual Window ID.
    /// - Duplicate or late notifications for the same active window are ignored so in-flight
    ///   AT-SPI queries are never dropped.
    /// - When the active window genuinely changes while an AT-SPI query is in-flight (or within
    ///   the AT-SPI-beats-X11 race grace window), preserves the saved AT-SPI target, bumps the
    ///   generation, and asks the caller to re-issue GetRole so password detection is never lost.
    /// - Otherwise clears stale password focus (e.g., switching to a non-AT-SPI application).
    WindowChangeAction onActiveWindowChanged(uint64_t newWinId, uint64_t nowMs, unsigned* requeryGenOut = nullptr) {
        if (!hasActiveWindow_) {
            lastActiveWindow_ = newWinId;
            hasActiveWindow_ = true;
            return WindowChangeAction::Ignored;
        }
        if (newWinId == lastActiveWindow_) {
            return WindowChangeAction::Ignored;
        }
        lastActiveWindow_ = newWinId;

        const bool hasTarget = !sender_.empty() && !path_.empty();
        const bool withinRaceWindow = (nowMs >= lastFocusGainedMs_) && ((nowMs - lastFocusGainedMs_) <= FocusRaceGraceMs);
        if (hasTarget && (pending_ || (password_ && withinRaceWindow))) {
            password_ = false;
            pending_ = true;
            const unsigned gen = ++generation_;
            if (requeryGenOut) *requeryGenOut = gen;
            return WindowChangeAction::RequeryRole;
        }
        if (password_ || pending_ || hasTarget) {
            clear();
        }
        return WindowChangeAction::Cleared;
    }

private:
    std::string sender_;
    std::string path_;
    unsigned generation_ = 0;
    bool password_ = false;
    bool pending_ = false;
    uint64_t lastFocusGainedMs_ = 0;
    uint64_t lastActiveWindow_ = 0;
    bool hasActiveWindow_ = false;
};

} // namespace kuro_focus
