#include "FocusTimerMenu.hpp"
#include <cassert>
#include <iostream>
#include <vector>

int main() {
    using State = FocusTimer::State;
    using Phase = FocusTimer::Phase;
    using focus_timer_menu::Action;
    FocusTimer timer;
    assert(FocusTimer::parseDuration(" 1:30 ") == 90);
    assert(FocusTimer::parseDuration("24:00") == 1440);
    assert(FocusTimer::parseDuration("24:01") == 0);
    assert(FocusTimer::parseDuration("0:00") == 0);
    assert(FocusTimer::parseDuration("1:6") == 0);
    assert(FocusTimer::parseDuration("1:60") == 0);
    assert(FocusTimer::parseDuration("0: 5") == 0);
    assert(FocusTimer::parseDuration("+1:30") == 0);
    assert(FocusTimer::parseDuration("3:01", PomodoroSettings::maxPhaseMinutes) == 0);
    assert(!timer.startCountdown(0, 0));
    assert(!timer.startCountdown(FocusTimer::maxMinutes + 1, 0));
    assert(timer.startCountdown(FocusTimer::maxMinutes, 0));
    assert(timer.secondsRemaining(0) == 86400);
    assert(timer.remainingText(0) == "24:00:00");
    timer.cancel();
    assert(timer.startCountdown(1, 0));
    assert(!timer.startCountdown(5, 0));
    timer.pause(10.75);
    assert(timer.state() == State::Paused && timer.remainingText(1000) == "0:50");
    assert(!timer.finishIfDue(1000));
    timer.resume(1000);
    assert(!timer.finishIfDue(1049));
    timer.pause(1049.25); // A pause at the deadline must still let the timer finish.
    assert(timer.finishIfDue(1049.25));
    assert(!timer.finishIfDue(1049.25));
    assert(timer.state() == State::Finished);

    timer.startPomodoro(0);
    double now = 0;
    for (int round = 1; round <= 4; ++round) {
        assert(timer.round() == round && timer.phase() == Phase::Focus);
        assert(timer.secondsRemaining(now) == 1500);
        now += 1500;
        assert(timer.finishIfDue(now));
        const int breakMinutes = round == 4 ? 15 : 5;
        assert(timer.phase() == (round == 4 ? Phase::LongBreak : Phase::ShortBreak));
        assert(timer.state() == State::Ready);
        std::vector<Action> actions;
        focus_timer_menu::addActions(timer, PomodoroSettings{}, kuro_i18n::LANG_EN, [&](const std::string&, std::optional<Action> action) {
            if (action) actions.push_back(*action);
        });
        assert((actions == std::vector<Action>{Action::Next, Action::Cancel}));
        now += 3600;
        assert(!timer.finishIfDue(now));
        assert(!timer.startCountdown(1, now));
        timer.startNext(now);
        assert(timer.secondsRemaining(now) == breakMinutes * 60);
        now += breakMinutes * 60;
        assert(timer.finishIfDue(now));
        timer.startNext(now);
    }
    assert(timer.round() == 1 && timer.phase() == Phase::Focus);
    timer.cancel();
    assert(timer.state() == State::Idle && !timer.finishIfDue(now + 5000));
    PomodoroSettings settings{40, 2, 8, 2};
    timer.startPomodoro(0, settings);
    settings.rounds = 1;
    assert(timer.roundsPerCycle() == 2 && timer.secondsRemaining(0) == 2400);
    assert(timer.finishIfDue(2400));
    assert(timer.phase() == Phase::ShortBreak && timer.phaseMinutes() == 2);
    timer.startNext(2400);
    assert(timer.finishIfDue(2520));
    timer.startNext(2520);
    assert(timer.finishIfDue(4920));
    assert(timer.phase() == Phase::LongBreak && timer.phaseMinutes() == 8);
    timer.startNext(4920);
    assert(timer.finishIfDue(5400));
    assert(timer.phase() == Phase::Focus && timer.round() == 1);
    timer.cancel();
    timer.startPomodoro(0, settings);
    assert(timer.finishIfDue(2400) && timer.phase() == Phase::LongBreak);
    timer.cancel();
    settings.focusMinutes = 0;
    timer.startPomodoro(0, settings);
    assert(timer.state() == State::Idle);
    std::cout << "PASS: h:mm validation, countdown, and default and custom Pomodoro cycles\n";
}
