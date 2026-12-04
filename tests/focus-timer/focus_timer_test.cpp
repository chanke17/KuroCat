#include "FocusTimerMenu.hpp"
#include "TimerClock.hpp"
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
    assert(timer.clockSeconds(0) == 86400);
    assert(timer.displayText(0) == "24:00:00");
    timer.cancel();
    assert(timer.startCountdown(1, 0));
    assert(!timer.startCountdown(5, 0));
    timer.pause(10.75);
    assert(timer.state() == State::Paused && timer.displayText(1000) == "00:50");
    assert(!timer.finishIfDue(1000));
    timer.resume(1000);
    assert(!timer.finishIfDue(1049));
    timer.pause(1049.25); // A pause at the deadline must still let the timer finish.
    assert(timer.finishIfDue(1049.25));
    assert(!timer.finishIfDue(1049.25));
    assert(timer.state() == State::Finished);
    assert(timer.alarmPending() && timer.displayText(1049.25) == "00:00");
    assert(!timer.startCountdown(1, 1050));
    assert(!timer.takeMeow(1049.25, true) && timer.alarmPending());
    assert(timer.takeMeow(1049.25));
    assert(!timer.takeMeow(1052.24));
    assert(timer.takeMeow(1052.25));
    assert(timer.takeMeow(10000));
    assert(timer.beginClockAcknowledgement(10000, 0.5));
    assert(!timer.beginClockAcknowledgement(10000.25, 0.5));
    assert(!timer.acknowledgeClockIfDue(10000.49));
    assert(!timer.takeMeow(10001));
    assert(timer.acknowledgeClockIfDue(10000.5));
    assert(timer.state() == State::Idle);
    assert(!timer.takeMeow(20000));

    timer.startPomodoro(0);
    double now = 0;
    for (int round = 1; round <= 4; ++round) {
        assert(timer.round() == round && timer.phase() == Phase::Focus);
        assert(timer.clockSeconds(now) == 1500);
        now += 1500;
        assert(timer.finishIfDue(now));
        const int breakMinutes = round == 4 ? 15 : 5;
        assert(timer.phase() == (round == 4 ? Phase::LongBreak : Phase::ShortBreak));
        assert(timer.state() == State::Ready && !timer.isBreak());
        std::vector<Action> actions;
        std::vector<std::string> hints;
        focus_timer_menu::addActions(timer, PomodoroSettings{}, kuro_i18n::LANG_EN, [&](const std::string& label, std::optional<Action> action) {
            if (action) actions.push_back(*action);
            else if (!label.empty()) hints.push_back(label);
        });
        assert((hints == std::vector<std::string>{"Click the clock to silence the alarm", "Double-click the clock to cancel"}));
        assert((actions == std::vector<Action>{Action::Acknowledge, Action::Cancel, Action::ToggleAlarmMute}));
        now += 3600;
        assert(!timer.finishIfDue(now));
        assert(!timer.startCountdown(1, now));
        assert(timer.acknowledge(now));
        assert(timer.isBreak() && timer.clockSeconds(now) == breakMinutes * 60);
        now += breakMinutes * 60;
        assert(timer.finishIfDue(now));
        assert(timer.beginClockAcknowledgement(now, 0.5));
        assert(!timer.takeMeow(now));
        assert(!timer.acknowledgeClockIfDue(now + 0.49));
        now += 0.5;
        assert(timer.acknowledgeClockIfDue(now));
        assert(!timer.isBreak());
    }
    assert(timer.round() == 1 && timer.phase() == Phase::Focus);
    timer.cancel();
    assert(timer.state() == State::Idle && !timer.finishIfDue(now + 5000));
    PomodoroSettings settings{40, 2, 8, 2};
    timer.startPomodoro(0, settings);
    settings.rounds = 1;
    assert(timer.roundsPerCycle() == 2 && timer.clockSeconds(0) == 2400);
    assert(timer.finishIfDue(2400));
    assert(timer.phase() == Phase::ShortBreak && timer.phaseMinutes() == 2);
    assert(timer.acknowledge(2400));
    assert(timer.finishIfDue(2520));
    assert(timer.acknowledge(2520));
    assert(timer.finishIfDue(4920));
    assert(timer.phase() == Phase::LongBreak && timer.phaseMinutes() == 8);
    assert(timer.acknowledge(4920));
    assert(timer.finishIfDue(5400));
    assert(timer.phase() == Phase::Focus && timer.round() == 1);
    assert(timer.beginClockAcknowledgement(5400, 0.5));
    timer.cancel();
    assert(timer.state() == State::Idle && !timer.alarmPending());
    assert(!timer.acknowledgeClockIfDue(5401));
    timer.startPomodoro(0, settings);
    assert(timer.finishIfDue(2400) && timer.phase() == Phase::LongBreak);
    assert(timer.acknowledge(2400));
    timer.cancel();
    settings.focusMinutes = 0;
    timer.startPomodoro(0, settings);
    assert(timer.state() == State::Idle);
    assert(FocusTimer::clockText(5) == "00:05");
    assert(FocusTimer::clockText(3610) == "1:00:10");

    assert(!timer_clock::alarmShakeActive(-1));
    assert(timer_clock::alarmShakeActive(0));
    assert(timer_clock::alarmShakeActive(0.5));
    assert(!timer_clock::alarmShakeActive(0.6));
    assert(timer_clock::alarmShakeActive(1.5));
    FocusTimer stopwatch;
    stopwatch.startStopwatch(100);
    assert(stopwatch.phase() == Phase::Stopwatch && stopwatch.showsClock());
    assert(stopwatch.clockSeconds(100.99) == 0 && !stopwatch.alarmPending());
    assert(stopwatch.displayText(3761) == "1:01:01");
    assert(!stopwatch.finishIfDue(4000));
    stopwatch.pause(110.75);
    assert(stopwatch.state() == State::Paused && stopwatch.showsClock() && stopwatch.clockSeconds(900) == 10);
    stopwatch.resume(900);
    assert(stopwatch.clockSeconds(900.25) == 11);
    stopwatch.resetStopwatch(901);
    assert(stopwatch.clockSeconds(901.99) == 0 && stopwatch.state() == State::Running);
    stopwatch.pause(905);
    stopwatch.resetStopwatch(950);
    assert(stopwatch.clockSeconds(970) == 0 && stopwatch.state() == State::Paused);
    stopwatch.cancel();
    assert(!stopwatch.showsClock());

    std::vector<std::string> menuLabels;
    focus_timer_menu::addActions(stopwatch, {}, kuro_i18n::LANG_EN,
        [&](const std::string& label, std::optional<Action>) { menuLabels.push_back(label); });
    assert(menuLabels.size() >= 6);
    assert(menuLabels[0] == "Click the clock to pause or resume");
    assert(menuLabels[1] == "Double-click the clock to cancel" && menuLabels[2].empty());
    assert(menuLabels[3] == "Start Stopwatch" && menuLabels[4].empty());
    assert(menuLabels[5] == "Countdown · 5 min");
    const auto clockSettings = std::find(menuLabels.begin(), menuLabels.end(), "Use Analogue Clock");
    assert(clockSettings != menuLabels.end() && clockSettings != menuLabels.begin() && (clockSettings - 1)->empty());

    const auto disabledShake = timer_clock::alarmShake(-1, 0);
    const auto restingShake = timer_clock::alarmShake(0.8, 0);
    assert(disabledShake.x == 0 && disabledShake.y == 0);
    assert(restingShake.x == 0 && restingShake.y == 0);
    const auto leftShake = timer_clock::alarmShake(0.13, 0);
    const auto rightShake = timer_clock::alarmShake(0.23, 0);
    assert(leftShake.x < 0 && rightShake.x > 0 && leftShake.y < 0);
    const auto carriedShake = timer_clock::alarmShake(0.13, 1);
    assert(std::abs(carriedShake.x) < std::abs(leftShake.x));
    const auto nextShake = timer_clock::alarmShake(kurorig::TimerClockAlarmShakeInterval + 0.13, 0);
    assert(std::abs(nextShake.x - leftShake.x) < 0.001f);
    const timer_clock::Placement restingClock{100, 100, 1, 0};
    const auto originalBounds = restingClock.bounds(40, 22);
    const auto ringingBounds = restingClock.bounds(40, 22, 0, 0, false, true);
    assert(ringingBounds.contains(originalBounds.x + leftShake.x, originalBounds.y + leftShake.y));

    for (bool flipped : {false, true}) {
        const float width = timer_clock::widthFor("00:00");
        const auto desk = timer_clock::placement(flipped, 25, 0, {}, kurorig::TimerClockHeight);
        const auto carry = timer_clock::placement(flipped, 25, 1, kurorig::Vec2{207, 183}, kurorig::TimerClockHeight);
        const auto hit = carry.bounds(width, kurorig::TimerClockHeight, 70);
        assert(desk.scale == 1 && carry.scale == kurorig::TimerClockCarryScale);
        assert(carry.x != desk.x || carry.y != desk.y);
        assert(hit.contains(carry.x, carry.y));
        assert(hit.contains(carry.x, hit.y + hit.height - 1));
        assert(!hit.contains(carry.x + hit.width, carry.y));
        int litSegments = 0, unlitSegments = 0;
        const auto theme = KeyboardSkinSpec::builtInTheme(1);
        const auto colors = timer_clock::palette(theme, false);
        const auto paused = timer_clock::palette(theme, true);
        assert(paused.accent.r == paused.accent.g && paused.accent.g == paused.accent.b);
        timer_clock::drawDigits("00:00", width, colors, [&](float, float, float, float, float, SkinColor color) {
            if (color.sameAs(theme.accent)) ++litSegments;
            else ++unlitSegments;
        });
        assert(litSegments == 26 && unlitSegments == 4);
        int dialMarks = 0;
        std::vector<SkinColor> hands;
        timer_clock::drawAnalogue(35, colors, [&](float, float, float, float, float, SkinColor color) {
            if (dialMarks++ < 12) assert(color.sameAs(theme.accent));
            else hands.push_back(color);
        }, [](float, float, float, float, SkinColor) {});
        assert(dialMarks == 15 && hands.size() == 3);
        assert(hands[1].sameAs(theme.accent));
        assert(!hands[0].sameAs(hands[1]) && !hands[1].sameAs(hands[2]) && !hands[0].sameAs(hands[2]));
        for (bool analogue : {false, true}) {
            bool usesBase = false, usesMouseBody = false;
            const auto checkColor = [&](SkinColor color) {
                usesBase |= color.sameAs(theme.base);
                usesMouseBody |= color.sameAs(theme.mouseBody);
            };
            timer_clock::drawCase(width, kurorig::TimerClockHeight, analogue, 0, colors,
                [&](float, float, float, float, float, SkinColor color) { checkColor(color); },
                [&](float, float, float, float, SkinColor color) { checkColor(color); });
            assert(usesBase && usesMouseBody);
        }
        const auto breakDesk = timer_clock::placement(flipped, 0, 0, {}, kurorig::TimerClockAnalogueSize);
        assert(timer_clock::breakLabelAbove(breakDesk, kurorig::TimerClockAnalogueSize, 56, flipped, 0));
        assert(timer_clock::breakLabelAbove(breakDesk, kurorig::TimerClockHeight, 56, flipped, 0));
        for (int rotation = -180; rotation <= 180; rotation += 5) {
            for (bool analogue : {false, true}) {
                const float breakHeight = analogue ? kurorig::TimerClockAnalogueSize : kurorig::TimerClockHeight;
                const auto place = timer_clock::placement(flipped, rotation, 0, {}, breakHeight);
                const auto props = timer_clock::breakItemsPlacement(place, flipped, rotation, 0, {}, breakHeight);
                if (rotation == 0) assert(props.x == place.x && props.y == place.y);
                const auto fits = [&](float x, float y, float w, float h) {
                    assert(props.x + x >= 0 && props.x + x + w <= kurorig::CanvasWidth);
                    assert(props.y + y >= 0 && props.y + y + h <= kurorig::CanvasHeight);
                    assert(!timer_clock::overlapsKeyboard(props, {x, y, w, h}, flipped, rotation));
                };
                int fishBodies = 0;
                timer_clock::drawBreakItems(breakHeight, flipped,
                    [&](float x1, float y1, float x2, float y2, float weight, SkinColor) {
                        fits(std::min(x1, x2) - weight / 2, std::min(y1, y2) - weight / 2,
                             std::abs(x2 - x1) + weight, std::abs(y2 - y1) + weight);
                    },
                    [&](float x, float y, float w, float h, SkinColor color) {
                        fits(x, y, w, h);
                        if (color.sameAs(SkinColor::hex(0xCC854B))) ++fishBodies;
                    });
                assert(fishBodies == 4);
                const bool above = timer_clock::breakLabelAbove(place, breakHeight, 56, flipped, rotation);
                const float labelY = place.labelY(breakHeight, kurorig::TimerClockBreakBadgeHeight, above);
                const auto bounds = place.bounds(kurorig::TimerClockAnalogueSize, breakHeight, 56, kurorig::TimerClockBreakBadgeHeight, above);
                assert(bounds.contains(place.x, place.y + place.scale * (labelY + 1)));
            }
        }
    }

    keysound::KeySoundMixer mixer;
    const auto meow = keysound::timerMeowClip();
    assert(meow->samples.size() > 73000 && meow->samples.size() < 75000);
    mixer.setTimerMeow(meow);
    std::vector<float> audio(meow->samples.size());
    assert(mixer.render(audio.data(), static_cast<int>(audio.size())));
    assert(*std::max_element(audio.begin(), audio.end()) > 0.05f && mixer.idle());
    mixer.trigger(meow, 1.0f);
    mixer.setPurr(1.0f, 1.0f);
    mixer.setTimerMeow(meow);
    std::vector<float> onlyMeow(audio.size());
    assert(mixer.render(onlyMeow.data(), static_cast<int>(onlyMeow.size())));
    assert(audio == onlyMeow);
    assert(!mixer.render(onlyMeow.data(), static_cast<int>(onlyMeow.size())));
    mixer.setPurr(0, 0);
    mixer.setTimerMeow(nullptr);
    assert(!mixer.render(audio.data(), static_cast<int>(audio.size())));
    std::cout << "PASS: digital countdown, repeated meow, acknowledgement, and Pomodoro cycles\n";
}
