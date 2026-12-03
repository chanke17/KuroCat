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
        assert(timer.secondsRemaining(now) == 1500);
        now += 1500;
        assert(timer.finishIfDue(now));
        const int breakMinutes = round == 4 ? 15 : 5;
        assert(timer.phase() == (round == 4 ? Phase::LongBreak : Phase::ShortBreak));
        assert(timer.state() == State::Ready && !timer.isBreak());
        std::vector<Action> actions;
        std::string hint;
        focus_timer_menu::addActions(timer, PomodoroSettings{}, kuro_i18n::LANG_EN, [&](const std::string& label, std::optional<Action> action) {
            if (action) actions.push_back(*action);
            else hint = label;
        });
        assert(hint == "Double-click the clock to end Pomodoro");
        assert((actions == std::vector<Action>{Action::Acknowledge, Action::Cancel}));
        now += 3600;
        assert(!timer.finishIfDue(now));
        assert(!timer.startCountdown(1, now));
        assert(timer.acknowledge(now));
        assert(timer.isBreak() && timer.secondsRemaining(now) == breakMinutes * 60);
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
    assert(timer.roundsPerCycle() == 2 && timer.secondsRemaining(0) == 2400);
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
        timer_clock::drawDigits("00:00", theme, [&](float, float, float, float, float, SkinColor color) {
            if (color.sameAs(theme.accent)) ++litSegments;
            else ++unlitSegments;
        });
        assert(litSegments == 26 && unlitSegments == 4);
        int dialMarks = 0;
        std::vector<SkinColor> hands;
        timer_clock::drawAnalogue(35, theme, [&](float, float, float, float, float, SkinColor color) {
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
            timer_clock::drawCase(width, kurorig::TimerClockHeight, analogue, 0, theme,
                [&](float, float, float, float, float, SkinColor color) { checkColor(color); },
                [&](float, float, float, float, SkinColor color) { checkColor(color); });
            assert(usesBase && usesMouseBody);
        }
        const auto breakDesk = timer_clock::placement(flipped, 0, 0, {}, kurorig::TimerClockAnalogueSize, true);
        assert(timer_clock::breakLabelAbove(breakDesk, kurorig::TimerClockAnalogueSize, 56, flipped, 0));
        assert(!timer_clock::breakLabelAbove(breakDesk, kurorig::TimerClockHeight, 56, flipped, 0));
        for (int rotation = -180; rotation <= 180; rotation += 5) {
            const float angle = rotation * (3.14159265f / 180.0f);
            const float fit = 1 - std::abs(std::sin(angle)) * 0.14f;
            for (bool analogue : {false, true}) {
                const float breakWidth = analogue ? kurorig::TimerClockAnalogueSize : timer_clock::widthFor("3:00:00");
                const float breakHeight = analogue ? kurorig::TimerClockAnalogueSize : kurorig::TimerClockHeight;
                const auto place = timer_clock::placement(flipped, rotation, 0, {}, breakHeight, true);
                const auto fits = [&](float x, float y, float w, float h) {
                    assert(place.x + x >= 0 && place.x + x + w <= kurorig::CanvasWidth);
                    assert(place.y + y >= 0 && place.y + y + h <= kurorig::CanvasHeight);
                    for (float canvasX : {place.x + x, place.x + x + w}) {
                        for (float canvasY : {place.y + y, place.y + y + h}) {
                            const float localY = kurorig::CanvasHeight / 2 +
                                ((canvasY - kurorig::CanvasHeight / 2) * std::cos(angle) -
                                 (canvasX - kurorig::CanvasWidth / 2) * std::sin(angle)) / fit;
                            const float localX = kurorig::CanvasWidth / 2 + (flipped ? -1 : 1) *
                                ((canvasX - kurorig::CanvasWidth / 2) * std::cos(angle) +
                                 (canvasY - kurorig::CanvasHeight / 2) * std::sin(angle)) / fit;
                            // The tilted keyboard's left edge is higher than its right edge.
                            assert(localY < (localX < kurorig::CanvasWidth / 2 ? 236 : 240));
                        }
                    }
                };
                timer_clock::drawBreakItems(breakWidth, breakHeight,
                    [&](float x, float y, float w, float h, float, SkinColor) { fits(x, y, w, h); },
                    [&](float x1, float y1, float x2, float y2, float weight, SkinColor) {
                        fits(std::min(x1, x2) - weight / 2, std::min(y1, y2) - weight / 2,
                             std::abs(x2 - x1) + weight, std::abs(y2 - y1) + weight);
                    },
                    [&](float x, float y, float w, float h, SkinColor) { fits(x, y, w, h); });
                const bool above = timer_clock::breakLabelAbove(place, breakHeight, 56, flipped, rotation);
                const float labelY = place.labelY(breakHeight, kurorig::TimerClockBreakBadgeHeight, above);
                fits(-28, labelY, 56, kurorig::TimerClockBreakBadgeHeight);
                const auto bounds = place.bounds(breakWidth, breakHeight, 56, kurorig::TimerClockBreakBadgeHeight, above);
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
