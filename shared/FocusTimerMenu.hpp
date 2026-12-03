#pragma once

#include <optional>

#include "FocusTimer.hpp"
#include "UiLanguage.hpp"

namespace focus_timer_menu {

enum class Action { Countdown, Pomodoro, Pause, Resume, Next, Cancel };

inline const char* title(int lang) {
    return kuro_i18n::pick(lang, "计时器", "Timer", "Таймер");
}

inline const char* phaseName(FocusTimer::Phase phase, int lang) {
    using Phase = FocusTimer::Phase;
    using kuro_i18n::pick;
    switch (phase) {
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
        case Phase::Countdown: return pick(lang, "时间到！", "Time’s up!", "Время вышло!");
        case Phase::Focus: return pick(lang, "专注结束", "Focus complete", "Фокус завершён");
        default: return pick(lang, "休息结束", "Break complete", "Перерыв завершён");
    }
}

inline std::string menuTitle(const FocusTimer& timer, double now, int lang) {
    using State = FocusTimer::State;
    using kuro_i18n::pick;
    const std::string base = title(lang);
    switch (timer.state()) {
        case State::Idle: return base;
        case State::Finished: return base + " · " + completionText(timer.phase(), lang);
        case State::Ready: return base + " · " + pick(lang, "等待开始", "Ready", "Готово к запуску");
        case State::Running: return base + " · " + timer.remainingText(now);
        case State::Paused: return base + " · " + timer.remainingText(now) + " (" + pick(lang, "已暂停", "Paused", "Пауза") + ")";
    }
    return base;
}

template <typename Add>
void addActions(const FocusTimer& timer, int lang, Add add) {
    using State = FocusTimer::State;
    using Phase = FocusTimer::Phase;
    using kuro_i18n::pick;
    if (timer.state() == State::Idle || timer.state() == State::Finished) {
        add(pick(lang, "开始倒计时…", "Start Countdown…", "Запустить отсчёт…"), Action::Countdown);
        add(pick(lang, "开始番茄钟（25 分钟）", "Start Pomodoro (25 min)", "Запустить Помодоро (25 мин)"), Action::Pomodoro);
        if (timer.state() == State::Finished) add(pick(lang, "清除提醒", "Clear Reminder", "Скрыть напоминание"), Action::Cancel);
        return;
    }

    std::string phase = phaseName(timer.phase(), lang);
    if (timer.phase() == Phase::Focus) {
        phase += " " + std::to_string(timer.round()) + "/" + std::to_string(FocusTimer::roundsPerCycle);
    }
    add(phase, std::nullopt);
    switch (timer.state()) {
        case State::Running: add(pick(lang, "暂停", "Pause", "Пауза"), Action::Pause); break;
        case State::Paused: add(pick(lang, "继续", "Resume", "Продолжить"), Action::Resume); break;
        case State::Ready: add(pick(lang, "开始此阶段", "Start This Phase", "Начать этап"), Action::Next); break;
        default: break;
    }
    add(pick(lang, "取消计时", "Cancel Timer", "Отменить таймер"), Action::Cancel);
}

} // namespace focus_timer_menu
