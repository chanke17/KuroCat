#pragma once

#include <algorithm>
#include <cmath>
#include <string>

class FocusTimer {
public:
    enum class Phase { Countdown, Focus, ShortBreak, LongBreak };
    enum class State { Idle, Running, Paused, Ready, Finished };
    static constexpr int maxMinutes = 1440;
    static constexpr int focusMinutes = 25;
    static constexpr int shortBreakMinutes = 5;
    static constexpr int longBreakMinutes = 15;
    static constexpr int roundsPerCycle = 4;

    State state() const { return state_; }
    Phase phase() const { return phase_; }
    int round() const { return round_; }

    bool startCountdown(int minutes, double now) {
        if (state_ != State::Idle && state_ != State::Finished) return false;
        if (minutes < 1 || minutes > maxMinutes) return false;
        phase_ = Phase::Countdown;
        start(minutes, now);
        return true;
    }

    void startPomodoro(double now) {
        if (state_ != State::Idle && state_ != State::Finished) return;
        round_ = 1;
        phase_ = Phase::Focus;
        start(focusMinutes, now);
    }

    void startNext(double now) {
        if (state_ != State::Ready) return;
        switch (phase_) {
            case Phase::Focus: start(focusMinutes, now); break;
            case Phase::ShortBreak: start(shortBreakMinutes, now); break;
            case Phase::LongBreak: start(longBreakMinutes, now); break;
            case Phase::Countdown: break;
        }
    }

    void pause(double now) {
        if (state_ != State::Running || now >= deadline_) return;
        pausedSeconds_ = deadline_ - now;
        state_ = State::Paused;
    }

    void resume(double now) {
        if (state_ != State::Paused) return;
        deadline_ = now + pausedSeconds_;
        state_ = State::Running;
    }

    void cancel() { *this = FocusTimer{}; }

    int secondsRemaining(double now) const {
        if (state_ == State::Running) return static_cast<int>(std::ceil(std::max(0.0, deadline_ - now)));
        if (state_ == State::Paused) return static_cast<int>(std::ceil(pausedSeconds_));
        return 0;
    }

    std::string remainingText(double now) const {
        int seconds = secondsRemaining(now);
        return std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") + std::to_string(seconds % 60);
    }

    bool finishIfDue(double now) {
        if (state_ != State::Running || now < deadline_) return false;
        state_ = State::Ready;
        switch (phase_) {
            case Phase::Countdown: state_ = State::Finished; break;
            case Phase::Focus:
                phase_ = round_ == roundsPerCycle ? Phase::LongBreak : Phase::ShortBreak;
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
    void start(int minutes, double now) {
        deadline_ = now + minutes * 60;
        state_ = State::Running;
    }

    State state_ = State::Idle;
    Phase phase_ = Phase::Countdown;
    int round_ = 1;
    double deadline_ = 0;
    double pausedSeconds_ = 0;
};
