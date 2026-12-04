#pragma once

#include <array>
#include <optional>

#include "FocusTimer.hpp"
#include "UiLanguage.hpp"

namespace focus_timer_menu {

enum class Action { Countdown, Quick5, Quick15, Quick30, Pomodoro, Pause, Resume, Cancel, Settings, Acknowledge, ClockStyle, ToggleAlarmMute, Stopwatch, ResetStopwatch };

inline constexpr std::array<int, 3> quickMinutes = {5, 15, 30};

struct PomodoroField {
    const char* label;
    int PomodoroSettings::*value;
    bool duration;
};

inline std::array<PomodoroField, 4> pomodoroFields(int lang) {
    using kuro_i18n::pick;
    return {{
        {pick(lang, "专注", "Focus", "Фокус"), &PomodoroSettings::focusMinutes, true},
        {pick(lang, "短休息", "Short break", "Короткий перерыв"), &PomodoroSettings::shortBreakMinutes, true},
        {pick(lang, "长休息", "Long break", "Длинный перерыв"), &PomodoroSettings::longBreakMinutes, true},
        {pick(lang, "长休息前的专注轮数", "Focus rounds before a long break", "Раунды до длинного перерыва"), &PomodoroSettings::rounds, false}
    }};
}

inline const char* pomodoroSettingsTitle(int lang) {
    return kuro_i18n::pick(lang, "番茄钟设置", "Pomodoro Settings", "Настройки Помодоро");
}

inline const char* pomodoroSettingsHint(int lang) {
    return kuro_i18n::pick(lang, "时长格式为 h:mm（0:01–3:00），轮数为 1–12。",
        "Use h:mm for durations (0:01–3:00) and 1–12 for rounds.",
        "Время в формате ч:мм (0:01–3:00), число раундов — от 1 до 12.");
}

inline const char* title(int lang) {
    return kuro_i18n::pick(lang, "计时器", "Timer", "Таймер");
}

inline const char* phaseName(FocusTimer::Phase phase, int lang) {
    using Phase = FocusTimer::Phase;
    using kuro_i18n::pick;
    switch (phase) {
        case Phase::Stopwatch: return pick(lang, "秒表", "Stopwatch", "Секундомер");
        case Phase::Focus: return pick(lang, "专注", "Focus", "Фокус");
        case Phase::ShortBreak: return pick(lang, "短休息", "Short Break", "Короткий перерыв");
        case Phase::LongBreak: return pick(lang, "长休息", "Long Break", "Длинный перерыв");
        default: return pick(lang, "倒计时", "Countdown", "Обратный отсчёт");
    }
}

inline const char* completionText(FocusTimer::Phase phase, int lang) {
    using Phase = FocusTimer::Phase;
    using kuro_i18n::pick;
    switch (phase) {
        case Phase::Stopwatch:
        case Phase::Countdown: return pick(lang, "时间到！", "Time’s up!", "Время вышло!");
        case Phase::Focus: return pick(lang, "专注结束", "Focus complete", "Фокус завершён");
        default: return pick(lang, "休息结束", "Break complete", "Перерыв завершён");
    }
}

inline std::string menuTitle(const FocusTimer& timer, double now, int lang) {
    using State = FocusTimer::State;
    using kuro_i18n::pick;
    const std::string base = title(lang);
    if (timer.alarmPending()) return base + " · " + completionText(FocusTimer::Phase::Countdown, lang);
    switch (timer.state()) {
        case State::Idle: return base;
        case State::Finished: return base + " · " + completionText(timer.phase(), lang);
        case State::Ready: return base + " · " + pick(lang, "等待开始", "Ready", "Готово к запуску");
        case State::Running: return base + " · " + timer.displayText(now);
        case State::Paused: return base + " · " + timer.displayText(now) + " (" + pick(lang, "已暂停", "Paused", "Пауза") + ")";
    }
    return base;
}

inline const char* changeClockStyleLabel(bool analogue, int lang) {
    using kuro_i18n::pick;
    return analogue
        ? pick(lang, "使用数字时钟", "Use Digital Clock", "Цифровые часы")
        : pick(lang, "使用指针时钟", "Use Analogue Clock", "Аналоговые часы");
}

template <typename Add>
void addActions(const FocusTimer& timer, const PomodoroSettings& settings, int lang, Add add, bool analogue = false, bool alarmMuted = false) {
    using State = FocusTimer::State;
    using Phase = FocusTimer::Phase;
    using kuro_i18n::pick;
    const char* endPomodoroHint = pick(lang, "双击时钟结束番茄钟", "Double-click the clock to end Pomodoro",
                                       "Двойной щелчок по часам завершает Помодоро");
    const char* muteLabel = alarmMuted
        ? pick(lang, "取消闹钟静音", "Unmute Alarm", "Включить звук будильника")
        : pick(lang, "闹钟静音", "Mute Alarm", "Отключить звук будильника");
    if (timer.alarmPending()) {
        add(timer.state() == State::Ready
            ? pick(lang, "进入下一阶段", "Start Next Phase", "Начать следующий этап")
            : pick(lang, "停止闹钟", "Acknowledge Alarm", "Остановить будильник"), Action::Acknowledge);
        if (timer.state() == State::Ready) {
            add(pick(lang, "结束番茄钟", "End Pomodoro", "Завершить Помодоро"), Action::Cancel);
            add(endPomodoroHint, std::nullopt);
        } else {
            add(pick(lang, "双击时钟关闭闹钟", "Double-click the clock to dismiss the alarm",
                     "Двойной щелчок по часам выключает будильник"), std::nullopt);
        }
        add("", std::nullopt);
        add(muteLabel, Action::ToggleAlarmMute);
        return;
    }
    if (timer.state() == State::Idle) {
        for (size_t i = 0; i < quickMinutes.size(); ++i) {
            const auto minutes = std::to_string(quickMinutes[i]);
            add(pick(lang, "倒计时 · ", "Countdown · ", "Отсчёт · ") + minutes
                + pick(lang, " 分钟", " min", " мин"), static_cast<Action>(static_cast<int>(Action::Quick5) + i));
        }
        add(pick(lang, "自定义倒计时…", "Custom Countdown…", "Свой отсчёт…"), Action::Countdown);
        add(pick(lang, "启动秒表", "Start Stopwatch", "Запустить секундомер"), Action::Stopwatch);
        add("", std::nullopt);
        add(pick(lang, "开始番茄钟", "Start Pomodoro", "Запустить Помодоро")
            + (" · " + FocusTimer::durationText(settings.focusMinutes)), Action::Pomodoro);
        add(std::string(pomodoroSettingsTitle(lang)) + "…", Action::Settings);
        add("", std::nullopt);
        add(changeClockStyleLabel(analogue, lang), Action::ClockStyle);
        add(muteLabel, Action::ToggleAlarmMute);
        return;
    }

    std::string phase = phaseName(timer.phase(), lang);
    if (timer.phase() == Phase::Focus) {
        phase += " " + std::to_string(timer.round()) + "/" + std::to_string(timer.roundsPerCycle());
    }
    add(phase, std::nullopt);
    switch (timer.state()) {
        case State::Running: add(pick(lang, "暂停", "Pause", "Пауза"), Action::Pause); break;
        case State::Paused: add(pick(lang, "继续", "Resume", "Продолжить"), Action::Resume); break;
        default: break;
    }
    if (timer.phase() == Phase::Stopwatch) {
        add(pick(lang, "秒表归零", "Reset Stopwatch", "Сбросить секундомер"), Action::ResetStopwatch);
    }
    add(pick(lang, "取消计时", "Cancel Timer", "Отменить таймер"), Action::Cancel);
    add(timer.state() == State::Paused
        ? pick(lang, "单击时钟继续", "Click the clock to resume", "Щёлкните по часам, чтобы продолжить")
        : pick(lang, "单击时钟暂停", "Click the clock to pause", "Щёлкните по часам, чтобы поставить на паузу"), std::nullopt);
    add(timer.phase() == Phase::Countdown || timer.phase() == Phase::Stopwatch
        ? pick(lang, "双击时钟结束计时", "Double-click the clock to end the timer",
               "Двойной щелчок по часам останавливает таймер")
        : endPomodoroHint, std::nullopt);
    add("", std::nullopt);
    add(changeClockStyleLabel(analogue, lang), Action::ClockStyle);
    add(muteLabel, Action::ToggleAlarmMute);
}

} // namespace focus_timer_menu
