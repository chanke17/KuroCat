#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

struct PomodoroSettings {
    static constexpr int maxPhaseMinutes = 180;
    static constexpr int maxRounds = 12;

    int focusMinutes = 25;
    int shortBreakMinutes = 5;
    int longBreakMinutes = 15;
    int rounds = 4;

    bool valid() const {
        const auto validMinutes = [](int minutes) { return minutes >= 1 && minutes <= maxPhaseMinutes; };
        return validMinutes(focusMinutes) && validMinutes(shortBreakMinutes) && validMinutes(longBreakMinutes)
            && rounds >= 1 && rounds <= maxRounds;
    }
};

class FocusTimer {
public:
    enum class Phase { Countdown, Stopwatch, Focus, ShortBreak, LongBreak };
    enum class State { Idle, Running, Paused, Ready, Finished };
    static constexpr int maxMinutes = 1440;

    static std::string durationText(int minutes) {
        return std::to_string(minutes / 60) + ":" + twoDigits(minutes % 60);
    }

    // Return zero for invalid input. Timer durations always have at least one minute.
    static int parseDuration(std::string_view text, int maximum = maxMinutes) {
        constexpr std::string_view whitespace = " \t\r\n";
        const auto first = text.find_first_not_of(whitespace);
        if (first == std::string_view::npos) return 0;
        text = text.substr(first, text.find_last_not_of(whitespace) - first + 1);
        const auto colon = text.find(':');
        if ((colon != 1 && colon != 2) || text.size() != colon + 3) return 0;
        int hours = 0;
        for (size_t i = 0; i < colon; ++i) {
            if (text[i] < '0' || text[i] > '9') return 0;
            hours = hours * 10 + text[i] - '0';
        }
        const char tens = text[colon + 1], ones = text[colon + 2];
        if (tens < '0' || tens > '5' || ones < '0' || ones > '9') return 0;
        const int minutes = hours * 60 + (tens - '0') * 10 + (ones - '0');
        return minutes <= maximum ? minutes : 0;
    }

    State state() const { return state_; }
    bool alarmPending() const { return alarmPending_; }
    bool showsClock() const { return alarmPending_ || state_ == State::Running || state_ == State::Paused; }
    bool isBreak() const {
        return (state_ == State::Running || state_ == State::Paused)
            && (phase_ == Phase::ShortBreak || phase_ == Phase::LongBreak);
    }

    bool beginClockAcknowledgement(double now, double doubleClickInterval) {
        if (!alarmPending_ || clockAcknowledgement_ > 0) return false;
        clockAcknowledgement_ = now + doubleClickInterval;
        return true;
    }

    bool acknowledgeClockIfDue(double now) {
        return clockAcknowledgement_ > 0 && now >= clockAcknowledgement_ && acknowledge(now);
    }

    bool takeMeow(double now, bool muted = false) {
        if (muted || !alarmPending_ || clockAcknowledgement_ > 0 || now < nextMeow_) return false;
        nextMeow_ = now + 3.0;
        return true;
    }

    bool acknowledge(double now) {
        if (!alarmPending_) return false;
        alarmPending_ = false;
        clockAcknowledgement_ = 0;
        if (state_ == State::Ready) start(phaseMinutes(), now);
        else state_ = State::Idle;
        return true;
    }

    Phase phase() const { return phase_; }
    int round() const { return round_; }
    int roundsPerCycle() const { return pomodoro_.rounds; }
    int phaseMinutes() const {
        switch (phase_) {
            case Phase::Focus: return pomodoro_.focusMinutes;
            case Phase::ShortBreak: return pomodoro_.shortBreakMinutes;
            case Phase::LongBreak: return pomodoro_.longBreakMinutes;
            case Phase::Countdown:
            case Phase::Stopwatch: return 0;
        }
        return 0;
    }

    bool startCountdown(int minutes, double now) {
        if (state_ != State::Idle) return false;
        if (minutes < 1 || minutes > maxMinutes) return false;
        phase_ = Phase::Countdown;
        start(minutes, now);
        return true;
    }

    void startPomodoro(double now, const PomodoroSettings& settings = {}) {
        if (state_ != State::Idle) return;
        if (!settings.valid()) return;
        pomodoro_ = settings;
        round_ = 1;
        phase_ = Phase::Focus;
        start(phaseMinutes(), now);
    }

    void startStopwatch(double now) {
        if (state_ != State::Idle) return;
        phase_ = Phase::Stopwatch;
        stopwatchStartedAt_ = now;
        state_ = State::Running;
    }

    void resetStopwatch(double now) {
        if (phase_ != Phase::Stopwatch) return;
        stopwatchStartedAt_ = now;
        pausedSeconds_ = 0;
    }

    void pause(double now) {
        if (state_ != State::Running) return;
        if (phase_ == Phase::Stopwatch) {
            pausedSeconds_ = std::max(0.0, now - stopwatchStartedAt_);
        } else {
            if (now >= deadline_) return;
            pausedSeconds_ = deadline_ - now;
        }
        state_ = State::Paused;
    }

    void resume(double now) {
        if (state_ != State::Paused) return;
        if (phase_ == Phase::Stopwatch) stopwatchStartedAt_ = now - pausedSeconds_;
        else deadline_ = now + pausedSeconds_;
        state_ = State::Running;
    }

    void cancel() { *this = FocusTimer{}; }

    int clockSeconds(double now) const {
        if (phase_ == Phase::Stopwatch) {
            const double elapsed = state_ == State::Paused ? pausedSeconds_ : std::max(0.0, now - stopwatchStartedAt_);
            return static_cast<int>(std::min(elapsed, static_cast<double>(std::numeric_limits<int>::max())));
        }
        if (state_ == State::Running) return static_cast<int>(std::ceil(std::max(0.0, deadline_ - now)));
        if (state_ == State::Paused) return static_cast<int>(std::ceil(pausedSeconds_));
        return 0;
    }

    std::string displayText(double now) const {
        return clockText(clockSeconds(now));
    }

    static std::string clockText(int seconds) {
        if (seconds >= 3600) {
            return std::to_string(seconds / 3600) + ":" + twoDigits(seconds / 60 % 60) + ":" + twoDigits(seconds % 60);
        }
        return twoDigits(seconds / 60) + ":" + twoDigits(seconds % 60);
    }

    bool finishIfDue(double now) {
        if (state_ != State::Running || phase_ == Phase::Stopwatch || now < deadline_) return false;
        alarmPending_ = true;
        nextMeow_ = now;
        state_ = State::Ready;
        switch (phase_) {
            case Phase::Stopwatch: break;
            case Phase::Countdown: state_ = State::Finished; break;
            case Phase::Focus:
                phase_ = round_ == pomodoro_.rounds ? Phase::LongBreak : Phase::ShortBreak;
                break;
            case Phase::ShortBreak:
                ++round_;
                phase_ = Phase::Focus;
                break;
            case Phase::LongBreak:
                round_ = 1;
                phase_ = Phase::Focus;
                break;
        }
        return true;
    }

private:
    static std::string twoDigits(int value) {
        return (value < 10 ? "0" : "") + std::to_string(value);
    }

    void start(int minutes, double now) {
        deadline_ = now + minutes * 60;
        state_ = State::Running;
    }

    State state_ = State::Idle;
    Phase phase_ = Phase::Countdown;
    int round_ = 1;
    PomodoroSettings pomodoro_;
    double deadline_ = 0;
    double stopwatchStartedAt_ = 0;
    double pausedSeconds_ = 0;
    bool alarmPending_ = false;
    double nextMeow_ = 0;
    double clockAcknowledgement_ = 0;
};
