// Platform-independent AT-SPI / X11 active-window focus state machine for Linux PasswordFocus.
// Header-only, C++17, zero external deps (so macOS/Windows/Linux C++ unit tests can verify
// window-ID deduplication, authoritative GetState verification, and generation isolation).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace kuro_focus {

enum class WindowChangeAction {
    Ignored = 0,     // Duplicate/late notification for the same active window, or idle baseline capture
    Cleared = 1,     // Genuine switch with no active password/pending target -> cleared safely
    VerifyFocus = 2  // Active/pending target exists across window change -> verify ATSPI_STATE_FOCUSED via GetState
};

class PasswordFocusState {
public:
    // From upstream GNOME/at-spi2-core atspi/atspi-constants.h:
    // - AtspiRole: ATSPI_ROLE_PASSWORD_TEXT = 40
    // - AtspiStateType (0-based from ATSPI_STATE_INVALID = 0):
    //   0 INVALID, 1 ACTIVE, 2 ARMED, 3 BUSY, 4 CHECKED, 5 COLLAPSED, 6 DEFUNCT,
    //   7 EDITABLE, 8 ENABLED, 9 EXPANDABLE, 10 EXPANDED, 11 FOCUSABLE, 12 FOCUSED.
    // D-Bus Accessible.GetState() returns "(au)" packed little-endian 32-bit words
    // (word = bit / 32, mask = 1u << (bit % 32); see atspi/atspi-misc.c _atspi_dbus_set_state).
    static constexpr uint32_t PasswordTextRole = 40;
    static constexpr uint32_t FocusedStateBit = 12;

    static bool stateBitSetContains(const uint32_t* words, size_t wordCount, uint32_t stateBit) {
        if (!words) return false;
        const size_t word = static_cast<size_t>(stateBit / 32u);
        const uint32_t mask = 1u << (stateBit % 32u);
        return word < wordCount && (words[word] & mask) != 0u;
    }

    bool isPassword() const { return password_; }
    bool suppressKeyVisuals() const { return pending_ || verifying_ || password_; }
    bool isPending() const { return pending_; }
    bool isVerifying() const { return verifying_; }
    bool isRoleConfirmed() const { return roleConfirmed_; }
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
        verifying_ = false;
        roleConfirmed_ = false;
        password_ = false;
    }

    /// Captures the initial baseline active X11 window without disturbing existing AT-SPI state.
    void seedActiveWindow(uint64_t winId) {
        lastActiveWindow_ = winId;
        hasActiveWindow_ = true;
    }

    /// Resets X11 active-window tracking when the root PropertyNotify filter is uninstalled.
    void resetActiveWindowTracking() {
        lastActiveWindow_ = 0;
        hasActiveWindow_ = false;
    }

    /// Records a newly focused AT-SPI accessible object and returns the generation token
    /// for its asynchronous GetRole call.
    unsigned onFocusGained(const std::string& sender, const std::string& path) {
        if (sender_ != sender || path_ != path) {
            password_ = false;
        }
        sender_ = sender;
        path_ = path;
        roleConfirmed_ = false;
        pending_ = true;
        verifying_ = false;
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

    /// Applies an asynchronous GetRole reply if its generation still matches and we are awaiting a role.
    bool onRoleResult(unsigned replyGeneration, uint32_t role) {
        if (replyGeneration != generation_ || verifying_ || !pending_) return false;
        roleConfirmed_ = true;
        password_ = (role == PasswordTextRole);
        pending_ = false;
        return true;
    }

    /// Applies an asynchronous Accessible.GetState() verification reply after an active-window change.
    /// - Stale replies (generation mismatch or no longer verifying) are discarded.
    /// - If the saved target no longer has ATSPI_STATE_FOCUSED (or the IPC failed/timed out),
    ///   clears all password protection immediately.
    /// - If the saved target is still focused:
    ///   - when role was already confirmed, preserves `password_` and clears `verifying_`/`pending_`;
    ///   - when role was not yet confirmed, clears `verifying_`, keeps `pending_ = true`, and sets
    ///     `*needRoleOut = true` so the caller chains GetRole under the same generation.
    bool onVerifyStateResult(unsigned replyGeneration, bool hasFocusedState, bool* needRoleOut = nullptr) {
        if (needRoleOut) *needRoleOut = false;
        if (replyGeneration != generation_ || !verifying_) return false;
        if (!hasFocusedState) {
            clear();
            return true;
        }
        verifying_ = false;
        if (roleConfirmed_) {
            pending_ = false;
        } else {
            pending_ = true;
            if (needRoleOut) *needRoleOut = true;
        }
        return true;
    }

    /// Handles an X11 `_NET_ACTIVE_WINDOW` change notification, deduplicated by actual Window ID.
    /// - Duplicate or late notifications for the same active window are ignored so in-flight
    ///   or confirmed AT-SPI state is never disturbed.
    /// - When the active window changes while a password/pending target is tracked, keeps
    ///   existing protection (`password_`, `suppressKeyVisuals()`) intact during authoritative
    ///   verification, bumps `generation_`, sets `verifying_ = true`, and returns `VerifyFocus`.
    /// - Otherwise clears any non-password target and returns `Cleared` (or `Ignored` on idle
    ///   baseline capture).
    WindowChangeAction onActiveWindowChanged(uint64_t newWinId, unsigned* verifyGenOut = nullptr) {
        if (hasActiveWindow_ && newWinId == lastActiveWindow_) {
            return WindowChangeAction::Ignored;
        }
        const bool hadBaseline = hasActiveWindow_;
        lastActiveWindow_ = newWinId;
        hasActiveWindow_ = true;

        const bool hasTarget = !sender_.empty() && !path_.empty();
        if (hasTarget && (password_ || pending_ || verifying_)) {
            verifying_ = true;
            const unsigned gen = ++generation_;
            if (verifyGenOut) *verifyGenOut = gen;
            return WindowChangeAction::VerifyFocus;
        }
        if (!hadBaseline) {
            return WindowChangeAction::Ignored;
        }
        if (password_ || pending_ || verifying_ || hasTarget) {
            clear();
        }
        return WindowChangeAction::Cleared;
    }

private:
    std::string sender_;
    std::string path_;
    unsigned generation_ = 0;
    bool password_ = false;
    bool roleConfirmed_ = false;
    bool pending_ = false;
    bool verifying_ = false;
    uint64_t lastActiveWindow_ = 0;
    bool hasActiveWindow_ = false;
};

} // namespace kuro_focus
