#include "FocusTimerMenu.hpp"
#include "DigitalClock.hpp"
#include "TimerMeow.hpp"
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
    assert(timer.state() == State::Paused && timer.remainingText(1000) == "00:50");
    assert(!timer.finishIfDue(1000));
    timer.resume(1000);
    assert(!timer.finishIfDue(1049));
    timer.pause(1049.25); // A pause at the deadline must still let the timer finish.
    assert(timer.finishIfDue(1049.25));
    assert(!timer.finishIfDue(1049.25));
    assert(timer.state() == State::Finished);
    assert(timer.alarmPending() && timer.remainingText(1049.25) == "00:00");
    assert(!timer.startCountdown(1, 1050));
    assert(timer.takeMeow(1049.25));
    assert(!timer.takeMeow(1052.24));
    assert(timer.takeMeow(1052.25));
    assert(timer.takeMeow(10000));
    timer.cancel();
    assert(timer.alarmPending());
    assert(timer.acknowledge());
    assert(!timer.takeMeow(20000));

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
        assert((actions == std::vector<Action>{Action::Acknowledge}));
        timer.startNext(now);
        assert(timer.state() == State::Ready && timer.alarmPending());
        now += 3600;
        assert(!timer.finishIfDue(now));
        assert(!timer.startCountdown(1, now));
        assert(timer.acknowledge());
        timer.startNext(now);
        assert(timer.secondsRemaining(now) == breakMinutes * 60);
        now += breakMinutes * 60;
        assert(timer.finishIfDue(now));
        assert(timer.acknowledge());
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
    assert(timer.acknowledge());
    timer.startNext(2400);
    assert(timer.finishIfDue(2520));
    assert(timer.acknowledge());
    timer.startNext(2520);
    assert(timer.finishIfDue(4920));
    assert(timer.phase() == Phase::LongBreak && timer.phaseMinutes() == 8);
    assert(timer.acknowledge());
    timer.startNext(4920);
    assert(timer.finishIfDue(5400));
    assert(timer.phase() == Phase::Focus && timer.round() == 1);
    assert(timer.acknowledge());
    timer.cancel();
    timer.startPomodoro(0, settings);
    assert(timer.finishIfDue(2400) && timer.phase() == Phase::LongBreak);
    assert(timer.acknowledge());
    timer.cancel();
    settings.focusMinutes = 0;
    timer.startPomodoro(0, settings);
    assert(timer.state() == State::Idle);
    assert(FocusTimer::clockText(5) == "00:05");
    assert(FocusTimer::clockText(3610) == "1:00:10");

    for (bool flipped : {false, true}) {
        const auto hit = digital_clock::alarmBounds(flipped, 25);
        float x, y;
        kurorig::timerClockCenter(flipped, 25, x, y);
        assert(hit.contains(x, y));
        assert(!hit.contains(x + hit.width, y));
        int parts = 0;
        digital_clock::draw("00:00", true, [&](float, float, float w, float, float, unsigned) {
            if (parts++ == 0) assert(w == hit.width);
        });
        assert(parts == 28);
    }

    keysound::KeySoundMixer mixer;
    const auto meow = keysound::timerMeowClip();
    assert(meow->samples.size() > 48000 && meow->samples.size() < 96000);
    mixer.setTimerMeow(meow);
    std::vector<float> audio(meow->samples.size());
    assert(mixer.render(audio.data(), static_cast<int>(audio.size())));
    assert(*std::max_element(audio.begin(), audio.end()) > 0.05f && mixer.idle());
    mixer.setTimerMeow(meow);
    mixer.setTimerMeow(nullptr);
    assert(!mixer.render(audio.data(), static_cast<int>(audio.size())));
    std::cout << "PASS: digital countdown, repeated meow, acknowledgement, and Pomodoro cycles\n";
}
